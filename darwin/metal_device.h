#pragma once
#ifndef MANGOHUD_DARWIN_METAL_DEVICE_H
#define MANGOHUD_DARWIN_METAL_DEVICE_H

#include <cstdint>
#include "host_stats.h"

namespace darwin {

host_result<uint64_t> recommended_working_set_bytes(uint64_t registry_id);

}

#endif
