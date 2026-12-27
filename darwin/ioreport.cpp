#include "ioreport.h"
#include "dvfs.h"

#include <CoreFoundation/CoreFoundation.h>
#include <dlfcn.h>
#include <mach/mach_time.h>
#include <array>
#include <string>

namespace darwin {

namespace {

constexpr const char* ioreport_library = "/usr/lib/libIOReport.dylib";
constexpr const char* energy_group = "Energy Model";
constexpr const char* gpu_group = "GPU Stats";
constexpr const char* gpu_subgroup = "GPU Performance States";
constexpr const char* gpu_channel = "GPUPH";
constexpr const char* gpu_energy_suffix = "GPU Energy";
constexpr const char* channels_key = "IOReportChannels";
constexpr const char* cpu_group = "CPU Stats";
constexpr const char* core_subgroup = "CPU Core Performance States";
constexpr const char* efficiency_core_prefix = "ECPU";
constexpr const char* performance_core_prefix = "PCPU";
constexpr double hz_per_mhz = 1e6;

constexpr std::array<const char*, 3> idle_states = {"OFF", "IDLE", "DOWN"};

struct unit_scale {
   const char* label;
   double joules_per_unit;
};

constexpr std::array<unit_scale, 3> energy_units = {{
   {"mJ", 1e-3},
   {"uJ", 1e-6},
   {"nJ", 1e-9},
}};

using copy_channels_in_group_fn = CFMutableDictionaryRef (*)(CFStringRef, CFStringRef, uint64_t, uint64_t, uint64_t);
using merge_channels_fn = void (*)(CFMutableDictionaryRef, CFDictionaryRef, CFTypeRef);
using create_subscription_fn = void* (*)(void*, CFMutableDictionaryRef, CFMutableDictionaryRef*, uint64_t, CFTypeRef);
using create_samples_fn = CFDictionaryRef (*)(void*, CFMutableDictionaryRef, CFTypeRef);
using create_samples_delta_fn = CFDictionaryRef (*)(CFDictionaryRef, CFDictionaryRef, CFTypeRef);
using channel_string_fn = CFStringRef (*)(CFDictionaryRef);
using simple_value_fn = int64_t (*)(CFDictionaryRef, int32_t);
using state_count_fn = int32_t (*)(CFDictionaryRef);
using state_name_fn = CFStringRef (*)(CFDictionaryRef, int32_t);
using state_residency_fn = int64_t (*)(CFDictionaryRef, int32_t);

struct api {
   copy_channels_in_group_fn copy_channels_in_group;
   merge_channels_fn merge_channels;
   create_subscription_fn create_subscription;
   create_samples_fn create_samples;
   create_samples_delta_fn create_samples_delta;
   channel_string_fn channel_group;
   channel_string_fn channel_subgroup;
   channel_string_fn channel_name;
   channel_string_fn channel_unit;
   simple_value_fn simple_value;
   state_count_fn state_count;
   state_name_fn state_name;
   state_residency_fn state_residency;
};

template <typename F>
host_result<F> symbol(void* handle, const char* name)
{
   void* address = dlsym(handle, name);
   if (!address)
      return host_error{std::string("dlsym ") + name, 0, dlerror() ? dlerror() : "symbol not found"};
   return reinterpret_cast<F>(address);
}

#define LOAD(field, name) \
   do { \
      auto loaded = symbol<decltype(table.field)>(handle, name); \
      if (auto* e = std::get_if<host_error>(&loaded)) \
         return *e; \
      table.field = std::get<decltype(table.field)>(loaded); \
   } while (0)

host_result<api> load_api()
{
   void* handle = dlopen(ioreport_library, RTLD_LAZY);
   if (!handle)
      return host_error{std::string("dlopen ") + ioreport_library, 0, dlerror() ? dlerror() : "unknown error"};

   api table{};
   LOAD(copy_channels_in_group, "IOReportCopyChannelsInGroup");
   LOAD(merge_channels, "IOReportMergeChannels");
   LOAD(create_subscription, "IOReportCreateSubscription");
   LOAD(create_samples, "IOReportCreateSamples");
   LOAD(create_samples_delta, "IOReportCreateSamplesDelta");
   LOAD(channel_group, "IOReportChannelGetGroup");
   LOAD(channel_subgroup, "IOReportChannelGetSubGroup");
   LOAD(channel_name, "IOReportChannelGetChannelName");
   LOAD(channel_unit, "IOReportChannelGetUnitLabel");
   LOAD(simple_value, "IOReportSimpleGetIntegerValue");
   LOAD(state_count, "IOReportStateGetCount");
   LOAD(state_name, "IOReportStateGetNameForIndex");
   LOAD(state_residency, "IOReportStateGetResidency");
   return table;
}

#undef LOAD

struct cf_string {
   explicit cf_string(const char* text) : ref(CFStringCreateWithCString(kCFAllocatorDefault, text, kCFStringEncodingUTF8)) {}
   ~cf_string() { CFRelease(ref); }
   cf_string(const cf_string&) = delete;
   cf_string& operator=(const cf_string&) = delete;
   CFStringRef ref;
};

std::string to_std(CFStringRef ref)
{
   if (!ref)
      return {};
   std::array<char, 256> buffer;
   if (!CFStringGetCString(ref, buffer.data(), buffer.size(), kCFStringEncodingUTF8))
      return {};
   return buffer.data();
}

bool ends_with(const std::string& text, const char* suffix)
{
   const std::string tail(suffix);
   return text.size() >= tail.size() && text.compare(text.size() - tail.size(), tail.size(), tail) == 0;
}

bool starts_with(const std::string& text, const char* prefix)
{
   return text.rfind(prefix, 0) == 0;
}

bool is_idle_state(const std::string& name)
{
   for (const char* idle : idle_states)
      if (name == idle)
         return true;
   return false;
}

}

struct ioreport_sampler::impl {
   api table;
   void* subscription;
   CFMutableDictionaryRef channels;
   CFDictionaryRef previous;
   uint64_t previous_time;
};

ioreport_sampler::ioreport_sampler(std::unique_ptr<impl> state) : m_state(std::move(state)) {}

ioreport_sampler::~ioreport_sampler()
{
   if (!m_state)
      return;
   if (m_state->previous)
      CFRelease(m_state->previous);
   if (m_state->channels)
      CFRelease(m_state->channels);
}

host_result<std::unique_ptr<ioreport_sampler>> ioreport_sampler::open()
{
   auto loaded = load_api();
   if (auto* e = std::get_if<host_error>(&loaded))
      return *e;
   const api table = std::get<api>(loaded);

   const cf_string energy(energy_group), gpu(gpu_group), gpu_sub(gpu_subgroup), cpu(cpu_group), core_sub(core_subgroup);
   CFMutableDictionaryRef energy_channels = table.copy_channels_in_group(energy.ref, nullptr, 0, 0, 0);
   CFMutableDictionaryRef gpu_channels = table.copy_channels_in_group(gpu.ref, gpu_sub.ref, 0, 0, 0);
   CFMutableDictionaryRef core_channels = table.copy_channels_in_group(cpu.ref, core_sub.ref, 0, 0, 0);
   if (!energy_channels || !gpu_channels || !core_channels) {
      for (auto* channels : {energy_channels, gpu_channels, core_channels})
         if (channels)
            CFRelease(channels);
      return host_error{"IOReportCopyChannelsInGroup", 0, "no channels in the Energy Model, GPU Stats or CPU Stats groups"};
   }
   table.merge_channels(energy_channels, gpu_channels, nullptr);
   table.merge_channels(energy_channels, core_channels, nullptr);
   CFRelease(gpu_channels);
   CFRelease(core_channels);

   CFMutableDictionaryRef subscribed = nullptr;
   void* subscription = table.create_subscription(nullptr, energy_channels, &subscribed, 0, nullptr);
   CFRelease(energy_channels);
   if (!subscription || !subscribed)
      return host_error{"IOReportCreateSubscription", 0, "the subscription was refused"};

   CFDictionaryRef first = table.create_samples(subscription, subscribed, nullptr);
   if (!first) {
      CFRelease(subscribed);
      return host_error{"IOReportCreateSamples", 0, "the first sample failed"};
   }

   auto state = std::make_unique<impl>(impl{table, subscription, subscribed, first, mach_absolute_time()});
   return std::unique_ptr<ioreport_sampler>(new ioreport_sampler(std::move(state)));
}

host_result<ioreport_reading> ioreport_sampler::read()
{
   const api& table = m_state->table;
   CFDictionaryRef current = table.create_samples(m_state->subscription, m_state->channels, nullptr);
   if (!current)
      return host_error{"IOReportCreateSamples", 0, "the sample failed"};
   const uint64_t now = mach_absolute_time();

   CFDictionaryRef delta = table.create_samples_delta(m_state->previous, current, nullptr);
   CFRelease(m_state->previous);
   m_state->previous = current;
   const uint64_t before = m_state->previous_time;
   m_state->previous_time = now;
   if (!delta)
      return host_error{"IOReportCreateSamplesDelta", 0, "the delta failed"};

   mach_timebase_info_data_t timebase;
   mach_timebase_info(&timebase);
   const double seconds = static_cast<double>(now - before) * timebase.numer / timebase.denom / 1e9;

   auto efficiency = dvfs_frequencies_hz(efficiency_cluster_states);
   auto performance = dvfs_frequencies_hz(performance_cluster_states);
   auto gpu_table = dvfs_frequencies_hz(gpu_states);
   for (const host_error* e : {std::get_if<host_error>(&efficiency), std::get_if<host_error>(&performance), std::get_if<host_error>(&gpu_table)}) {
      if (e) {
         CFRelease(delta);
         return *e;
      }
   }

   ioreport_reading reading{seconds, 0, 0, 0, {}, {}};
   double gpu_weighted = 0;

   const cf_string channels_name(channels_key);
   const auto* items = static_cast<CFArrayRef>(CFDictionaryGetValue(delta, channels_name.ref));
   if (!items) {
      CFRelease(delta);
      return host_error{"IOReport delta", 0, "no IOReportChannels in the delta"};
   }

   double active = 0, total = 0;
   for (CFIndex i = 0; i < CFArrayGetCount(items); i++) {
      auto item = static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(items, i));
      const std::string group = to_std(table.channel_group(item));
      const std::string name = to_std(table.channel_name(item));

      if (group == energy_group) {
         const std::string unit = to_std(table.channel_unit(item));
         const unit_scale* scale = nullptr;
         for (const auto& candidate : energy_units)
            if (unit == candidate.label)
               scale = &candidate;
         if (!ends_with(name, gpu_energy_suffix))
            continue;
         if (!scale) {
            CFRelease(delta);
            return host_error{"IOReport energy unit", 0, "unknown unit '" + unit + "' on channel " + name};
         }
         const double watts = static_cast<double>(table.simple_value(item, 0)) * scale->joules_per_unit / seconds;
         reading.gpu_power_watts += watts;
      } else if (group == gpu_group && name == gpu_channel) {
         const auto& frequencies = std::get<std::vector<uint32_t>>(gpu_table);
         const int32_t states = table.state_count(item);
         if (static_cast<size_t>(states) != frequencies.size()) {
            CFRelease(delta);
            return host_error{"decode GPU frequency", states, "GPUPH has " + std::to_string(states) + " states but the DVFS table has " + std::to_string(frequencies.size()) + " rows"};
         }
         for (int32_t s = 0; s < states; s++) {
            const double residency = static_cast<double>(table.state_residency(item, s));
            total += residency;
            if (!is_idle_state(to_std(table.state_name(item, s)))) {
               active += residency;
               gpu_weighted += residency * frequencies[s];
            }
         }
      } else if (group == cpu_group && to_std(table.channel_subgroup(item)) == core_subgroup) {
         const bool efficiency_core = starts_with(name, efficiency_core_prefix);
         if (!efficiency_core && !starts_with(name, performance_core_prefix))
            continue;
         const auto& frequencies = std::get<std::vector<uint32_t>>(efficiency_core ? efficiency : performance);
         const int32_t states = table.state_count(item);
         double core_active = 0, core_weighted = 0, core_total = 0;
         size_t row = 0;
         for (int32_t s = 0; s < states; s++) {
            core_total += static_cast<double>(table.state_residency(item, s));
            if (is_idle_state(to_std(table.state_name(item, s))))
               continue;
            if (row >= frequencies.size()) {
               CFRelease(delta);
               return host_error{"decode CPU frequency", states, name + " has more active states than the DVFS table has rows"};
            }
            const double residency = static_cast<double>(table.state_residency(item, s));
            core_active += residency;
            core_weighted += residency * frequencies[row++];
         }
         if (row != frequencies.size()) {
            CFRelease(delta);
            return host_error{"decode CPU frequency", states, name + " has " + std::to_string(row) + " active states but the DVFS table has " + std::to_string(frequencies.size()) + " rows"};
         }
         reading.core_frequency_mhz.push_back(core_active > 0 ? core_weighted / core_active / hz_per_mhz : 0);
         reading.core_active_fraction.push_back(core_total > 0 ? core_active / core_total : 0);
      }
   }
   reading.gpu_frequency_mhz = active > 0 ? gpu_weighted / active / hz_per_mhz : 0;
   reading.gpu_active_fraction = total > 0 ? active / total : 0;
   CFRelease(delta);
   return reading;
}

}
