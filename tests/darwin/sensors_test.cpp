#include <cstdint>
#include <cstdio>
#include <string>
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
   CHECK(reading->cpu_power_watts > 0);
   CHECK(reading->gpu_power_watts >= 0);
   CHECK(reading->ane_power_watts >= 0);
   CHECK(reading->gpu_active_fraction >= 0 && reading->gpu_active_fraction <= 1);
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
   test_ioreport();
   test_smc();
   return failures == 0 ? 0 : 1;
}
