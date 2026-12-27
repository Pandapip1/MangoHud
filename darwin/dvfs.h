#pragma once
#ifndef MANGOHUD_DARWIN_DVFS_H
#define MANGOHUD_DARWIN_DVFS_H

#include <cstdint>
#include <vector>
#include "host_stats.h"

namespace darwin {

constexpr const char* efficiency_cluster_states = "voltage-states1-sram";
constexpr const char* performance_cluster_states = "voltage-states5-sram";
constexpr const char* gpu_states = "voltage-states9";

host_result<std::vector<uint32_t>> dvfs_frequencies_hz(const char* property);

}

#endif
