#include <algorithm>
#include <optional>
#include "diagnostics.h"
#include "cpu.h"
#include "host_stats.h"
#include "ioreport.h"
#include "smc.h"

namespace {

constexpr const char* cpu_temperature_prefix = "Tp";
constexpr const char* fan_speed_key = "F0Ac";
constexpr const char* cpu_power_key = "PZCU";

void report(const char* component, const darwin::host_error& e)
{
    report_failure(component, "{} ({}, {})", e.operation, e.code, e.message);
}

bool reading_is_stale = true;
std::optional<darwin::ioreport_reading> cached_reading;

const darwin::ioreport_reading* current_reading()
{
    static auto opened = darwin::ioreport_sampler::open();
    auto* sampler = std::get_if<std::unique_ptr<darwin::ioreport_sampler>>(&opened);
    if (!sampler) {
        report("CPU frequency and power", std::get<darwin::host_error>(opened));
        return nullptr;
    }

    if (reading_is_stale) {
        auto reading = (*sampler)->read();
        if (const auto* e = std::get_if<darwin::host_error>(&reading)) {
            report("CPU frequency and power", *e);
            return nullptr;
        }
        clear_diagnostic("CPU frequency and power");
        cached_reading = std::get<darwin::ioreport_reading>(reading);
        reading_is_stale = false;
    }
    return &*cached_reading;
}

}

CPUStats::CPUStats()
{
}

CPUStats::~CPUStats()
{
}

bool CPUStats::Init()
{
    if (m_inited)
        return true;

    auto ticks = darwin::host_cpu_ticks();
    if (const auto* e = std::get_if<darwin::host_error>(&ticks)) {
        report("CPU load", *e);
        return false;
    }

    m_cpuData.clear();
    const auto& cores = std::get<std::vector<darwin::cpu_ticks>>(ticks);
    for (size_t i = 0; i < cores.size(); i++) {
        CPUData data{};
        data.cpu_id = static_cast<int>(i);
        m_cpuData.push_back(data);
    }
    m_cpuDataTotal = CPUData{};
    m_cpuDataTotal.cpu_id = -1;
    m_inited = true;
    return true;
}

bool CPUStats::Reinit()
{
    m_inited = false;
    return Init();
}

bool CPUStats::UpdateCPUData()
{
    if (!m_inited)
        return false;

    reading_is_stale = true;
    auto ticks = darwin::host_cpu_ticks();
    if (const auto* e = std::get_if<darwin::host_error>(&ticks)) {
        report("CPU load", *e);
        return false;
    }
    clear_diagnostic("CPU load");
    const auto& cores = std::get<std::vector<darwin::cpu_ticks>>(ticks);
    if (cores.size() != m_cpuData.size())
        return Reinit();

    darwin::cpu_ticks sum{};
    for (size_t i = 0; i < cores.size(); i++) {
        calculateCPUData(m_cpuData[i], cores[i].user, cores[i].nice, cores[i].system, cores[i].idle, 0, 0, 0, 0, 0, 0);
        sum.user += cores[i].user;
        sum.nice += cores[i].nice;
        sum.system += cores[i].system;
        sum.idle += cores[i].idle;
    }
    calculateCPUData(m_cpuDataTotal, sum.user, sum.nice, sum.system, sum.idle, 0, 0, 0, 0, 0, 0);

    m_cpuDataTotal.max_core_load = 0;
    for (const auto& data : m_cpuData)
        m_cpuDataTotal.max_core_load = std::max(m_cpuDataTotal.max_core_load, data.percent);

    m_cpuPeriod = static_cast<double>(m_cpuData[0].totalPeriod);
    m_updatedCPUs = true;
    return true;
}

bool CPUStats::UpdateCoreMhz()
{
    const auto* reading = current_reading();
    if (!reading)
        return false;
    if (reading->core_frequency_mhz.size() != m_cpuData.size()) {
        report_failure("CPU frequency and power", "IOReport reports {} cores but the host has {}", reading->core_frequency_mhz.size(), m_cpuData.size());
        return false;
    }

    m_cpuDataTotal.cpu_mhz = 0;
    for (size_t i = 0; i < m_cpuData.size(); i++) {
        m_cpuData[i].mhz = static_cast<int>(reading->core_frequency_mhz[i]);
        m_cpuDataTotal.cpu_mhz = std::max(m_cpuDataTotal.cpu_mhz, m_cpuData[i].mhz);
    }
    return true;
}

bool CPUStats::GetCpuFile()
{
    auto opened = darwin::smc::open();
    if (const auto* e = std::get_if<darwin::host_error>(&opened)) {
        report("CPU temperature", *e);
        return false;
    }
    return true;
}

bool CPUStats::ReadcpuTempFile(int& temp)
{
    static auto opened = darwin::smc::open();
    auto* smc = std::get_if<std::unique_ptr<darwin::smc>>(&opened);
    if (!smc)
        return false;

    static std::vector<std::string> keys;
    static bool listed = false;
    if (!listed) {
        listed = true;
        auto count = (*smc)->key_count();
        if (const auto* e = std::get_if<darwin::host_error>(&count)) {
            report("CPU temperature", *e);
            return false;
        }
        for (uint32_t i = 0; i < std::get<uint32_t>(count); i++) {
            auto key = (*smc)->key_at(i);
            if (const auto* name = std::get_if<std::string>(&key); name && name->rfind(cpu_temperature_prefix, 0) == 0)
                keys.push_back(*name);
        }
    }

    double hottest = 0;
    for (const auto& key : keys) {
        auto value = (*smc)->read_number(key);
        if (const auto* e = std::get_if<darwin::host_error>(&value))
            report("CPU temperature", *e);
        else
            hottest = std::max(hottest, std::get<double>(value));
    }
    temp = static_cast<int>(hottest);
    if (hottest > 0)
        clear_diagnostic("CPU temperature");
    return hottest > 0;
}

bool CPUStats::UpdateCpuTemp()
{
    int temp = 0;
    if (!ReadcpuTempFile(temp))
        return false;
    m_cpuDataTotal.temp = temp;
    return true;
}

bool CPUStats::UpdateCpuPower()
{
    static auto opened = darwin::smc::open();
    auto* smc = std::get_if<std::unique_ptr<darwin::smc>>(&opened);
    if (!smc) {
        report("CPU power", std::get<darwin::host_error>(opened));
        return false;
    }

    auto value = (*smc)->read_number(cpu_power_key);
    if (const auto* e = std::get_if<darwin::host_error>(&value)) {
        report("CPU power", *e);
        return false;
    }
    clear_diagnostic("CPU power");
    m_cpuDataTotal.power = static_cast<float>(std::get<double>(value));
    return true;
}

bool CPUStats::UpdatePlatformFanSpeed()
{
    static auto opened = darwin::smc::open();
    auto* smc = std::get_if<std::unique_ptr<darwin::smc>>(&opened);
    if (!smc)
        return false;

    auto value = (*smc)->read_number(fan_speed_key);
    if (const auto* e = std::get_if<darwin::host_error>(&value)) {
        report("Fan speed", *e);
        return false;
    }
    clear_diagnostic("Fan speed");
    m_platformFanSpeed = static_cast<int>(std::get<double>(value));
    return true;
}

CPUStats cpuStats;
