#include <Carbon/Carbon.h>
#include <xkbcommon/xkbcommon-keysyms.h>
#include <cstdio>
#include "key_state.h"

static int failures = 0;

#define CHECK(cond) \
   do { if (!(cond)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static void check_keycode(uint32_t keysym, uint16_t expected)
{
   const auto result = darwin::keycode_from_keysym(keysym);
   const auto* code = std::get_if<uint16_t>(&result);
   CHECK(code != nullptr);
   if (code)
      CHECK(*code == expected);
}

int main()
{
   for (uint32_t keysym : {XKB_KEY_Shift_L, XKB_KEY_Shift_R, XKB_KEY_Control_L, XKB_KEY_F1, XKB_KEY_F2, XKB_KEY_F3,
                           XKB_KEY_F4, XKB_KEY_F9, XKB_KEY_F10, XKB_KEY_F11, XKB_KEY_F12}) {
      const auto result = darwin::keycode_from_keysym(keysym);
      CHECK(std::holds_alternative<uint16_t>(result));
   }

   check_keycode(XKB_KEY_F12, kVK_F12);
   check_keycode(XKB_KEY_Shift_R, kVK_RightShift);
   check_keycode(XKB_KEY_a, kVK_ANSI_A);

   const auto unknown = darwin::keycode_from_keysym(XKB_KEY_Greek_alpha);
   CHECK(std::holds_alternative<darwin::host_error>(unknown));

   return failures == 0 ? 0 : 1;
}
