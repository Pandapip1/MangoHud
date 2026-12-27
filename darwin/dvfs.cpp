#include "dvfs.h"

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <cstring>
#include <string>

namespace darwin {

namespace {

constexpr const char* power_manager = "pmgr";

struct dvfs_entry {
   uint32_t frequency_hz;
   uint32_t voltage_millivolts;
};

}

host_result<std::vector<uint32_t>> dvfs_frequencies_hz(const char* property)
{
   io_service_t service = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceNameMatching(power_manager));
   if (service == IO_OBJECT_NULL)
      return host_error{"IOServiceGetMatchingService", 0, std::string(power_manager) + " not found"};

   CFStringRef name = CFStringCreateWithCString(kCFAllocatorDefault, property, kCFStringEncodingUTF8);
   auto* data = static_cast<CFDataRef>(IORegistryEntryCreateCFProperty(service, name, kCFAllocatorDefault, 0));
   CFRelease(name);
   IOObjectRelease(service);
   if (!data)
      return host_error{"IORegistryEntryCreateCFProperty", 0, std::string(property) + " not found in " + power_manager};
   if (CFGetTypeID(data) != CFDataGetTypeID() || CFDataGetLength(data) % sizeof(dvfs_entry) != 0) {
      CFRelease(data);
      return host_error{"decode DVFS table", 0, std::string(property) + " is not an array of frequency and voltage pairs"};
   }

   std::vector<uint32_t> frequencies(CFDataGetLength(data) / sizeof(dvfs_entry));
   for (size_t i = 0; i < frequencies.size(); i++) {
      dvfs_entry entry;
      std::memcpy(&entry, CFDataGetBytePtr(data) + i * sizeof(entry), sizeof(entry));
      frequencies[i] = entry.frequency_hz;
   }
   CFRelease(data);
   return frequencies;
}

}
