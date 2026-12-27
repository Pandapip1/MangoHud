#include <IOKit/IOKitLib.h>
#include "diagnostics.h"
#include "gpu.h"

namespace {

constexpr const char* accelerator_class = "IOAccelerator";
constexpr uint32_t apple_vendor_id = 0x106b;
constexpr const char* apple_driver = "agx";

}

GPUS::GPUS(const overlay_params* early_params) {
    auto params = early_params ? early_params : get_params().get();

    io_iterator_t iterator = IO_OBJECT_NULL;
    const kern_return_t kr = IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceMatching(accelerator_class), &iterator);
    if (kr != KERN_SUCCESS) {
        report_failure("GPU", "IOServiceGetMatchingServices({}) failed: {:#x}", accelerator_class, kr);
        return;
    }

    unsigned idx = 0;
    for (io_service_t service; (service = IOIteratorNext(iterator)) != IO_OBJECT_NULL; IOObjectRelease(service)) {
        io_name_t name;
        if (IORegistryEntryGetName(service, name) != KERN_SUCCESS) {
            report_failure("GPU", "IORegistryEntryGetName failed on an {} entry", accelerator_class);
            continue;
        }

        auto ptr = std::make_shared<GPU>(name, apple_vendor_id, 0, "", apple_driver);
        if (params->gpu_list.size() == 1 && params->gpu_list[0] == idx)
            ptr->is_active = true;
        idx++;

        available_gpus.emplace_back(ptr);
        SPDLOG_DEBUG("GPU Found: {}, driver: {}", name, apple_driver);
    }
    IOObjectRelease(iterator);
}
