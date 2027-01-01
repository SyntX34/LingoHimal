#include "lingohimal/speech/speech_interfaces.hpp"

namespace lingohimal::speech {

SpeechPipeline::SpeechPipeline(core::TranslationEngine& engine)
    : engine_(engine) {}

void SpeechPipeline::SetRecognizer(std::shared_ptr<ISpeechRecognizer> recognizer) {
    recognizer_ = std::move(recognizer);
}

void SpeechPipeline::SetSynthesizer(std::shared_ptr<ISpeechSynthesizer> synthesizer) {
    synthesizer_ = std::move(synthesizer);
}

Result<SpeechTranslationResult>
SpeechPipeline::ProcessAudio(const std::vector<std::int16_t>& samples,
                             std::uint32_t sample_rate_hz,
                             const std::string& source_lang,
                             const std::string& target_lang,
                             bool speak_output,
                             const VoiceProfile& voice,
                             const CancellationToken& cancellation) {
    if (cancellation.IsCancelled()) {
        return Result<SpeechTranslationResult>::Failure(ErrorCode::Cancelled,
                                                          "Speech translation cancelled.");
    }
    if (samples.empty() || sample_rate_hz == 0) {
        return Result<SpeechTranslationResult>::Failure(ErrorCode::InvalidInput,
                                                          "Audio buffer is empty or sample rate is zero.");
    }
    if (!recognizer_ || !recognizer_->IsLoaded()) {
        return Result<SpeechTranslationResult>::Failure(
            ErrorCode::BackendError,
            "No offline speech recognition backend is loaded.");
    }

    auto stt = recognizer_->TranscribePcm16(samples, sample_rate_hz, source_lang, cancellation);
    if (!stt.Ok()) {
        return Result<SpeechTranslationResult>::Failure(stt.error.code, stt.error.message);
    }

    translation::TranslationRequest req;
    req.text = stt.value.text;
    req.source_lang = source_lang.empty() ? stt.value.language_code : source_lang;
    req.target_lang = target_lang;
    req.auto_detect = (req.source_lang.empty() || req.source_lang == "auto");
    req.cancellation = cancellation;

    auto translated = engine_.Translate(req);
    if (!translated.Ok()) {
        return Result<SpeechTranslationResult>::Failure(translated.error.code,
                                                          translated.error.message);
    }

    SpeechTranslationResult out;
    out.transcript = std::move(stt.value);
    out.translation = std::move(translated.value);

    if (speak_output && synthesizer_ &&
        synthesizer_->IsAvailableForLanguage(out.translation.target_lang)) {
        const Error tts_err = synthesizer_->Speak(out.translation.translated_text,
                                                  out.translation.target_lang,
                                                  1.0, 1.0, voice, cancellation);
        out.synthesized = tts_err.Ok();
    }

    return Result<SpeechTranslationResult>::Success(std::move(out));
}

} /* namespace lingohimal::speech */
