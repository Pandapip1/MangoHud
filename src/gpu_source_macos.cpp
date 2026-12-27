#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <algorithm>
#include <optional>
#include <mutex>
#include "diagnostics.h"
#include "gpu_source.h"
#include "host_stats.h"
#include "ioreport.h"
#include "metal_device.h"
#include "smc.h"

namespace {

constexpr const char* gpu_temperature_prefix = "Tg";
constexpr double percent = 100.0;
constexpr float bytes_per_gib = 1024.f * 1024.f * 1024.f;
constexpr const char* accelerator_class = "IOAccelerator";
constexpr const char* statistics_key = "PerformanceStatistics";
constexpr const char* in_use_memory_key = "In use system memory";

struct accelerator_memory {
    uint64_t registry_id;
    double in_use_bytes;
};

std::optional<accelerator_memory> read_accelerator_memory(const std::string& name)
{
    io_iterator_t iterator = IO_OBJECT_NULL;
    if (IOServiceGetMatchingServices(kIOMainPortDefault, IOServiceMatching(accelerator_class), &iterator) != KERN_SUCCESS)
        return std::nullopt;

    std::optional<accelerator_memory> memory;
    for (io_service_t service; (service = IOIteratorNext(iterator)) != IO_OBJECT_NULL; IOObjectRelease(service)) {
        io_name_t entry_name;
        uint64_t registry_id = 0;
        if (IORegistryEntryGetName(service, entry_name) != KERN_SUCCESS || name != entry_name ||
            IORegistryEntryGetRegistryEntryID(service, &registry_id) != KERN_SUCCESS)
            continue;

        CFStringRef statistics_name = CFStringCreateWithCString(kCFAllocatorDefault, statistics_key, kCFStringEncodingUTF8);
        auto* statistics = static_cast<CFDictionaryRef>(IORegistryEntryCreateCFProperty(service, statistics_name, kCFAllocatorDefault, 0));
        CFRelease(statistics_name);
        if (!statistics)
            continue;

        CFStringRef memory_name = CFStringCreateWithCString(kCFAllocatorDefault, in_use_memory_key, kCFStringEncodingUTF8);
        auto* value = static_cast<CFNumberRef>(CFDictionaryGetValue(statistics, memory_name));
        CFRelease(memory_name);
        int64_t bytes = 0;
        if (value && CFNumberGetValue(value, kCFNumberSInt64Type, &bytes))
            memory = accelerator_memory{registry_id, static_cast<double>(bytes)};
        CFRelease(statistics);
    }
    IOObjectRelease(iterator);
    return memory;
}


class AppleGPU : public GPUMetricsSource {
public:
    explicit AppleGPU(std::string name) : m_name(std::move(name))
    {
        auto sampler = darwin::ioreport_sampler::open();
        if (auto* e = std::get_if<darwin::host_error>(&sampler))
            report_failure("GPU", "IOReport unavailable: {} ({}, {})", e->operation, e->code, e->message);
        else
            m_sampler = std::move(std::get<std::unique_ptr<darwin::ioreport_sampler>>(sampler));

        auto opened = darwin::smc::open();
        if (auto* e = std::get_if<darwin::host_error>(&opened)) {
            report_failure("GPU", "SMC unavailable: {} ({}, {})", e->operation, e->code, e->message);
            return;
        }
        m_smc = std::move(std::get<std::unique_ptr<darwin::smc>>(opened));

        auto count = m_smc->key_count();
        if (auto* e = std::get_if<darwin::host_error>(&count)) {
            report_failure("GPU", "SMC key count failed: {} ({}, {})", e->operation, e->code, e->message);
            return;
        }
        for (uint32_t i = 0; i < std::get<uint32_t>(count); i++) {
            auto key = m_smc->key_at(i);
            if (const auto* name = std::get_if<std::string>(&key); name && name->rfind(gpu_temperature_prefix, 0) == 0)
                m_temperature_keys.push_back(*name);
        }
    }

    gpu_metrics copy_metrics() override
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_sampler) {
            auto reading = m_sampler->read();
            if (const auto* e = std::get_if<darwin::host_error>(&reading)) {
                report_failure("GPU load and power", "IOReport read failed: {} ({}, {})", e->operation, e->code, e->message);
            } else {
                clear_diagnostic("GPU load and power");
                const auto& r = std::get<darwin::ioreport_reading>(reading);
                m_metrics.load = static_cast<int>(r.gpu_active_fraction * percent);
                m_metrics.powerUsage = static_cast<float>(r.gpu_power_watts);
                m_metrics.CoreClock = static_cast<int>(r.gpu_frequency_mhz);
            }
        }

        const auto memory = read_accelerator_memory(m_name);
        if (!memory) {
            report_failure("GPU memory", "{} has no {} in {}", m_name, in_use_memory_key, statistics_key);
        } else {
            auto allowance = darwin::recommended_working_set_bytes(memory->registry_id);
            if (const auto* e = std::get_if<darwin::host_error>(&allowance)) {
                report_failure("GPU memory", "{} ({}, {})", e->operation, e->code, e->message);
            } else {
                clear_diagnostic("GPU memory");
                m_metrics.memoryTotal = std::get<uint64_t>(allowance) / bytes_per_gib;
                m_metrics.sys_vram_used = static_cast<float>(memory->in_use_bytes) / bytes_per_gib;
            }
        }

        double hottest = 0;
        for (const auto& key : m_temperature_keys) {
            auto value = m_smc->read_number(key);
            if (const auto* e = std::get_if<darwin::host_error>(&value))
                report_failure("GPU temperature", "SMC read failed: {} ({}, {})", e->operation, e->code, e->message);
            else {
                clear_diagnostic("GPU temperature");
                hottest = std::max(hottest, std::get<double>(value));
            }
        }
        m_metrics.temp = static_cast<int>(hottest);
        return m_metrics;
    }

    void pause() override {}
    void resume() override {}

private:
    std::string m_name;
    std::mutex m_mutex;
    gpu_metrics m_metrics;
    std::unique_ptr<darwin::ioreport_sampler> m_sampler;
    std::unique_ptr<darwin::smc> m_smc;
    std::vector<std::string> m_temperature_keys;
};

}

std::unique_ptr<GPUMetricsSource> make_gpu_metrics_source(
    const std::string& drm_node, uint32_t, uint32_t, const char*, const std::string&
) {
    return std::make_unique<AppleGPU>(drm_node);
}
