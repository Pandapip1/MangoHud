#include <libgen.h>
#include <algorithm>
#include <sstream>
#include <spdlog/spdlog.h>
#include "file_utils.h"
#include "hud_elements.h"
#include "logging.h"
#include "overlay.h"
#include "shell.h"
#include "string_utils.h"

using namespace std;

static void parse_proton_version(std::string wineProcess, std::string postfix)
{
   stringstream ss;
   ss << dirname((char*)wineProcess.c_str()) << postfix;
   string protonVersion = ss.str();
   ss.str(""); ss.clear();
   ss << read_line(protonVersion);
   std::getline(ss, wineVersion, ' '); // skip first number string
   std::getline(ss, wineVersion, ' ');
   trim(wineVersion);
   string toReplace = "proton-";
   size_t pos = wineVersion.find(toReplace);
   if (pos != std::string::npos) {
      // If found replace
      wineVersion.replace(pos, toReplace.length(), "Proton ");
   }
   else {
      // If not found insert for non official proton builds
      wineVersion.insert(0, "Proton ");
   }
}

void init_system_info(){
      const char* ld_preload = getenv("LD_PRELOAD");
      if (ld_preload)
         unsetenv("LD_PRELOAD");

      ram =  exec("sed -n 's/^MemTotal: *\\([0-9]*\\).*/\\1/p' /proc/meminfo");
      trim(ram);
      cpu =  exec("sed -n 's/^model name.*: \\(.*\\)/\\1/p' /proc/cpuinfo | sed 's/([^)]*)//g' | tail -n1");
      trim(cpu);
      kernel = exec("uname -r");
      trim(kernel);
      os = exec("sed -n 's/PRETTY_NAME=\\(.*\\)/\\1/p' /etc/os-release");
      os.erase(remove(os.begin(), os.end(), '\"' ), os.end());
      trim(os);
      cpusched = read_line("/sys/devices/system/cpu/cpu0/cpufreq/scaling_governor");

      const char* mangohud_recursion = getenv("MANGOHUD_RECURSION");
      if (!mangohud_recursion) {
         setenv("MANGOHUD_RECURSION", "1", 1);
         // driver = exec("glxinfo -B | sed -n 's/^OpenGL version.*: \\(.*\\)/\\1/p' | sed 's/([^)]*)//g;s/  / /g'");
         // trim(driver);
         unsetenv("MANGOHUD_RECURSION");
      } else {
         driver = "MangoHud glxinfo recursion detected";
      }

// Get WINE version

      string wineProcess = get_exe_path();
      auto n = wineProcess.find_last_of('/');
      string preloader = wineProcess.substr(n + 1);
      if (preloader == "wine-preloader" || preloader == "wine64-preloader") {
         // Check if using Proton
         if (wineProcess.find("/dist/bin/wine") != std::string::npos
            || wineProcess.find("/files/bin/wine") != std::string::npos
            || wineProcess.find("/dist/bin-wow64/wine") != std::string::npos
            || wineProcess.find("/files/bin-wow64/wine") != std::string::npos)
         {
            parse_proton_version(wineProcess, "/../../version");
         }
         else if (wineProcess.find("/files/lib/wine") != std::string::npos)
         {
            parse_proton_version(wineProcess, "/../../../../version");
         }
         else {
            char *dir = dirname((char*)wineProcess.c_str());
            stringstream findVersion;
            if (preloader == "wine-preloader")
               findVersion << "\"" << dir << "/wine\" --version";
            else
               findVersion << "\"" << dir << "/wine64\" --version";
            const char *wine_env = getenv("WINELOADERNOEXEC");
            if (wine_env)
               unsetenv("WINELOADERNOEXEC");
            wineVersion = exec(findVersion.str());
            trim(wineVersion);
            SPDLOG_DEBUG("WINE version: {}", wineVersion);
            if (wine_env)
               setenv("WINELOADERNOEXEC", wine_env, 1);
         }
      }
      else {
           wineVersion = "";
      }

      check_for_vkbasalt_and_gamemode();

      if (ld_preload)
         setenv("LD_PRELOAD", ld_preload, 1);

      SPDLOG_DEBUG("Ram:{}", ram);
      SPDLOG_DEBUG("Cpu:{}", cpu);
      SPDLOG_DEBUG("Kernel:{}", kernel);
      SPDLOG_DEBUG("Os:{}", os);
      SPDLOG_DEBUG("Driver:{}", driver);
      SPDLOG_DEBUG("CPU Scheduler:{}", cpusched);
}

void check_for_vkbasalt_and_gamemode() {
   static bool checked = false;
   if (checked)
      return;

   if (lib_loaded("gamemode", HUDElements.g_gamescopePid))
      HUDElements.gamemode_bol = true;

   if (lib_loaded("vkbasalt", HUDElements.g_gamescopePid))
      HUDElements.vkbasalt_bol = true;

   checked = true;
}

