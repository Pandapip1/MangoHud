#include "net.h"
#include "hud_elements.h"

Net::Net() {
    auto params = get_params();
    should_reset = false;
    for (const auto& counter : read_net_counters()) {
        if (counter.loopback)
            continue;

        if (!params->network.empty() && params->network.front() == "1") {
            interfaces.push_back({counter.name, 0, 0});
        } else if (!params->network.empty()){
            auto it = std::find(params->network.begin(), params->network.end(), counter.name);
            if (it != params->network.end())
                interfaces.push_back({counter.name, 0, 0});
        }
    }

    if (interfaces.empty())
        SPDLOG_ERROR("Network: couldn't find any interfaces");
}

void Net::update() {
    if (interfaces.empty())
        return;

    const auto counters = read_net_counters();
    for (auto& iface : interfaces) {
        auto it = std::find_if(counters.begin(), counters.end(),
                               [&](const net_counter& c) { return c.name == iface.name; });
        if (it == counters.end()) {
            SPDLOG_DEBUG("Network: {} disappeared", iface.name);
            continue;
        }

        // amount of bytes at previous update
        uint64_t prevTx = iface.txBytes;
        uint64_t prevRx = iface.rxBytes;

        // current amount of bytes
        iface.txBytes = it->txBytes;
        iface.rxBytes = it->rxBytes;

        auto now = std::chrono::steady_clock::now();
        // calculate the bytes per second since last update
        iface.txBps = calculateThroughput(iface.txBytes, prevTx, iface.previousTime, now);
        iface.rxBps = calculateThroughput(iface.rxBytes, prevRx, iface.previousTime, now);
        iface.previousTime = now;
    }
}

uint64_t Net::calculateThroughput(long long currentBytes, long long previousBytes,
                                std::chrono::steady_clock::time_point previousTime,
                                std::chrono::steady_clock::time_point currentTime) {
    std::chrono::duration<double> elapsed = (currentTime - previousTime);
    return static_cast<long long>((currentBytes - previousBytes) / elapsed.count());
}
