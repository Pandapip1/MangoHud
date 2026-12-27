#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <algorithm>
#include <array>
#include "diagnostics.h"
#include "device.h"

namespace {

constexpr const char* hid_service = "AppleDeviceManagementHIDEventService";
constexpr const char* percent_key = "BatteryPercent";
constexpr const char* product_key = "Product";
constexpr int low_max = 25;
constexpr int normal_max = 49;
constexpr int high_max = 74;

struct reading {
    std::string name;
    int percent;
};

std::string to_std(CFStringRef ref)
{
    std::array<char, 256> buffer;
    if (!ref || !CFStringGetCString(ref, buffer.data(), buffer.size(), kCFStringEncodingUTF8))
        return {};
    return buffer.data();
}

std::vector<reading> read_devices()
{
    std::vector<reading> found;
    io_iterator_t iterator = IO_OBJECT_NULL;
    const kern_return_t kr = IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceMatching(hid_service), &iterator);
    if (kr != KERN_SUCCESS) {
        report_failure("Devices", "IOServiceGetMatchingServices({}) failed: {:#x}", hid_service, kr);
        return found;
    }

    for (io_service_t service; (service = IOIteratorNext(iterator)) != IO_OBJECT_NULL; IOObjectRelease(service)) {
        CFStringRef percent_name = CFStringCreateWithCString(kCFAllocatorDefault, percent_key, kCFStringEncodingUTF8);
        CFStringRef product_name = CFStringCreateWithCString(kCFAllocatorDefault, product_key, kCFStringEncodingUTF8);
        auto* percent = static_cast<CFNumberRef>(IORegistryEntryCreateCFProperty(service, percent_name, kCFAllocatorDefault, 0));
        auto* product = static_cast<CFStringRef>(IORegistryEntryCreateCFProperty(service, product_name, kCFAllocatorDefault, 0));
        CFRelease(percent_name);
        CFRelease(product_name);

        int value = 0;
        if (percent && CFNumberGetValue(percent, kCFNumberIntType, &value))
            found.push_back({to_std(product), value});
        if (percent)
            CFRelease(percent);
        if (product)
            CFRelease(product);
    }
    IOObjectRelease(iterator);
    return found;
}

}

std::mutex device_lock;
std::vector<device_batt> device_data;
bool device_found = false;
int device_count = 0;

void device_update(const struct overlay_params&)
{
    std::unique_lock<std::mutex> l(device_lock);
    device_found = !read_devices().empty();
}

void device_info()
{
    std::unique_lock<std::mutex> l(device_lock);
    device_data.clear();
    for (const auto& device : read_devices()) {
        device_batt entry{};
        entry.name = device.name;
        entry.report_percent = true;
        entry.battery_percent = std::to_string(device.percent);
        entry.battery = device.percent <= low_max ? "Low" : device.percent <= normal_max ? "Normal" : device.percent <= high_max ? "High" : "Full";
        device_data.push_back(entry);
    }
    std::sort(device_data.begin(), device_data.end(), [](const device_batt& a, const device_batt& b) { return a.name < b.name; });
    device_count = static_cast<int>(device_data.size());
}
