#include <algorithm>
#include <iterator>
#include "process_usage.h"

namespace {

constexpr uint64_t ns_per_us = 1000;
constexpr uint64_t full_percent = 100;

}

void accumulate_gpu_time(process_time_state& state, uint32_t pid, const std::vector<process_sample>& samples)
{
    std::vector<process_sample> mine;
    std::copy_if(samples.begin(), samples.end(), std::back_inserter(mine), [&](const process_sample& sample) {
        return sample.pid == pid && sample.timestamp_us > state.last_timestamp_us;
    });
    std::sort(mine.begin(), mine.end(), [](const process_sample& a, const process_sample& b) { return a.timestamp_us < b.timestamp_us; });

    for (const auto& sample : mine) {
        if (state.last_timestamp_us != 0)
            state.total_ns += (sample.timestamp_us - state.last_timestamp_us) * ns_per_us * sample.sm_utilization / full_percent;
        state.last_timestamp_us = sample.timestamp_us;
    }
}
