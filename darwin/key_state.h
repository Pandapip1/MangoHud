#pragma once
#ifndef MANGOHUD_DARWIN_KEY_STATE_H
#define MANGOHUD_DARWIN_KEY_STATE_H

#include <cstdint>
#include "host_stats.h"

namespace darwin {

host_result<uint16_t> keycode_from_keysym(uint32_t keysym);
bool key_is_down(uint16_t keycode);

}

#endif
