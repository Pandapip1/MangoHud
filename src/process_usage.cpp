#include <algorithm>
#include <ctime>
#include <thread>
#include "process_usage.h"

process_usage g_process_usage;

namespace {

constexpr uint64_t ns_per_second = 1000000000ull;
constexpr float full_percent = 100.f;

uint64_t now_ns(clockid_t clock)
{
    timespec ts{};
    clock_gettime(clock, &ts);
    return static_cast<uint64_t>(ts.tv_sec) * ns_per_second + static_cast<uint64_t>(ts.tv_nsec);
}

}

float busy_percent(uint64_t previous_ns, uint64_t current_ns, uint64_t wall_ns, unsigned divisor)
{
    if (wall_ns == 0 || divisor == 0 || current_ns < previous_ns)
        return 0.f;

    const double busy = static_cast<double>(current_ns - previous_ns);
    return std::min(full_percent, static_cast<float>(busy * full_percent / (static_cast<double>(wall_ns) * divisor)));
}

process_usage next_usage(const process_clock& previous, const process_clock& current, unsigned cores)
{
    process_usage usage;
    const uint64_t elapsed = current.wall_ns - previous.wall_ns;
    usage.cpu_percent = busy_percent(previous.cpu_ns, current.cpu_ns, elapsed, cores);
    usage.gpu_available = previous.gpu_ns.has_value() && current.gpu_ns.has_value();
    usage.gpu_percent = usage.gpu_available ? busy_percent(*previous.gpu_ns, *current.gpu_ns, elapsed, 1) : 0.f;
    return usage;
}

void update_process_usage(process_usage& usage, std::optional<uint64_t> gpu_ns)
{
    static std::optional<process_clock> previous;

    const process_clock current{now_ns(CLOCK_MONOTONIC), now_ns(CLOCK_PROCESS_CPUTIME_ID), gpu_ns};
    if (previous)
        usage = next_usage(*previous, current, std::max(1u, std::thread::hardware_concurrency()));
    previous = current;
}
