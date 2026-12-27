#include <fstream>
#include <spdlog/spdlog.h>
#include "hud_elements.h"
#include "iostats.h"
#include "string_utils.h"

bool read_process_io(process_io_bytes& out)
{
    std::string f = "/proc/";
    auto gs_pid = HUDElements.g_gamescopePid;
    f += gs_pid < 1 ? "self" : std::to_string(gs_pid);
    f += "/io";

    std::ifstream file(f);
    if (!file.is_open()) {
        SPDLOG_ERROR("can't open {}", f);
        return false;
    }

    for (std::string line; std::getline(file, line);) {
        if (starts_with(line, "read_bytes:")) {
            try_stoull(out.read_bytes, line.substr(12));
        }
        else if (starts_with(line, "write_bytes:")) {
            try_stoull(out.write_bytes, line.substr(13));
        }
    }
    return true;
}
