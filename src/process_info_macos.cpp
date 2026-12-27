#include <libproc.h>
#include <mach-o/dyld.h>
#include <sys/sysctl.h>
#include <unistd.h>
#include <cstring>
#include <iterator>
#include <vector>
#include "diagnostics.h"
#include "file_utils.h"
#include "string_utils.h"

std::string get_exe_path()
{
    char path[PROC_PIDPATHINFO_MAXSIZE];
    if (proc_pidpath(getpid(), path, sizeof(path)) <= 0) {
        report_failure("Process", "proc_pidpath failed: {}", strerror(errno));
        return {};
    }
    return path;
}

std::string get_process_comm()
{
    char name[2 * MAXCOMLEN];
    if (proc_name(getpid(), name, sizeof(name)) <= 0) {
        report_failure("Process", "proc_name failed: {}", strerror(errno));
        return {};
    }
    return name;
}

std::vector<std::string> get_process_arguments()
{
    std::vector<std::string> arguments;
    int mib[] = {CTL_KERN, KERN_PROCARGS2, getpid()};
    size_t size = 0;
    if (sysctl(mib, std::size(mib), nullptr, &size, nullptr, 0) != 0) {
        report_failure("Process", "sysctl KERN_PROCARGS2 failed: {}", strerror(errno));
        return arguments;
    }
    std::vector<char> buffer(size);
    if (sysctl(mib, std::size(mib), buffer.data(), &size, nullptr, 0) != 0) {
        report_failure("Process", "sysctl KERN_PROCARGS2 failed: {}", strerror(errno));
        return arguments;
    }

    // argc, the executable path, NUL padding, then argc NUL-terminated arguments
    int count = 0;
    std::memcpy(&count, buffer.data(), sizeof(count));
    size_t offset = sizeof(count);
    offset += std::strlen(&buffer[offset]);
    while (offset < size && buffer[offset] == '\0')
        offset++;
    for (int i = 0; i < count && offset < size; i++) {
        arguments.emplace_back(&buffer[offset]);
        offset += arguments.back().size() + 1;
    }
    return arguments;
}

bool lib_loaded(const std::string& lib, pid_t pid)
{
    if (pid != -1 && pid != getpid()) {
        SPDLOG_DEBUG("lib_loaded for another process ({}) is not supported", pid);
        return false;
    }

    for (uint32_t i = 0; i < _dyld_image_count(); i++) {
        const char* name = _dyld_get_image_name(i);
        if (name && to_lower(name).find(lib) != std::string::npos)
            return true;
    }
    return false;
}
