#include <system_error>
#include <spdlog/spdlog.h>
#include "file_utils.h"
#include "net.h"

namespace {

constexpr const char* net_dir = "/sys/class/net/";
constexpr const char* tx_file = "/statistics/tx_bytes";
constexpr const char* rx_file = "/statistics/rx_bytes";
constexpr const char* loopback_name = "lo";

uint64_t read_counter(const std::string& path)
{
    const std::string text = read_line(path);
    if (text.empty()) {
        SPDLOG_DEBUG("{} returned an empty string", path);
        return 0;
    }

    try {
        return std::stoull(text);
    } catch (const std::exception& e) {
        SPDLOG_DEBUG("{}: {}", path, e.what());
    }
    return 0;
}

}

std::vector<net_counter> read_net_counters()
{
    std::vector<net_counter> counters;
    std::error_code ec;
    fs::path dir(net_dir);
    if (!fs::is_directory(dir, ec))
        return counters;

    std::error_code iterator_ec;
    for (fs::directory_iterator it(dir, iterator_ec), end; !iterator_ec && it != end; it.increment(iterator_ec)) {
        if (!it->is_directory(ec))
            continue;
        const std::string name = it->path().filename().string();
        counters.push_back({name, name == loopback_name,
                            read_counter(net_dir + name + rx_file), read_counter(net_dir + name + tx_file)});
    }
    if (iterator_ec)
        SPDLOG_DEBUG("Failed to iterate {}: {}", net_dir, iterator_ec.message());
    return counters;
}
