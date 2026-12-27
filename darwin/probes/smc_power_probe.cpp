#include <pthread/qos.h>
#include <sys/sysctl.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <map>
#include <optional>
#include <string>
#include <thread>
#include <vector>
#include "gpu_spin.h"
#include "ioreport.h"
#include "process_usage.h"
#include "smc.h"

namespace {

constexpr char power_prefix = 'P';
constexpr auto sample_interval = std::chrono::seconds(1);
constexpr auto warm_up = std::chrono::seconds(3);
constexpr double confidence_z = 1.96;
constexpr double hud_resolution_watts = 0.1;
constexpr double required_precision_watts = hud_resolution_watts / 2;
constexpr double significant_watts = 0.5;
constexpr auto minimum_window = std::chrono::seconds(10);
constexpr size_t minimum_samples = minimum_window / sample_interval;
constexpr const char* summed_keys[] = {"PP0b", "PP7b", "PPbb"};
constexpr const char* sum_name = "SUM";
constexpr const char* ane_command_variable = "ANE_LOAD_COMMAND";
constexpr size_t ane_phase = 5;
constexpr double loaded_fraction = 0.5;
constexpr double ns_per_second = 1e9;
constexpr size_t maximum_samples = 60;
constexpr double noise_multiples = 3.0;
constexpr double reported_watts = 0.5;

struct statistics {
   double mean = 0;
   double deviation = 0;
   size_t count = 0;

   double error() const { return count > 1 ? deviation / std::sqrt(static_cast<double>(count)) : 0; }
};

using series = std::map<std::string, std::vector<double>>;

statistics summarize(const std::vector<double>& values)
{
   statistics result;
   result.count = values.size();
   for (double value : values)
      result.mean += value;
   result.mean /= result.count;
   for (double value : values)
      result.deviation += (value - result.mean) * (value - result.mean);
   result.deviation = std::sqrt(result.deviation / result.count);
   return result;
}

template <typename T>
int sysctl_int(const char* name)
{
   T value{};
   size_t size = sizeof(value);
   if (sysctlbyname(name, &value, &size, nullptr, 0) != 0)
      std::abort();
   return value;
}

class sampler {
public:
   explicit sampler(darwin::smc& smc, uint32_t count) : m_smc(smc), m_count(count) {}

