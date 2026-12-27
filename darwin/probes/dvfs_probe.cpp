#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <dlfcn.h>
#include <mach/mach_time.h>
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>

namespace {

constexpr const char* library_path = "/usr/lib/libIOReport.dylib";
constexpr const char* groups[] = {"Energy Model", "GPU Stats", "CPU Stats"};
constexpr const char* power_manager = "pmgr";
constexpr const char* states_prefix = "voltage-states";
constexpr size_t dump_bytes = 512;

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

void dump_ioreport()
{
   void* handle = dlopen(library_path, RTLD_LAZY);
   if (!handle) {
      std::fprintf(stderr, "dlopen %s failed\n", library_path);
      std::exit(1);
   }
   auto copy = need<copy_in_group_fn>(handle, "IOReportCopyChannelsInGroup");
   auto merge = need<merge_fn>(handle, "IOReportMergeChannels");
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

   CFMutableDictionaryRef channels = nullptr;
   for (const char* name : groups) {
      CFStringRef group_name = CFStringCreateWithCString(kCFAllocatorDefault, name, kCFStringEncodingUTF8);
      CFMutableDictionaryRef in_group = copy(group_name, nullptr, 0, 0, 0);
      CFRelease(group_name);
      if (!in_group)
         continue;
      if (!channels)
         channels = in_group;
      else
         merge(channels, in_group, nullptr);
   }
   CFMutableDictionaryRef subscribed = nullptr;
   void* subscription = subscribe(nullptr, channels, &subscribed, 0, nullptr);
   CFDictionaryRef first = sample(subscription, subscribed, nullptr);
   volatile uint64_t sink = 0;
   for (uint64_t i = 0; i < 1000000000ull; i++)
      sink += i;
   CFDictionaryRef second = sample(subscription, subscribed, nullptr);
   CFDictionaryRef difference = delta(first, second, nullptr);

   CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault, "IOReportChannels", kCFStringEncodingUTF8);
   auto items = static_cast<CFArrayRef>(CFDictionaryGetValue(difference, key));
   for (CFIndex i = 0; i < CFArrayGetCount(items); i++) {
      auto item = static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(items, i));
      const int32_t kind = format(item);
      std::printf("channel group='%s' subgroup='%s' name='%s' unit='%s' format=%d", text(group(item)).c_str(),
                  text(subgroup(item)).c_str(), text(channel(item)).c_str(), text(unit(item)).c_str(), kind);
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

void dump_pmgr()
{
   io_service_t service = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceNameMatching(power_manager));
   if (service == IO_OBJECT_NULL) {
      std::fprintf(stderr, "no %s entry\n", power_manager);
      return;
   }
   CFMutableDictionaryRef properties = nullptr;
   IORegistryEntryCreateCFProperties(service, &properties, kCFAllocatorDefault, 0);
   const CFIndex count = CFDictionaryGetCount(properties);
   std::array<const void*, 1024> keys{}, values{};
   CFDictionaryGetKeysAndValues(properties, keys.data(), values.data());
   for (CFIndex i = 0; i < count && i < static_cast<CFIndex>(keys.size()); i++) {
      const std::string name = text(static_cast<CFStringRef>(keys[i]));
      if (name.rfind(states_prefix, 0) != 0 || CFGetTypeID(values[i]) != CFDataGetTypeID())
         continue;
      auto data = static_cast<CFDataRef>(values[i]);
      std::printf("pmgr %s bytes=%ld first:", name.c_str(), static_cast<long>(CFDataGetLength(data)));
      const uint8_t* bytes = CFDataGetBytePtr(data);
      for (size_t b = 0; b < dump_bytes && b < static_cast<size_t>(CFDataGetLength(data)); b++)
         std::printf(" %02x", bytes[b]);
      std::printf("\n");
   }
   CFRelease(properties);
   IOObjectRelease(service);
}


void dump_accelerators()
{
   io_iterator_t iterator = IO_OBJECT_NULL;
   if (IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceMatching("IOAccelerator"), &iterator) != KERN_SUCCESS)
      return;
   for (io_service_t service; (service = IOIteratorNext(iterator)) != IO_OBJECT_NULL; IOObjectRelease(service)) {
      io_name_t name;
      IORegistryEntryGetName(service, name);
      CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault, "PerformanceStatistics", kCFStringEncodingUTF8);
      auto statistics = static_cast<CFDictionaryRef>(IORegistryEntryCreateCFProperty(service, key, kCFAllocatorDefault, 0));
      CFRelease(key);
      if (!statistics)
         continue;
      const CFIndex count = CFDictionaryGetCount(statistics);
      std::array<const void*, 256> keys{}, values{};
      CFDictionaryGetKeysAndValues(statistics, keys.data(), values.data());
      for (CFIndex i = 0; i < count && i < static_cast<CFIndex>(keys.size()); i++) {
         int64_t number = 0;
         if (CFGetTypeID(values[i]) == CFNumberGetTypeID() && CFNumberGetValue(static_cast<CFNumberRef>(values[i]), kCFNumberSInt64Type, &number))
            std::printf("accelerator %s stat '%s' = %lld\n", name, text(static_cast<CFStringRef>(keys[i])).c_str(), static_cast<long long>(number));
      }
      CFRelease(statistics);
   }
   IOObjectRelease(iterator);
}

}

int main()
{
   dump_accelerators();
   dump_ioreport();
   dump_pmgr();
   return 0;
}
