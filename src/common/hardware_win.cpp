#include "lingohimal/common/hardware.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <dxgi.h>

#include <string>

namespace {

std::string WideToUtf8(const wchar_t* wide) {
    if (!wide || *wide == L'\0') {
        return {};
    }
    const int size = WideCharToMultiByte(CP_UTF8, 0, wide, -1, nullptr, 0, nullptr, nullptr);
    if (size <= 1) {
        return {};
    }
    std::string out(static_cast<std::size_t>(size - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide, -1, out.data(), size, nullptr, nullptr);
    return out;
}

std::string VendorNameFromId(UINT vendor_id) {
    if (vendor_id == 0x10DE) {
        return "NVIDIA";
    }
    if (vendor_id == 0x1002) {
        return "AMD";
    }
    if (vendor_id == 0x8086) {
        return "Intel";
    }
    return "Other";
}

std::string ProviderForVendor(UINT vendor_id) {
    if (vendor_id == 0x10DE) {
        return "cuda";
    }
    if (vendor_id == 0x1002 || vendor_id == 0x8086) {
        return "directml";
    }
    return "cpu";
}

} /* namespace */

namespace lingohimal::hardware {

std::vector<GpuInfo> DetectGpus() {
    std::vector<GpuInfo> gpus;
    IDXGIFactory1* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory))) ||
        !factory) {
        return gpus;
    }

    IDXGIAdapter1* adapter = nullptr;
    for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 desc{};
        if (SUCCEEDED(adapter->GetDesc1(&desc))) {
            const bool is_software = (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0;
            if (!is_software) {
                GpuInfo info;
                info.name = WideToUtf8(desc.Description);
                info.vendor = VendorNameFromId(desc.VendorId);
                info.dedicated_vram_mb =
                    static_cast<std::uint64_t>(desc.DedicatedVideoMemory) / (1024ULL * 1024ULL);
                info.recommended_provider = ProviderForVendor(desc.VendorId);
                info.is_hardware = true;
                gpus.push_back(std::move(info));
            }
        }
        adapter->Release();
    }

    factory->Release();
    return gpus;
}

std::string SelectPreferredProvider(bool prefer_gpu) {
    if (!prefer_gpu) {
        return "cpu";
    }
    const auto gpus = DetectGpus();
    for (const auto& gpu : gpus) {
        if (gpu.recommended_provider == "cuda") {
            return "cuda";
        }
    }
    for (const auto& gpu : gpus) {
        if (gpu.recommended_provider == "directml") {
            return "directml";
        }
    }
    return "cpu";
}

} /* namespace lingohimal::hardware */

#else

namespace lingohimal::hardware {

std::vector<GpuInfo> DetectGpus() {
    return {};
}

std::string SelectPreferredProvider(bool) {
    return "cpu";
}

} /* namespace lingohimal::hardware */

#endif
