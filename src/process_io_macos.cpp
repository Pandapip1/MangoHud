#include "diagnostics.h"
#include "host_stats.h"
#include "iostats.h"

bool read_process_io(process_io_bytes& out)
{
    auto result = darwin::process_io_self();
    if (const auto* e = std::get_if<darwin::host_error>(&result)) {
        report_failure("Process I/O", "Process I/O read failed: {} ({}, {})", e->operation, e->code, e->message);
        return false;
    }
    clear_diagnostic("Process I/O");
    const auto& io = std::get<darwin::process_io>(result);
    out.read_bytes = io.read_bytes;
    out.write_bytes = io.write_bytes;
    return true;
}
