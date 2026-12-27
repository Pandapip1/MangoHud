#include "gpu_source.h"
#include "amdgpu.h"
#include "gpu_fdinfo.h"
#include "nvidia.h"

std::unique_ptr<GPUMetricsSource> make_gpu_metrics_source(
    const std::string& drm_node, uint32_t vendor_id, uint32_t device_id,
    const char* pci_dev, const std::string& driver
) {
    if (vendor_id == 0x10de)
        return std::make_unique<NVIDIA>(pci_dev);

    if (vendor_id == 0x1002)
        return std::make_unique<AMDGPU>(pci_dev, device_id, vendor_id, drm_node);

    if (
        driver == "i915" || driver == "xe" ||
        driver == "panfrost" || driver == "panthor" ||
        driver == "msm_dpu" || driver == "msm_drm"
    )
        return std::make_unique<GPU_fdinfo>(driver, pci_dev, drm_node, device_id, vendor_id);

    return nullptr;
}