   void once(series& into)
   {
      for (uint32_t i = 0; i < m_count; i++) {
         auto key = m_smc.key_at(i);
         const auto* name = std::get_if<std::string>(&key);
         if (!name || (*name)[0] != power_prefix)
            continue;
         auto value = m_smc.read_number(*name);
         if (const auto* number = std::get_if<double>(&value))
            into[*name].push_back(*number);
      }
   }

private:
   darwin::smc& m_smc;
   uint32_t m_count;
};

bool converged(const series& samples)
{
   for (const auto& [name, values] : samples) {
      const auto stats = summarize(values);
      if (stats.mean < significant_watts)
         continue;
      if (stats.count < minimum_samples || confidence_z * stats.error() > required_precision_watts)
         return false;
   }
   return true;
}

series measure(sampler& sampler)
{
   series samples;
   std::this_thread::sleep_for(warm_up);
   while (samples.empty() || (!converged(samples) && samples.begin()->second.size() < maximum_samples)) {
      sampler.once(samples);
      std::this_thread::sleep_for(sample_interval);
   }
   return samples;
}

void spin_cpu(std::atomic<bool>& stop, qos_class_t quality)
{
   pthread_set_qos_class_self_np(quality, 0);
   volatile uint64_t sink = 0;
   while (!stop)
      sink = sink + 1;
}

using load_check = std::function<std::string(const darwin::ioreport_reading&, double seconds)>;

std::string cores_busy(const darwin::ioreport_reading& reading, size_t first, size_t last)
{
   if (reading.core_active_fraction.size() < last)
      return "IOReport reported " + std::to_string(reading.core_active_fraction.size()) + " cores";
   for (size_t core = first; core < last; core++)
      if (reading.core_active_fraction[core] <= loaded_fraction)
         return "core " + std::to_string(core) + " was only " + std::to_string(static_cast<int>(reading.core_active_fraction[core] * 100)) + "% active";
   return {};
}

series phase(const char* name, sampler& sampler, darwin::ioreport_sampler& activity, std::vector<std::string>& failures,
             const std::function<void(std::atomic<bool>&, std::vector<std::thread>&)>& start, const load_check& verify)
{
   double load[1];
   getloadavg(load, 1);
   std::printf("phase %s starts, load average %.2f\n", name, load[0]);
   std::fflush(stdout);

   std::atomic<bool> stop{false};
   std::vector<std::thread> workers;
   start(stop, workers);
   activity.read();
   const auto began = std::chrono::steady_clock::now();
   series samples = measure(sampler);
   const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
   size_t rows = SIZE_MAX;
   for (const char* key : summed_keys)
      rows = std::min(rows, samples[key].size());
   for (size_t i = 0; i < rows; i++) {
      double total = 0;
      for (const char* key : summed_keys)
         total += samples[key][i];
      samples[sum_name].push_back(total);
   }
   auto cores = activity.read();
   stop = true;
   for (auto& worker : workers)
      worker.join();

   std::string problem;
   if (const auto* reading = std::get_if<darwin::ioreport_reading>(&cores)) {
      std::printf("phase %s core activity:", name);
      for (double fraction : reading->core_active_fraction)
         std::printf(" %3.0f%%", fraction * 100);
      std::printf("\n");
      problem = verify(*reading, seconds);
   } else {
      problem = "IOReport could not report core activity";
   }
   if (!problem.empty()) {
      std::printf("phase %s FAILED its load check: %s\n", name, problem.c_str());
      failures.push_back(std::string(name) + ": " + problem);
   }
   std::printf("phase %s ended after %zu samples\n", name, samples.begin()->second.size());
   return samples;
}

}

