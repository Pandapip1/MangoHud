#include <sys/sysctl.h>
#include "diagnostics.h"
#include <string>
#include "hud_elements.h"
#include "logging.h"
#include "overlay.h"
#include "string_utils.h"

namespace {

constexpr const char* os_name = "macOS ";
constexpr size_t bytes_per_kib = 1024;

std::string sysctl_string(const char* name)
{
   size_t size = 0;
   if (sysctlbyname(name, nullptr, &size, nullptr, 0) != 0) {
      report_failure("System info", "sysctl {} failed: {}", name, strerror(errno));
      return {};
   }
   std::string value(size, '\0');
   if (sysctlbyname(name, value.data(), &size, nullptr, 0) != 0) {
      report_failure("System info", "sysctl {} failed: {}", name, strerror(errno));
      return {};
   }
   value.resize(size ? size - 1 : 0);
   return value;
}

}

void init_system_info()
{
   uint64_t memory = 0;
   size_t size = sizeof(memory);
   if (sysctlbyname("hw.memsize", &memory, &size, nullptr, 0) != 0)
      report_failure("System info", "sysctl hw.memsize failed: {}", strerror(errno));
   ram = std::to_string(memory / bytes_per_kib);
   cpu = sysctl_string("machdep.cpu.brand_string");
   kernel = sysctl_string("kern.osrelease");
   os = os_name + sysctl_string("kern.osproductversion");
   wineVersion = "";

   SPDLOG_DEBUG("Ram:{}", ram);
   SPDLOG_DEBUG("Cpu:{}", cpu);
   SPDLOG_DEBUG("Kernel:{}", kernel);
   SPDLOG_DEBUG("Os:{}", os);
}

void check_for_vkbasalt_and_gamemode()
{
}
