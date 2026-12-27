#pragma once
#ifndef MANGOHUD_DARWIN_IOREPORT_H
#define MANGOHUD_DARWIN_IOREPORT_H

#include <cstdint>
#include <memory>
#include "host_stats.h"

namespace darwin {

struct ioreport_reading {
   double interval_seconds;
   double cpu_power_watts;
   double gpu_power_watts;
   double ane_power_watts;
   double gpu_active_fraction;
};

class ioreport_sampler {
public:
   static host_result<std::unique_ptr<ioreport_sampler>> open();
   ~ioreport_sampler();

   host_result<ioreport_reading> read();

   struct impl;

private:
   explicit ioreport_sampler(std::unique_ptr<impl> state);
   std::unique_ptr<impl> m_state;
};

}

#endif
