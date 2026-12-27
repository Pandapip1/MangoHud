#include "diagnostics.h"
#include "host_stats.h"
#include "memory.h"

namespace {

constexpr float bytes_per_gib = 1024.f * 1024.f * 1024.f;

}

float memused, memmax, swapused;
int mem_temp = -1;
uint64_t proc_mem_resident, proc_mem_shared, proc_mem_virt;
uint64_t cgroup_mem_used;

void update_meminfo()
{
    auto result = darwin::host_memory();
    if (const auto* e = std::get_if<darwin::host_error>(&result)) {
        report_failure("Memory", "Memory read failed: {} ({}, {})", e->operation, e->code, e->message);
        return;
    }
    const auto& info = std::get<darwin::memory_info>(result);
    clear_diagnostic("Memory");
    memmax = info.total / bytes_per_gib;
    memused = info.used / bytes_per_gib;
    swapused = info.swap_used / bytes_per_gib;
}

void update_mem_temp()
{
}

void update_procmem()
{
    auto result = darwin::process_memory_self();
    if (const auto* e = std::get_if<darwin::host_error>(&result)) {
        report_failure("Process memory", "Process memory read failed: {} ({}, {})", e->operation, e->code, e->message);
        return;
    }
    const auto& info = std::get<darwin::process_memory>(result);
    clear_diagnostic("Process memory");
    proc_mem_resident = info.resident;
    proc_mem_virt = info.virtual_size;
}

void update_cgroup_mem()
{
}
