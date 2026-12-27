#include <map>
#include <set>
#include <sstream>
#include "process_usage.h"

namespace {

constexpr const char* driver_key = "drm-driver:";
constexpr const char* client_key = "drm-client-id:";
constexpr const char* engine_prefix = "drm-engine-";

struct engine_rule {
    const char* driver;
    std::vector<const char*> engines;
};

// The engines the device-wide GPU load of the same driver reads in mangohud-next/server/metrics/gpu.
const std::vector<engine_rule> rules = {
    {"amdgpu", {"gfx"}},
    {"i915", {"render"}},
    {"xe", {"render"}},
    {"panfrost", {"fragment", "vertex-tiler"}},
    {"msm", {"gpu"}},
};

struct client {
    std::string driver;
    std::string id;
    std::map<std::string, uint64_t> engine_ns;
};

client parse(const std::string& text)
{
    client result;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        const auto colon = line.find(':');
        if (colon == std::string::npos)
            continue;
        const std::string key = line.substr(0, colon + 1);
        std::string value = line.substr(colon + 1);
        value.erase(0, value.find_first_not_of(" \t"));

        if (key == driver_key)
            result.driver = value;
        else if (key == client_key)
            result.id = value;
        else if (key.rfind(engine_prefix, 0) == 0) {
            const std::string engine = key.substr(std::string(engine_prefix).size(), key.size() - std::string(engine_prefix).size() - 1);
            result.engine_ns[engine] = std::stoull(value);
        }
    }
    return result;
}

}

std::optional<uint64_t> gpu_time_from_fdinfo(const std::vector<std::string>& fdinfo_texts)
{
    std::set<std::pair<std::string, std::string>> seen;
    std::optional<uint64_t> total;

    for (const auto& text : fdinfo_texts) {
        const client entry = parse(text);
        if (entry.driver.empty() || entry.id.empty() || !seen.insert({entry.driver, entry.id}).second)
            continue;

        for (const auto& rule : rules) {
            if (entry.driver != rule.driver)
                continue;
            uint64_t time = 0;
            for (const char* engine : rule.engines) {
                const auto it = entry.engine_ns.find(engine);
                if (it != entry.engine_ns.end())
                    time += it->second;
            }
            total = total.value_or(0) + time;
        }
    }
    return total;
}
