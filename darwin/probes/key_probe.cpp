#include <ApplicationServices/ApplicationServices.h>
#include <Carbon/Carbon.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <ctime>

namespace {

constexpr const char* log_variable = "KEY_PROBE_LOG";
constexpr const char* default_log = "key-probe.log";
constexpr useconds_t poll_interval_us = 10000;
constexpr int listen_seconds = 300;
constexpr int hold_seconds = 2;
constexpr uint16_t watched_key = kVK_F12;

}

int main()
{
   const char* path = getenv(log_variable);
   FILE* log = std::fopen(path ? path : default_log, "w");
   if (!log)
      return 1;

   std::fprintf(log, "listen_access_preflight=%d\n", CGPreflightListenEventAccess());
   std::fprintf(log, "post_access_preflight=%d\n", CGPreflightPostEventAccess());
   std::fprintf(log, "listening up to %d s; exits when key %u is held %d s\n", listen_seconds, watched_key, hold_seconds);
   std::fflush(log);

   const time_t end = time(nullptr) + listen_seconds;
   time_t held_since = 0;
   bool previous[kVK_JIS_Kana + 1] = {};
   int seen = 0;
   while (time(nullptr) < end) {
      for (uint16_t code = 0; code <= kVK_JIS_Kana; code++) {
         const bool down = CGEventSourceKeyState(kCGEventSourceStateCombinedSessionState, code);
         if (down && !previous[code]) {
            std::fprintf(log, "key_down code=%u\n", code);
            std::fflush(log);
            seen++;
         }
         previous[code] = down;
      }
      if (previous[watched_key]) {
         if (!held_since)
            held_since = time(nullptr);
         if (time(nullptr) - held_since >= hold_seconds) {
            std::fprintf(log, "held key %u for %d s\n", watched_key, hold_seconds);
            break;
         }
      } else {
         held_since = 0;
      }
      usleep(poll_interval_us);
   }
   std::fprintf(log, "done keys_seen=%d\n", seen);
   std::fclose(log);
   return 0;
}
