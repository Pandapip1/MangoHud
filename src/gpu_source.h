#pragma once
#ifndef MANGOHUD_GPU_SOURCE_H
#define MANGOHUD_GPU_SOURCE_H

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "gpu_metrics_util.h"

class GPUMetricsSource {
public:
    virtual ~GPUMetricsSource() = default;

    virtual gpu_metrics copy_metrics() = 0;
    virtual void pause() = 0;
    virtual void resume() = 0;
    virtual std::shared_ptr<Throttling> throttling_state() const { return nullptr; }
    virtual bool apu() const { return false; }
    virtual std::vector<int> pids() { return {}; }
    virtual std::optional<uint64_t> process_gpu_time_ns() { return std::nullopt; }
};

std::unique_ptr<GPUMetricsSource> make_gpu_metrics_source(
    const std::string& drm_node, uint32_t vendor_id, uint32_t device_id,
    const char* pci_dev, const std::string& driver
);

#endif
