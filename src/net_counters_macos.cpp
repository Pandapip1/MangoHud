#include <net/if.h>
#include "diagnostics.h"
#include "host_stats.h"
#include "net.h"

std::vector<net_counter> read_net_counters()
{
    std::vector<net_counter> counters;
    auto result = darwin::host_network();
    if (const auto* e = std::get_if<darwin::host_error>(&result)) {
        report_failure("Network", "Network read failed: {} ({}, {})", e->operation, e->code, e->message);
        return counters;
    }

    clear_diagnostic("Network");
    for (const auto& iface : std::get<std::vector<darwin::network_interface>>(result))
        counters.push_back({iface.name, iface.loopback, iface.rx_bytes, iface.tx_bytes});
    return counters;
}
