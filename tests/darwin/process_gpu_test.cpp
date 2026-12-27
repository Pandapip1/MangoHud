#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>
#include "gpu_spin.h"
#include "process_usage.h"

static int failures = 0;

#define CHECK(cond) \
   do { if (!(cond)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

int main()
{
   std::atomic<bool> stop{false};
   std::atomic<bool> spin_ran{false};
   std::thread gpu([&stop, &spin_ran] { spin_ran = gpu_spin_until(stop); });
   std::this_thread::sleep_for(std::chrono::seconds(1));

   const auto before = read_process_gpu_time_ns();
   std::this_thread::sleep_for(std::chrono::seconds(2));
   const auto after = read_process_gpu_time_ns();
   stop = true;
   gpu.join();

   CHECK(spin_ran);
   CHECK(before.has_value() && after.has_value());
   if (before && after)
      CHECK(*after > *before);
   return failures == 0 ? 0 : 1;
}
