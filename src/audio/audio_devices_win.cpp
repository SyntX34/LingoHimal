#include "lingohimal/audio/audio_devices.hpp"

#ifdef _WIN32
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <mmsystem.h>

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

} /* namespace */

namespace lingohimal::audio {

std::vector<speech::AudioDeviceInfo> ListInputDevices() {
    std::vector<speech::AudioDeviceInfo> devices;
    const UINT count = waveInGetNumDevs();
    for (UINT i = 0; i < count; ++i) {
        WAVEINCAPSW caps{};
        if (waveInGetDevCapsW(i, &caps, sizeof(caps)) == MMSYSERR_NOERROR) {
            speech::AudioDeviceInfo info;
            info.id = "in:" + std::to_string(i);
            info.name = WideToUtf8(caps.szPname);
            info.is_input = true;
            info.is_default = (i == 0);
            devices.push_back(std::move(info));
        }
    }
    return devices;
}

std::vector<speech::AudioDeviceInfo> ListOutputDevices() {
    std::vector<speech::AudioDeviceInfo> devices;
    const UINT count = waveOutGetNumDevs();
    for (UINT i = 0; i < count; ++i) {
        WAVEOUTCAPSW caps{};
        if (waveOutGetDevCapsW(i, &caps, sizeof(caps)) == MMSYSERR_NOERROR) {
            speech::AudioDeviceInfo info;
            info.id = "out:" + std::to_string(i);
            info.name = WideToUtf8(caps.szPname);
            info.is_input = false;
            info.is_default = (i == 0);
            devices.push_back(std::move(info));
        }
    }
    return devices;
}

} /* namespace lingohimal::audio */

#else

namespace lingohimal::audio {

std::vector<speech::AudioDeviceInfo> ListInputDevices() {
    return {};
}

std::vector<speech::AudioDeviceInfo> ListOutputDevices() {
    return {};
}

} /* namespace lingohimal::audio */

#endif
