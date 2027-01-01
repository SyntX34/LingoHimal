#ifndef LINGOHIMAL_CORE_TRANSLATION_ENGINE_HPP
#define LINGOHIMAL_CORE_TRANSLATION_ENGINE_HPP

#include "lingohimal/common/types.hpp"
#include "lingohimal/models/model_manager.hpp"
#include "lingohimal/translation/backend.hpp"
#include "lingohimal/translation/translation_cache.hpp"

#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace lingohimal::core {

class TranslationEngine {
public:
    explicit TranslationEngine(EngineConfig config = {});

    /* Registers a translation backend instance (for example ONNX Runtime). */
    void RegisterBackend(std::shared_ptr<translation::ITranslationBackend> backend);

    /* Loads a model manifest onto a matching registered backend. */
    Error LoadModel(const models::ModelManifest& manifest);

    /* Translates text using the active backend and bounded LRU cache. */
    Result<translation::TranslationResponse> Translate(const translation::TranslationRequest& request);

    /* Accesses the local model manager. */
    models::ModelManager& Models() noexcept {
        return model_manager_;
    }

    const models::ModelManager& Models() const noexcept {
        return model_manager_;
    }

    const EngineConfig& Config() const noexcept {
        return config_;
    }

    void ClearCache();

private:
    std::string BuildCacheKey(const std::string& source_lang,
                              const std::string& target_lang,
                              const std::string& text) const;

    EngineConfig config_;
    models::ModelManager model_manager_;
    translation::TranslationCache cache_;
    mutable std::mutex mutex_;
    std::vector<std::shared_ptr<translation::ITranslationBackend>> backends_;
    std::string active_model_id_;
};

} /* namespace lingohimal::core */

#endif /* LINGOHIMAL_CORE_TRANSLATION_ENGINE_HPP */
