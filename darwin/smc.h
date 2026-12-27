#pragma once
#ifndef MANGOHUD_DARWIN_SMC_H
#define MANGOHUD_DARWIN_SMC_H

#include <cstdint>
#include <memory>
#include <string>
#include "host_stats.h"

namespace darwin {

class smc {
public:
   static host_result<std::unique_ptr<smc>> open();
   ~smc();

   host_result<uint32_t> key_count();
   host_result<std::string> key_at(uint32_t index);
   host_result<double> read_number(const std::string& key);

private:
   explicit smc(uint32_t connection);
   uint32_t m_connection;
};

}

#endif
