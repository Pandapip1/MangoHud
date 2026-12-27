#pragma once

#include <atomic>

bool gpu_spin_until(const std::atomic<bool>& stop);
