#include <cstdio>
#include "smc.h"

int main()
{
   auto opened = darwin::smc::open();
   if (const auto* e = std::get_if<darwin::host_error>(&opened)) {
      std::fprintf(stderr, "%s: %d %s\n", e->operation.c_str(), e->code, e->message.c_str());
      return 1;
   }
   auto& smc = std::get<std::unique_ptr<darwin::smc>>(opened);
   auto count = smc->key_count();
   if (const auto* e = std::get_if<darwin::host_error>(&count)) {
      std::fprintf(stderr, "%s: %d %s\n", e->operation.c_str(), e->code, e->message.c_str());
      return 1;
   }
   for (uint32_t i = 0; i < std::get<uint32_t>(count); i++) {
      auto key = smc->key_at(i);
      const auto* name = std::get_if<std::string>(&key);
      if (!name)
         continue;
      auto value = smc->read_number(*name);
      if (const auto* number = std::get_if<double>(&value))
         std::printf("smc %s = %g\n", name->c_str(), *number);
   }
   return 0;
}
