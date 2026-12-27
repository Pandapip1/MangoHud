#include <dirent.h>
#include <fstream>
#include <sstream>
#include "process_usage.h"

namespace {

constexpr const char* fdinfo_directory = "/proc/self/fdinfo/";

}

std::optional<uint64_t> read_process_gpu_time_ns()
{
    DIR* directory = opendir(fdinfo_directory);
    if (!directory)
        return std::nullopt;

    std::vector<std::string> texts;
    for (dirent* entry; (entry = readdir(directory));) {
        if (entry->d_name[0] == '.')
            continue;
        std::ifstream file(std::string(fdinfo_directory) + entry->d_name);
        std::ostringstream content;
        content << file.rdbuf();
        if (content.str().find("drm-driver:") != std::string::npos)
            texts.push_back(content.str());
    }
    closedir(directory);
    return gpu_time_from_fdinfo(texts);
}
