#ifndef LINGOHIMAL_TRANSLATION_BACKEND_HPP
#define LINGOHIMAL_TRANSLATION_BACKEND_HPP

#include "lingohimal/common/cancellation.hpp"
#include "lingohimal/common/types.hpp"
#include "lingohimal/models/model_manager.hpp"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace lingohimal::translation {

using ProgressCallback = std::function<void(double progress, const std::string& status)>;

struct TranslationRequest {
    std::string text;
    std::string source_lang;
    std::string target_lang;
    bool auto_detect = false;
    CancellationToken cancellation;
    ProgressCallback on_progress;
};

struct TranslationResponse {
    std::string translated_text;
    std::string detected_source_lang;
    std::string target_lang;
    std::string model_id;
    bool from_cache = false;
    double elapsed_ms = 0.0;
};

/* Interface implemented by pluggable neural machine translation backends. */
class ITranslationBackend {
public:
    virtual ~ITranslationBackend() = default;

    virtual std::string BackendId() const = 0;
    virtual bool SupportsPair(const std::string& source_lang,
                              const std::string& target_lang) const = 0;
    virtual Error LoadModel(const models::ModelManifest& manifest,
                            const EngineConfig& config) = 0;
    virtual void Unload() = 0;
    virtual bool IsLoaded() const noexcept = 0;
    virtual Result<std::string> Translate(const TranslationRequest& request) = 0;
};

} /* namespace lingohimal::translation */

#endif /* LINGOHIMAL_TRANSLATION_BACKEND_HPP */
