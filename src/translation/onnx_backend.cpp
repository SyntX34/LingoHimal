#include "lingohimal/translation/onnx_backend.hpp"

#include <filesystem>

#ifdef LINGOHIMAL_HAS_ONNXRUNTIME
#include <onnxruntime_cxx_api.h>
#endif

namespace lingohimal::translation {

struct OnnxTranslationBackend::Impl {
    std::string source_lang;
    std::string target_lang;
    std::string model_id;
    std::filesystem::path model_dir;
    bool loaded = false;
#ifdef LINGOHIMAL_HAS_ONNXRUNTIME
    Ort::Env env{ORT_LOGGING_LEVEL_WARNING, "LingoHimal"};
    std::unique_ptr<Ort::Session> encoder_session;
    std::unique_ptr<Ort::Session> decoder_session;
#endif
};

OnnxTranslationBackend::OnnxTranslationBackend()
    : impl_(std::make_unique<Impl>()) {}

OnnxTranslationBackend::~OnnxTranslationBackend() {
    Unload();
}

std::string OnnxTranslationBackend::BackendId() const {
    return "onnxruntime";
}

bool OnnxTranslationBackend::IsRuntimeAvailable() noexcept {
#ifdef LINGOHIMAL_HAS_ONNXRUNTIME
    return true;
#else
    return false;
#endif
}

bool OnnxTranslationBackend::SupportsPair(const std::string& source_lang,
                                          const std::string& target_lang) const {
    return impl_->loaded && impl_->source_lang == source_lang && impl_->target_lang == target_lang;
}

Error OnnxTranslationBackend::LoadModel(const models::ModelManifest& manifest,
                                        const EngineConfig& config) {
    Unload();

#ifndef LINGOHIMAL_HAS_ONNXRUNTIME
    (void)manifest;
    (void)config;
    return Error::Make(ErrorCode::BackendError,
                       "ONNX Runtime SDK was not linked into this build.");
#else
    const std::filesystem::path encoder_path = manifest.directory / "encoder_model.onnx";
    const std::filesystem::path decoder_path = manifest.directory / "decoder_model.onnx";
    std::error_code ec;
    if (!std::filesystem::is_regular_file(encoder_path, ec) ||
        !std::filesystem::is_regular_file(decoder_path, ec)) {
        return Error::Make(
            ErrorCode::ModelInvalid,
            "Model directory is missing encoder_model.onnx / decoder_model.onnx. "
            "PyTorch pytorch_model.bin files must be exported to ONNX first.");
    }

    try {
        Ort::SessionOptions opts;
        if (config.max_threads > 0) {
            opts.SetIntraOpNumThreads(static_cast<int>(config.max_threads));
        }
        opts.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);

#ifdef _WIN32
        impl_->encoder_session = std::make_unique<Ort::Session>(
            impl_->env, encoder_path.wstring().c_str(), opts);
        impl_->decoder_session = std::make_unique<Ort::Session>(
            impl_->env, decoder_path.wstring().c_str(), opts);
#else
        impl_->encoder_session = std::make_unique<Ort::Session>(
            impl_->env, encoder_path.string().c_str(), opts);
        impl_->decoder_session = std::make_unique<Ort::Session>(
            impl_->env, decoder_path.string().c_str(), opts);
#endif
    } catch (const Ort::Exception& ex) {
        Unload();
        return Error::Make(ErrorCode::BackendError,
                           std::string("ONNX Runtime failed to load model: ") + ex.what());
    }

    impl_->source_lang = manifest.source_lang;
    impl_->target_lang = manifest.target_lang;
    impl_->model_id = manifest.id;
    impl_->model_dir = manifest.directory;
    impl_->loaded = true;
    return Error::Success();
#endif
}

void OnnxTranslationBackend::Unload() {
#ifdef LINGOHIMAL_HAS_ONNXRUNTIME
    impl_->decoder_session.reset();
    impl_->encoder_session.reset();
#endif
    impl_->source_lang.clear();
    impl_->target_lang.clear();
    impl_->model_id.clear();
    impl_->model_dir.clear();
    impl_->loaded = false;
}

bool OnnxTranslationBackend::IsLoaded() const noexcept {
    return impl_->loaded;
}

Result<std::string> OnnxTranslationBackend::Translate(const TranslationRequest& request) {
    if (!impl_->loaded) {
        return Result<std::string>::Failure(ErrorCode::ModelNotLoaded,
                                            "No ONNX model is currently loaded.");
    }
    if (request.cancellation.IsCancelled()) {
        return Result<std::string>::Failure(ErrorCode::Cancelled,
                                            "Translation cancelled.");
    }
#ifndef LINGOHIMAL_HAS_ONNXRUNTIME
    return Result<std::string>::Failure(ErrorCode::BackendError,
                                        "ONNX Runtime SDK was not linked into this build.");
#else
    return Result<std::string>::Failure(
        ErrorCode::BackendError,
        "ONNX sessions loaded for " + impl_->model_id +
            ". SentencePiece tokenizer and autoregressive decoder loop are required next.");
#endif
}

} /* namespace lingohimal::translation */