int main()
{
   auto opened = darwin::smc::open();
   if (std::holds_alternative<darwin::host_error>(opened))
      return 1;
   auto& smc = *std::get<std::unique_ptr<darwin::smc>>(opened);
   auto count = smc.key_count();
   if (std::holds_alternative<darwin::host_error>(count))
      return 1;
   sampler sampler(smc, std::get<uint32_t>(count));
   auto activity_opened = darwin::ioreport_sampler::open();
   if (std::holds_alternative<darwin::host_error>(activity_opened))
      return 1;
   auto& activity = *std::get<std::unique_ptr<darwin::ioreport_sampler>>(activity_opened);

   const int performance_cores = sysctl_int<int>("hw.perflevel0.logicalcpu");
   const int efficiency_cores = sysctl_int<int>("hw.perflevel1.logicalcpu");

   const auto spin = [](int threads, qos_class_t quality) {
      return [=](std::atomic<bool>& stop, std::vector<std::thread>& workers) {
         for (int i = 0; i < threads; i++)
            workers.emplace_back(spin_cpu, std::ref(stop), quality);
      };
   };

   std::vector<std::string> failures;
   const auto no_check = [](const darwin::ioreport_reading&, double) { return std::string(); };
   const size_t total_cores = efficiency_cores + performance_cores;

   struct gpu_load {
      std::atomic<bool> setup_ok{true};
      std::optional<uint64_t> before;
   };
   auto gpu_state = std::make_shared<gpu_load>();
   struct ane_load {
      std::atomic<int> succeeded{0};
      std::atomic<int> failed{0};
   };
   auto ane_state = std::make_shared<ane_load>();

   std::vector<std::pair<std::string, series>> phases;
   const auto run = [&](const char* name, const std::function<void(std::atomic<bool>&, std::vector<std::thread>&)>& start, const load_check& verify) {
      phases.emplace_back(name, phase(name, sampler, activity, failures, start, verify));
   };

   run("idle", [](std::atomic<bool>&, std::vector<std::thread>&) {}, no_check);
   run("cpu_all", spin(total_cores, QOS_CLASS_USER_INTERACTIVE),
       [=](const darwin::ioreport_reading& reading, double) { return cores_busy(reading, 0, total_cores); });
   run("gpu", [gpu_state](std::atomic<bool>& stop, std::vector<std::thread>& workers) {
          gpu_state->before = read_process_gpu_time_ns();
          workers.emplace_back([&stop, gpu_state] { gpu_state->setup_ok = gpu_spin_until(stop); });
       },
       [gpu_state](const darwin::ioreport_reading&, double seconds) -> std::string {
          if (!gpu_state->setup_ok)
             return "the Metal spin could not start";
          const auto after = read_process_gpu_time_ns();
          if (!gpu_state->before || !after)
             return "the process GPU time could not be read";
          const double busy = static_cast<double>(*after - *gpu_state->before) / (seconds * ns_per_second);
          if (busy <= loaded_fraction)
             return "the process GPU was only " + std::to_string(static_cast<int>(busy * 100)) + "% busy";
          return {};
       });
   run("cpu_e_background", spin(efficiency_cores, QOS_CLASS_BACKGROUND),
       [=](const darwin::ioreport_reading& reading, double) { return cores_busy(reading, 0, efficiency_cores); });
   run("cpu_p", spin(performance_cores, QOS_CLASS_USER_INTERACTIVE),
       [=](const darwin::ioreport_reading& reading, double) { return cores_busy(reading, efficiency_cores, total_cores); });

   if (const char* command = std::getenv(ane_command_variable)) {
      run("ane", [command, ane_state](std::atomic<bool>& stop, std::vector<std::thread>& workers) {
             workers.emplace_back([&stop, command, ane_state] {
                while (!stop)
                   (std::system(command) == 0 ? ane_state->succeeded : ane_state->failed)++;
             });
          },
          [ane_state](const darwin::ioreport_reading&, double) -> std::string {
             if (ane_state->failed > 0 || ane_state->succeeded == 0)
                return "the ANE program ran " + std::to_string(ane_state->succeeded.load()) + " times and failed " + std::to_string(ane_state->failed.load());
             return {};
          });
   }

   if (!failures.empty()) {
      std::fprintf(stderr, "load checks failed:\n");
      for (const auto& failure : failures)
         std::fprintf(stderr, "  %s\n", failure.c_str());
      return 1;
   }

   std::printf("%-6s", "key");
   for (const auto& [name, samples] : phases)
      std::printf(" %18s", name.c_str());
   std::printf("  verdict\n");

   for (const auto& [key, idle_values] : phases.front().second) {
      std::vector<statistics> stats;
      for (const auto& [name, samples] : phases)
         stats.push_back(summarize(samples.at(key)));

      const auto moved = [&](size_t index) {
         const double noise = std::hypot(stats[0].error(), stats[index].error());
         return std::fabs(stats[index].mean - stats[0].mean) > std::max(noise_multiples * noise, reported_watts);
      };
      const bool follows_cpu = moved(1) && moved(4);
      const bool ignores_gpu = !moved(2);
      const bool moves_with_e_cores = moved(3);
      const bool moves_with_ane = phases.size() > ane_phase && moved(ane_phase);

      std::printf("%-6s", key.c_str());
      for (const auto& value : stats)
         std::printf(" %9.3f+-%-7.3f", value.mean, value.error());
      std::printf("  %s%s%s%s\n", follows_cpu ? "follows-CPU " : "", ignores_gpu ? "" : "moves-with-GPU ", moves_with_e_cores ? "moves-with-E-cores " : "", moves_with_ane ? "moves-with-ANE" : "");
   }
   return 0;
}
