#include "key_state.h"

#include <ApplicationServices/ApplicationServices.h>
#include <Carbon/Carbon.h>
#include <xkbcommon/xkbcommon-keysyms.h>
#include <array>
#include <string>

namespace darwin {

namespace {

struct key_mapping {
   uint32_t keysym;
   uint16_t keycode;
};

constexpr std::array keys = {
   key_mapping{XKB_KEY_Shift_L, kVK_Shift},
   key_mapping{XKB_KEY_Shift_R, kVK_RightShift},
   key_mapping{XKB_KEY_Control_L, kVK_Control},
   key_mapping{XKB_KEY_Control_R, kVK_RightControl},
   key_mapping{XKB_KEY_Alt_L, kVK_Option},
   key_mapping{XKB_KEY_Alt_R, kVK_RightOption},
   key_mapping{XKB_KEY_Super_L, kVK_Command},
   key_mapping{XKB_KEY_Super_R, kVK_RightCommand},
   key_mapping{XKB_KEY_space, kVK_Space},
   key_mapping{XKB_KEY_Return, kVK_Return},
   key_mapping{XKB_KEY_Tab, kVK_Tab},
   key_mapping{XKB_KEY_Escape, kVK_Escape},
   key_mapping{XKB_KEY_BackSpace, kVK_Delete},
   key_mapping{XKB_KEY_Left, kVK_LeftArrow},
   key_mapping{XKB_KEY_Right, kVK_RightArrow},
   key_mapping{XKB_KEY_Up, kVK_UpArrow},
   key_mapping{XKB_KEY_Down, kVK_DownArrow},
   key_mapping{XKB_KEY_Home, kVK_Home},
   key_mapping{XKB_KEY_End, kVK_End},
   key_mapping{XKB_KEY_Page_Up, kVK_PageUp},
   key_mapping{XKB_KEY_Page_Down, kVK_PageDown},
   key_mapping{XKB_KEY_F1, kVK_F1},
   key_mapping{XKB_KEY_F2, kVK_F2},
   key_mapping{XKB_KEY_F3, kVK_F3},
   key_mapping{XKB_KEY_F4, kVK_F4},
   key_mapping{XKB_KEY_F5, kVK_F5},
   key_mapping{XKB_KEY_F6, kVK_F6},
   key_mapping{XKB_KEY_F7, kVK_F7},
   key_mapping{XKB_KEY_F8, kVK_F8},
   key_mapping{XKB_KEY_F9, kVK_F9},
   key_mapping{XKB_KEY_F10, kVK_F10},
   key_mapping{XKB_KEY_F11, kVK_F11},
   key_mapping{XKB_KEY_F12, kVK_F12},
   key_mapping{XKB_KEY_F13, kVK_F13},
   key_mapping{XKB_KEY_F14, kVK_F14},
   key_mapping{XKB_KEY_F15, kVK_F15},
   key_mapping{XKB_KEY_F16, kVK_F16},
   key_mapping{XKB_KEY_F17, kVK_F17},
   key_mapping{XKB_KEY_F18, kVK_F18},
   key_mapping{XKB_KEY_F19, kVK_F19},
   key_mapping{XKB_KEY_F20, kVK_F20},
   key_mapping{XKB_KEY_a, kVK_ANSI_A}, key_mapping{XKB_KEY_b, kVK_ANSI_B}, key_mapping{XKB_KEY_c, kVK_ANSI_C},
   key_mapping{XKB_KEY_d, kVK_ANSI_D}, key_mapping{XKB_KEY_e, kVK_ANSI_E}, key_mapping{XKB_KEY_f, kVK_ANSI_F},
   key_mapping{XKB_KEY_g, kVK_ANSI_G}, key_mapping{XKB_KEY_h, kVK_ANSI_H}, key_mapping{XKB_KEY_i, kVK_ANSI_I},
   key_mapping{XKB_KEY_j, kVK_ANSI_J}, key_mapping{XKB_KEY_k, kVK_ANSI_K}, key_mapping{XKB_KEY_l, kVK_ANSI_L},
   key_mapping{XKB_KEY_m, kVK_ANSI_M}, key_mapping{XKB_KEY_n, kVK_ANSI_N}, key_mapping{XKB_KEY_o, kVK_ANSI_O},
   key_mapping{XKB_KEY_p, kVK_ANSI_P}, key_mapping{XKB_KEY_q, kVK_ANSI_Q}, key_mapping{XKB_KEY_r, kVK_ANSI_R},
   key_mapping{XKB_KEY_s, kVK_ANSI_S}, key_mapping{XKB_KEY_t, kVK_ANSI_T}, key_mapping{XKB_KEY_u, kVK_ANSI_U},
   key_mapping{XKB_KEY_v, kVK_ANSI_V}, key_mapping{XKB_KEY_w, kVK_ANSI_W}, key_mapping{XKB_KEY_x, kVK_ANSI_X},
   key_mapping{XKB_KEY_y, kVK_ANSI_Y}, key_mapping{XKB_KEY_z, kVK_ANSI_Z},
   key_mapping{XKB_KEY_0, kVK_ANSI_0}, key_mapping{XKB_KEY_1, kVK_ANSI_1}, key_mapping{XKB_KEY_2, kVK_ANSI_2},
   key_mapping{XKB_KEY_3, kVK_ANSI_3}, key_mapping{XKB_KEY_4, kVK_ANSI_4}, key_mapping{XKB_KEY_5, kVK_ANSI_5},
   key_mapping{XKB_KEY_6, kVK_ANSI_6}, key_mapping{XKB_KEY_7, kVK_ANSI_7}, key_mapping{XKB_KEY_8, kVK_ANSI_8},
   key_mapping{XKB_KEY_9, kVK_ANSI_9},
};

}

host_result<uint16_t> keycode_from_keysym(uint32_t keysym)
{
   for (const auto& key : keys)
      if (key.keysym == keysym)
         return key.keycode;
   return host_error{"keycode_from_keysym", static_cast<int>(keysym), "no macOS key code for keysym " + std::to_string(keysym)};
}

bool key_is_down(uint16_t keycode)
{
   return CGEventSourceKeyState(kCGEventSourceStateCombinedSessionState, keycode);
}

}
