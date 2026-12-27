#pragma once
#ifndef MANGOHUD_DARWIN_HOST_STATS_H
#define MANGOHUD_DARWIN_HOST_STATS_H

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

namespace darwin {

struct host_error {
   std::string operation;
   int code;
   std::string message;
};

template <typename T>
using host_result = std::variant<T, host_error>;

struct cpu_ticks {
   uint64_t user;
   uint64_t system;
   uint64_t idle;
   uint64_t nice;
};

struct memory_info {
   uint64_t total;
   uint64_t used;
   uint64_t swap_total;
   uint64_t swap_used;
};

struct process_memory {
   uint64_t resident;
   uint64_t virtual_size;
};

struct process_io {
   uint64_t read_bytes;
   uint64_t write_bytes;
};

struct network_interface {
   std::string name;
   uint64_t rx_bytes;
   uint64_t tx_bytes;
   bool loopback;
};

host_result<std::vector<cpu_ticks>> host_cpu_ticks();
host_result<memory_info> host_memory();
host_result<process_memory> process_memory_self();
host_result<process_io> process_io_self();
host_result<std::vector<network_interface>> host_network();

}

#endif
