#ifndef LINGOHIMAL_COMMON_HARDWARE_HPP
#define LINGOHIMAL_COMMON_HARDWARE_HPP

#include <cstdint>
#include <string>
#include <vector>

namespace lingohimal::hardware {

struct GpuInfo {
    std::string name;
    std::string vendor;
    std::uint64_t dedicated_vram_mb = 0;
    std::string recommended_provider;
    bool is_hardware = true;
};

/* Enumerates installed GPUs using DXGI on Windows. */
std::vector<GpuInfo> DetectGpus();

/* Returns the preferred compute provider name based on detected GPUs. */
std::string SelectPreferredProvider(bool prefer_gpu = true);

} /* namespace lingohimal::hardware */

#endif /* LINGOHIMAL_COMMON_HARDWARE_HPP */
