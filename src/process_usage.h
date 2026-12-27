#pragma once
#ifndef MANGOHUD_PROCESS_USAGE_H
#define MANGOHUD_PROCESS_USAGE_H

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

struct process_usage {
    float cpu_percent = 0.f;
    float gpu_percent = 0.f;
    bool gpu_available = false;
};

struct process_clock {
    uint64_t wall_ns;
    uint64_t cpu_ns;
    std::optional<uint64_t> gpu_ns;
};

extern process_usage g_process_usage;

float busy_percent(uint64_t previous_ns, uint64_t current_ns, uint64_t wall_ns, unsigned divisor);
process_usage next_usage(const process_clock& previous, const process_clock& current, unsigned cores);
void update_process_usage(process_usage& usage, std::optional<uint64_t> gpu_ns);

std::optional<uint64_t> read_process_gpu_time_ns();
std::optional<uint64_t> gpu_time_from_fdinfo(const std::vector<std::string>& fdinfo_texts);

struct process_sample {
    uint32_t pid;
    uint64_t timestamp_us;
    uint32_t sm_utilization;
};

struct process_time_state {
    uint64_t last_timestamp_us = 0;
    uint64_t total_ns = 0;
};

void accumulate_gpu_time(process_time_state& state, uint32_t pid, const std::vector<process_sample>& samples);

#endif
