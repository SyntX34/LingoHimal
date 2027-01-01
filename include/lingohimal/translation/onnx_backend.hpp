#ifndef LINGOHIMAL_TRANSLATION_ONNX_BACKEND_HPP
#define LINGOHIMAL_TRANSLATION_ONNX_BACKEND_HPP

#include "lingohimal/translation/backend.hpp"

#include <memory>
#include <string>

namespace lingohimal::translation {

/* Neural machine translation backend powered by ONNX Runtime. */
class OnnxTranslationBackend final : public ITranslationBackend {
public:
    OnnxTranslationBackend();
    ~OnnxTranslationBackend() override;

    std::string BackendId() const override;
    bool SupportsPair(const std::string& source_lang,
                      const std::string& target_lang) const override;
    Error LoadModel(const models::ModelManifest& manifest,
                    const EngineConfig& config) override;
    void Unload() override;
    bool IsLoaded() const noexcept override;
    Result<std::string> Translate(const TranslationRequest& request) override;

    static bool IsRuntimeAvailable() noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} /* namespace lingohimal::translation */

#endif /* LINGOHIMAL_TRANSLATION_ONNX_BACKEND_HPP */
