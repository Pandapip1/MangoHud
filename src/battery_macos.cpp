#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <optional>
#include <string>
#include <vector>
#include "diagnostics.h"
#include "battery.h"

namespace {

constexpr const char* battery_service = "AppleSmartBattery";
constexpr const char* percent_key = "CurrentCapacity";
constexpr const char* charging_key = "IsCharging";
constexpr const char* external_key = "ExternalConnected";
constexpr const char* minutes_key = "TimeRemaining";
constexpr const char* amperage_key = "Amperage";
constexpr const char* voltage_key = "Voltage";
constexpr float minutes_per_hour = 60.f;
constexpr float milli = 1000.f;

class battery_properties {
public:
    battery_properties()
    {
        io_service_t service = IOServiceGetMatchingService(kIOMainPortDefault, IOServiceMatching(battery_service));
        if (service == IO_OBJECT_NULL)
            return;
        const kern_return_t kr = IORegistryEntryCreateCFProperties(service, &m_properties, kCFAllocatorDefault, 0);
        IOObjectRelease(service);
        if (kr != KERN_SUCCESS) {
            report_failure("Battery", "Battery: reading {} failed: {:#x}", battery_service, kr);
            m_properties = nullptr;
        }
    }

    ~battery_properties()
    {
        if (m_properties)
            CFRelease(m_properties);
    }

    battery_properties(const battery_properties&) = delete;
    battery_properties& operator=(const battery_properties&) = delete;

    bool present() const { return m_properties != nullptr; }

    std::optional<int64_t> integer(const char* key) const
    {
        CFStringRef name = CFStringCreateWithCString(kCFAllocatorDefault, key, kCFStringEncodingUTF8);
        auto* value = static_cast<CFNumberRef>(CFDictionaryGetValue(m_properties, name));
        CFRelease(name);
        int64_t out = 0;
        if (!value || CFGetTypeID(value) != CFNumberGetTypeID() || !CFNumberGetValue(value, kCFNumberSInt64Type, &out))
            return std::nullopt;
        return out;
    }

    std::optional<bool> boolean(const char* key) const
    {
        CFStringRef name = CFStringCreateWithCString(kCFAllocatorDefault, key, kCFStringEncodingUTF8);
        auto* value = static_cast<CFBooleanRef>(CFDictionaryGetValue(m_properties, name));
        CFRelease(name);
        if (!value || CFGetTypeID(value) != CFBooleanGetTypeID())
            return std::nullopt;
        return CFBooleanGetValue(value);
    }

private:
    CFMutableDictionaryRef m_properties = nullptr;
};

}

BatteryStats Battery_Stats;

void BatteryStats::numBattery()
{
    batt_count = battery_properties().present() ? 1 : 0;
    batt_check = true;
}

void BatteryStats::update()
{
    if (!batt_check) {
        numBattery();
        if (batt_count == 0)
            report_failure("Battery", "No battery found");
    }

    if (batt_count > 0) {
        current_watt = getPower();
        current_percent = getPercent();
        remaining_time = getTimeRemaining();
        if (battery_properties().present())
            clear_diagnostic("Battery");
    }
}

float BatteryStats::getPower()
{
    battery_properties battery;
    const auto amperage = battery.integer(amperage_key);
    const auto voltage = battery.integer(voltage_key);
    if (!amperage || !voltage) {
        report_failure("Battery", "Battery: {} or {} missing", amperage_key, voltage_key);
        return current_watt;
    }
    if (*amperage >= 0)
        return 0.0f;
    return (-static_cast<float>(*amperage) / milli) * (static_cast<float>(*voltage) / milli);
}

float BatteryStats::getPercent()
{
    battery_properties battery;
    const auto percent = battery.integer(percent_key);
    if (!percent) {
        report_failure("Battery", "Battery: {} missing", percent_key);
        return current_percent;
    }
    const auto charging = battery.boolean(charging_key);
    const auto external = battery.boolean(external_key);
    current_status = charging.value_or(false) ? "Charging" : (external.value_or(false) ? "Not charging" : "Discharging");
    return static_cast<float>(*percent);
}

float BatteryStats::getTimeRemaining()
{
    battery_properties battery;
    const auto minutes = battery.integer(minutes_key);
    const auto external = battery.boolean(external_key);
    if (!minutes || external.value_or(false))
        return 0.0f;
    return static_cast<float>(*minutes) / minutes_per_hour;
}
