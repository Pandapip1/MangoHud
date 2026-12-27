#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <dlfcn.h>
#include <mach/mach_time.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <thread>
#include <cstdint>
#include <cstdio>
#include <string>

namespace {

constexpr const char* library_path = "/usr/lib/libIOReport.dylib";
constexpr const char* groups[] = {"Energy Model", "GPU Stats", "CPU Stats"};
constexpr const char* power_manager = "pmgr";
constexpr const char* states_prefix = "voltage-states";
constexpr const char* load_variable = "ANE_LOAD_COMMAND";
constexpr int measure_seconds = 15;

using copy_in_group_fn = CFMutableDictionaryRef (*)(CFStringRef, CFStringRef, uint64_t, uint64_t, uint64_t);
using merge_fn = void (*)(CFMutableDictionaryRef, CFDictionaryRef, CFTypeRef);
using subscribe_fn = void* (*)(void*, CFMutableDictionaryRef, CFMutableDictionaryRef*, uint64_t, CFTypeRef);
using samples_fn = CFDictionaryRef (*)(void*, CFMutableDictionaryRef, CFTypeRef);
using delta_fn = CFDictionaryRef (*)(CFDictionaryRef, CFDictionaryRef, CFTypeRef);
using string_fn = CFStringRef (*)(CFDictionaryRef);
using value_fn = int64_t (*)(CFDictionaryRef, int32_t);
using count_fn = int32_t (*)(CFDictionaryRef);
using name_fn = CFStringRef (*)(CFDictionaryRef, int32_t);
using format_fn = int32_t (*)(CFDictionaryRef);

std::string text(CFStringRef ref)
{
   if (!ref)
      return "(null)";
   std::array<char, 512> buffer;
   return CFStringGetCString(ref, buffer.data(), buffer.size(), kCFStringEncodingUTF8) ? buffer.data() : "(unreadable)";
}

template <typename F>
F need(void* handle, const char* name)
{
   void* address = dlsym(handle, name);
   if (!address) {
      std::fprintf(stderr, "missing symbol %s\n", name);
      std::exit(1);
   }
   return reinterpret_cast<F>(address);
}

void dump_ane_channels()
{
   void* handle = dlopen(library_path, RTLD_LAZY);
   if (!handle) {
      std::fprintf(stderr, "dlopen %s failed\n", library_path);
      std::exit(1);
   }
   using copy_all_fn = CFMutableDictionaryRef (*)(uint64_t, uint64_t);
   auto copy_all = need<copy_all_fn>(handle, "IOReportCopyAllChannels");
   auto subscribe = need<subscribe_fn>(handle, "IOReportCreateSubscription");
   auto sample = need<samples_fn>(handle, "IOReportCreateSamples");
   auto delta = need<delta_fn>(handle, "IOReportCreateSamplesDelta");
   auto group = need<string_fn>(handle, "IOReportChannelGetGroup");
   auto subgroup = need<string_fn>(handle, "IOReportChannelGetSubGroup");
   auto channel = need<string_fn>(handle, "IOReportChannelGetChannelName");
   auto unit = need<string_fn>(handle, "IOReportChannelGetUnitLabel");
   auto simple = need<value_fn>(handle, "IOReportSimpleGetIntegerValue");
   auto format = need<format_fn>(handle, "IOReportChannelGetFormat");
   auto state_count = need<count_fn>(handle, "IOReportStateGetCount");
   auto state_name = need<name_fn>(handle, "IOReportStateGetNameForIndex");
   auto residency = need<value_fn>(handle, "IOReportStateGetResidency");

   CFMutableDictionaryRef channels = copy_all(0, 0);
   CFMutableDictionaryRef subscribed = nullptr;
   void* subscription = subscribe(nullptr, channels, &subscribed, 0, nullptr);
   CFDictionaryRef first = sample(subscription, subscribed, nullptr);

   std::atomic<bool> stop{false};
   std::thread load;
   if (const char* command = std::getenv(load_variable))
      load = std::thread([&stop, command] {
         while (!stop)
            std::system(command);
      });
   std::this_thread::sleep_for(std::chrono::seconds(measure_seconds));
   CFDictionaryRef second = sample(subscription, subscribed, nullptr);
   stop = true;
   if (load.joinable())
      load.join();
   CFDictionaryRef difference = delta(first, second, nullptr);

   CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault, "IOReportChannels", kCFStringEncodingUTF8);
   auto items = static_cast<CFArrayRef>(CFDictionaryGetValue(difference, key));
   for (CFIndex i = 0; i < CFArrayGetCount(items); i++) {
      auto item = static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(items, i));
      const std::string line = text(group(item)) + "/" + text(subgroup(item)) + "/" + text(channel(item));
      std::string lower = line;
      std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return std::tolower(c); });
      if (lower.find("ane") == std::string::npos && lower.find("neural") == std::string::npos)
         continue;
      const int32_t kind = format(item);
      std::printf("channel %s unit='%s' format=%d", line.c_str(), text(unit(item)).c_str(), kind);
      if (kind == 1)
         std::printf(" value=%lld\n", static_cast<long long>(simple(item, 0)));
      else if (kind == 2) {
         std::printf(" states:");
         for (int32_t s = 0; s < state_count(item); s++)
            std::printf(" %s=%lld", text(state_name(item, s)).c_str(), static_cast<long long>(residency(item, s)));
         std::printf("\n");
      } else
         std::printf("\n");
   }
}

}

int main()
{
   dump_ane_channels();
   return 0;
}
