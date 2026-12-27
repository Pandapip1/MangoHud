#include "diagnostics.h"
#include <set>
#include <vector>
#include "key_state.h"
#include "keybinds.h"

bool keys_are_pressed(const std::vector<KeySym>& keys, const char*)
{
   if (keys.empty())
      return false;

   static std::set<KeySym> reported;
   for (KeySym keysym : keys) {
      const auto keycode = darwin::keycode_from_keysym(static_cast<uint32_t>(keysym));
      if (const auto* e = std::get_if<darwin::host_error>(&keycode)) {
         if (reported.insert(keysym).second)
            report_failure("Hotkeys", "{}: {}", e->operation, e->message);
         return false;
      }
      if (!darwin::key_is_down(std::get<uint16_t>(keycode)))
         return false;
   }
   return true;
}
