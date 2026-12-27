#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <unistd.h>
#include <array>
#include <string>
#include "diagnostics.h"
#include "process_usage.h"

namespace {

constexpr const char* accelerator_class = "IOAccelerator";
constexpr const char* creator_key = "IOUserClientCreator";
constexpr const char* usage_key = "AppUsage";
constexpr const char* gpu_time_key = "accumulatedGPUTime";

CFTypeRef property(io_registry_entry_t entry, const char* name)
{
    CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault, name, kCFStringEncodingUTF8);
    CFTypeRef value = IORegistryEntryCreateCFProperty(entry, key, kCFAllocatorDefault, 0);
    CFRelease(key);
    return value;
}

bool created_by_this_process(io_registry_entry_t entry)
{
    auto* creator = static_cast<CFStringRef>(property(entry, creator_key));
    if (!creator)
        return false;
    std::array<char, 256> buffer;
    const bool read = CFGetTypeID(creator) == CFStringGetTypeID() &&
                      CFStringGetCString(creator, buffer.data(), buffer.size(), kCFStringEncodingUTF8);
    CFRelease(creator);
    return read && std::string(buffer.data()).rfind("pid " + std::to_string(getpid()) + ",", 0) == 0;
}

uint64_t accumulated_gpu_time(io_registry_entry_t entry)
{
    auto* usage = static_cast<CFArrayRef>(property(entry, usage_key));
    if (!usage)
        return 0;

    uint64_t total = 0;
    if (CFGetTypeID(usage) == CFArrayGetTypeID()) {
        CFStringRef key = CFStringCreateWithCString(kCFAllocatorDefault, gpu_time_key, kCFStringEncodingUTF8);
        for (CFIndex i = 0; i < CFArrayGetCount(usage); i++) {
            auto* item = static_cast<CFDictionaryRef>(CFArrayGetValueAtIndex(usage, i));
            auto* value = static_cast<CFNumberRef>(CFDictionaryGetValue(item, key));
            int64_t nanoseconds = 0;
            if (value && CFNumberGetValue(value, kCFNumberSInt64Type, &nanoseconds))
                total += static_cast<uint64_t>(nanoseconds);
        }
        CFRelease(key);
    }
    CFRelease(usage);
    return total;
}

}

std::optional<uint64_t> read_process_gpu_time_ns()
{
    io_iterator_t accelerators = IO_OBJECT_NULL;
    const kern_return_t kr = IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceMatching(accelerator_class), &accelerators);
    if (kr != KERN_SUCCESS) {
        report_failure("Process GPU", "IOServiceGetMatchingServices({}) failed: {:#x}", accelerator_class, kr);
        return std::nullopt;
    }

    uint64_t total = 0;
    for (io_service_t accelerator; (accelerator = IOIteratorNext(accelerators)) != IO_OBJECT_NULL; IOObjectRelease(accelerator)) {
        io_iterator_t clients = IO_OBJECT_NULL;
        if (IORegistryEntryCreateIterator(accelerator, kIOServicePlane, kIORegistryIterateRecursively, &clients) != KERN_SUCCESS)
            continue;
        for (io_registry_entry_t client; (client = IOIteratorNext(clients)) != IO_OBJECT_NULL; IOObjectRelease(client))
            if (created_by_this_process(client))
                total += accumulated_gpu_time(client);
        IOObjectRelease(clients);
    }
    IOObjectRelease(accelerators);
    clear_diagnostic("Process GPU");
    return total;
}
