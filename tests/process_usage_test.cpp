#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>
#include "process_usage.h"

static int failures = 0;

#define CHECK(cond) \
   do { if (!(cond)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static void test_busy_percent()
{
   CHECK(busy_percent(0, 50, 100, 1) == 50.f);
   CHECK(busy_percent(100, 150, 100, 4) == 12.5f);
   CHECK(busy_percent(0, 400, 100, 2) == 100.f);
   CHECK(busy_percent(10, 5, 100, 1) == 0.f);
   CHECK(busy_percent(0, 50, 0, 1) == 0.f);
   CHECK(busy_percent(0, 50, 100, 0) == 0.f);
}

static void test_next_usage()
{
   const process_clock before{1000, 100, 0};
   const process_clock after{2000, 600, 250};
   const auto usage = next_usage(before, after, 4);
   CHECK(usage.cpu_percent == 12.5f);
   CHECK(usage.gpu_available);
   CHECK(usage.gpu_percent == 25.f);

   const auto without_gpu = next_usage(before, process_clock{2000, 600, std::nullopt}, 4);
   CHECK(!without_gpu.gpu_available);
   CHECK(without_gpu.gpu_percent == 0.f);
}

static void test_accumulate()
{
   process_time_state state;
   accumulate_gpu_time(state, 7, {{7, 1000000, 50}});
   CHECK(state.total_ns == 0 && state.last_timestamp_us == 1000000);

   accumulate_gpu_time(state, 7, {{7, 1500000, 50}, {9, 1500000, 100}, {7, 2000000, 100}});
   CHECK(state.total_ns == 250000000ull + 500000000ull);
   CHECK(state.last_timestamp_us == 2000000);

   accumulate_gpu_time(state, 7, {{7, 1900000, 100}});
   CHECK(state.total_ns == 750000000ull);
}

static void test_cpu_percent()
{
   process_usage usage;
   update_process_usage(usage, std::nullopt);

   std::atomic<bool> stop{false};
   std::thread worker([&stop] {
      volatile uint64_t sink = 0;
      while (!stop)
         sink = sink + 1;
   });
   std::this_thread::sleep_for(std::chrono::milliseconds(500));
   update_process_usage(usage, std::nullopt);
   stop = true;
   worker.join();

   const unsigned cores = std::max(1u, std::thread::hardware_concurrency());
   constexpr float duty_floor = 0.5f;
   CHECK(usage.cpu_percent >= duty_floor * 100.f / cores);
   CHECK(usage.cpu_percent <= 100.f);
}

static void test_fdinfo()
{
   const std::string amd_first =
      "pos:\t0\ndrm-driver:\tamdgpu\ndrm-client-id:\t7\ndrm-engine-gfx:\t1000 ns\ndrm-engine-compute:\t500 ns\ndrm-engine-dec:\t900 ns\n";
   const std::string amd_second =
      "pos:\t0\ndrm-driver:\tamdgpu\ndrm-client-id:\t8\ndrm-engine-gfx:\t250 ns\n";
   const std::string intel =
      "drm-driver:\ti915\ndrm-client-id:\t3\ndrm-engine-render:\t40 ns\ndrm-engine-copy:\t9 ns\n";
   const std::string unknown = "drm-driver:\tnouveau\ndrm-client-id:\t1\ndrm-engine-gfx:\t77 ns\n";

   CHECK(gpu_time_from_fdinfo({amd_first, amd_second}) == 1250ull);
   CHECK(gpu_time_from_fdinfo({amd_first, amd_first}) == 1000ull);
   CHECK(gpu_time_from_fdinfo({amd_first, intel}) == 1040ull);
   CHECK(!gpu_time_from_fdinfo({unknown}).has_value());
   CHECK(!gpu_time_from_fdinfo({}).has_value());
}

int main()
{
   test_busy_percent();
   test_next_usage();
   test_accumulate();
   test_cpu_percent();
   test_fdinfo();
   return failures == 0 ? 0 : 1;
}
