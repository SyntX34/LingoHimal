#ifndef LINGOHIMAL_SPEECH_INTERFACES_HPP
#define LINGOHIMAL_SPEECH_INTERFACES_HPP

#include "lingohimal/common/cancellation.hpp"
#include "lingohimal/common/types.hpp"
#include "lingohimal/core/translation_engine.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace lingohimal::speech {

struct AudioDeviceInfo {
    std::string id;
    std::string name;
    bool is_input = true;
    bool is_default = false;
};

struct SpeechSegment {
    std::string text;
    std::string language_code;
    double confidence = 0.0;
    bool is_final = false;
};

struct VoiceProfile {
    std::string id;
    std::string name;
    std::string reference_wav_path;
    bool use_cloned_voice = false;
};

struct SpeechTranslationResult {
    SpeechSegment transcript;
    translation::TranslationResponse translation;
    bool synthesized = false;
};

/* Interface for offline speech-to-text backends (for example whisper.cpp). */
class ISpeechRecognizer {
public:
    virtual ~ISpeechRecognizer() = default;

    virtual std::string BackendId() const = 0;
    virtual bool IsLoaded() const noexcept = 0;
    virtual Result<std::vector<AudioDeviceInfo>> ListInputDevices() const = 0;
    virtual Result<SpeechSegment> TranscribePcm16(const std::vector<std::int16_t>& samples,
                                                  std::uint32_t sample_rate_hz,
                                                  const std::string& language_hint,
                                                  const CancellationToken& cancellation) = 0;
};

/* Interface for offline text-to-speech backends (for example eSpeak NG or Piper). */
class ISpeechSynthesizer {
public:
    virtual ~ISpeechSynthesizer() = default;

    virtual std::string BackendId() const = 0;
    virtual bool IsAvailableForLanguage(const std::string& language_code) const = 0;
    virtual Result<std::vector<AudioDeviceInfo>> ListOutputDevices() const = 0;
    virtual Error Speak(const std::string& text,
                        const std::string& language_code,
                        double rate,
                        double volume,
                        const VoiceProfile& voice,
                        const CancellationToken& cancellation) = 0;
};

/* Coordinates audio transcription, translation, and optional speech synthesis. */
class SpeechPipeline {
public:
    explicit SpeechPipeline(core::TranslationEngine& engine);

    void SetRecognizer(std::shared_ptr<ISpeechRecognizer> recognizer);
    void SetSynthesizer(std::shared_ptr<ISpeechSynthesizer> synthesizer);

    bool HasRecognizer() const noexcept {
        return recognizer_ != nullptr && recognizer_->IsLoaded();
    }

    bool HasSynthesizer() const noexcept {
        return synthesizer_ != nullptr;
    }

    /* Transcribes PCM16 audio, translates to target_lang, and optionally speaks it. */
    Result<SpeechTranslationResult> ProcessAudio(const std::vector<std::int16_t>& samples,
                                                 std::uint32_t sample_rate_hz,
                                                 const std::string& source_lang,
                                                 const std::string& target_lang,
                                                 bool speak_output,
                                                 const VoiceProfile& voice,
                                                 const CancellationToken& cancellation);

private:
    core::TranslationEngine& engine_;
    std::shared_ptr<ISpeechRecognizer> recognizer_;
    std::shared_ptr<ISpeechSynthesizer> synthesizer_;
};

} /* namespace lingohimal::speech */

#endif /* LINGOHIMAL_SPEECH_INTERFACES_HPP */
