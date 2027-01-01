#ifndef LINGOHIMAL_AUDIO_DEVICES_HPP
#define LINGOHIMAL_AUDIO_DEVICES_HPP

#include "lingohimal/speech/speech_interfaces.hpp"

#include <vector>

namespace lingohimal::audio {

/* Lists available audio capture (microphone) devices on the current system. */
std::vector<speech::AudioDeviceInfo> ListInputDevices();

/* Lists available audio playback (speakers or virtual mic) devices on the current system. */
std::vector<speech::AudioDeviceInfo> ListOutputDevices();

} /* namespace lingohimal::audio */

#endif /* LINGOHIMAL_AUDIO_DEVICES_HPP */
