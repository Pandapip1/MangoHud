#include <cstdint>
#include <cstdio>
#include <vector>
#include <string>
#include <pthread/qos.h>
#include <sys/sysctl.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>
#include <algorithm>
#include "dvfs.h"
#include "ioreport.h"
#include "smc.h"

static int failures = 0;

#define CHECK(cond) \
   do { if (!(cond)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

template <typename T>
static T* ok(darwin::host_result<T>& r)
{
   if (const auto* e = std::get_if<darwin::host_error>(&r)) {
      std::fprintf(stderr, "%s failed: %d %s\n", e->operation.c_str(), e->code, e->message.c_str());
      ++failures;
      return nullptr;
   }
   return &std::get<T>(r);
}

static double lowest_mhz(const std::vector<uint32_t>& table)
{
   constexpr double hz_per_mhz = 1e6;
   double lowest = 0;
   for (uint32_t hz : table)
      if (hz != 0 && (lowest == 0 || hz / hz_per_mhz < lowest))
         lowest = hz / hz_per_mhz;
   return lowest;
}

static double highest_mhz(const std::vector<uint32_t>& table)
{
   constexpr double hz_per_mhz = 1e6;
   return *std::max_element(table.begin(), table.end()) / hz_per_mhz;
}

static void test_ioreport()
{
   auto opened = darwin::ioreport_sampler::open();
   auto* sampler = ok(opened);
   if (!sampler)
      return;

   volatile uint64_t sink = 0;
   for (uint64_t i = 0; i < 2000000000ull; i++)
      sink += i;

   auto read = (*sampler)->read();
   const auto* reading = ok(read);
   if (!reading)
      return;
   CHECK(reading->interval_seconds > 0);
   CHECK(reading->gpu_power_watts >= 0);
   CHECK(reading->gpu_active_fraction >= 0 && reading->gpu_active_fraction <= 1);

   int cores = 0;
   size_t size = sizeof(cores);
   CHECK(sysctlbyname("hw.logicalcpu", &cores, &size, nullptr, 0) == 0);
   CHECK(reading->core_frequency_mhz.size() == static_cast<size_t>(cores));

   auto efficiency = darwin::dvfs_frequencies_hz(darwin::efficiency_cluster_states);
   auto performance = darwin::dvfs_frequencies_hz(darwin::performance_cluster_states);
   auto gpu = darwin::dvfs_frequencies_hz(darwin::gpu_states);
   const auto* efficiency_table = ok(efficiency);
   const auto* performance_table = ok(performance);
   const auto* gpu_table = ok(gpu);
   if (!efficiency_table || !performance_table || !gpu_table)
      return;

   int efficiency_cores = 0;
   size = sizeof(efficiency_cores);
   CHECK(sysctlbyname("hw.perflevel1.logicalcpu", &efficiency_cores, &size, nullptr, 0) == 0);

   double busiest = 0;
   for (size_t core = 0; core < reading->core_frequency_mhz.size(); core++) {
      const auto& table = core < static_cast<size_t>(efficiency_cores) ? *efficiency_table : *performance_table;
      const double mhz = reading->core_frequency_mhz[core];
      CHECK(mhz == 0 || (mhz >= lowest_mhz(table) && mhz <= highest_mhz(table)));
      busiest = std::max(busiest, mhz);
   }
   CHECK(busiest > 0);

   CHECK(reading->gpu_frequency_mhz == 0 ||
         (reading->gpu_frequency_mhz >= lowest_mhz(*gpu_table) && reading->gpu_frequency_mhz <= highest_mhz(*gpu_table)));
}

static void test_dvfs_tables()
{
   for (const char* property : {darwin::efficiency_cluster_states, darwin::performance_cluster_states, darwin::gpu_states}) {
      auto table = darwin::dvfs_frequencies_hz(property);
      const auto* frequencies = ok(table);
      if (!frequencies)
         continue;
      CHECK(frequencies->size() > 1);
      const auto idle_rows = std::count(frequencies->begin(), frequencies->end(), 0u);
      const bool is_gpu = std::string(property) == darwin::gpu_states;
      CHECK(is_gpu ? (idle_rows == 1 && frequencies->front() == 0) : idle_rows == 0);
   }
}

static void test_cpu_power()
{
   constexpr int samples = 6;
   constexpr double noise_multiples = 3.0;
   const char* const cpu_power_key = "PZCU";

   auto opened = darwin::smc::open();
   auto* smc = ok(opened);
   if (!smc)
      return;

   const auto sample_power = [&] {
      std::vector<double> values;
      for (int i = 0; i < samples; i++) {
         auto value = (*smc)->read_number(cpu_power_key);
         if (const auto* watts = ok(value))
            values.push_back(*watts);
         std::this_thread::sleep_for(std::chrono::seconds(1));
      }
      return values;
   };
   const auto summarize = [](const std::vector<double>& values) {
      double mean = 0, spread = 0;
      for (double value : values)
         mean += value;
      mean /= values.size();
      for (double value : values)
         spread += (value - mean) * (value - mean);
      return std::pair{mean, std::sqrt(spread / values.size() / values.size())};
   };

   const auto idle = sample_power();
   std::atomic<bool> stop{false};
   std::vector<std::thread> workers;
   for (unsigned i = 0; i < std::thread::hardware_concurrency(); i++)
      workers.emplace_back([&stop] {
         pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
         volatile uint64_t sink = 0;
         while (!stop)
            sink = sink + 1;
      });
   std::this_thread::sleep_for(std::chrono::seconds(3));
   const auto busy = sample_power();
   stop = true;
   for (auto& worker : workers)
      worker.join();

   if (idle.size() != samples || busy.size() != samples)
      return;
   const auto [idle_mean, idle_error] = summarize(idle);
   const auto [busy_mean, busy_error] = summarize(busy);
   CHECK(busy_mean - idle_mean > noise_multiples * std::hypot(idle_error, busy_error));
}

static void test_smc()
{
   auto opened = darwin::smc::open();
   auto* smc = ok(opened);
   if (!smc)
      return;

   auto count_result = (*smc)->key_count();
   const auto* count = ok(count_result);
   if (!count)
      return;
   CHECK(*count > 0);

   constexpr double plausible_max_celsius = 150;
   uint32_t temperatures = 0;
   for (uint32_t i = 0; i < *count; i++) {
      auto key = (*smc)->key_at(i);
      const auto* name = std::get_if<std::string>(&key);
      if (!name || (*name)[0] != 'T')
         continue;
      auto value = (*smc)->read_number(*name);
      const auto* celsius = std::get_if<double>(&value);
      if (celsius && *celsius > 0 && *celsius < plausible_max_celsius)
         temperatures++;
   }
   CHECK(temperatures > 0);
}

int main()
{
   test_dvfs_tables();
   test_ioreport();
   test_smc();
   test_cpu_power();
   return failures == 0 ? 0 : 1;
}
