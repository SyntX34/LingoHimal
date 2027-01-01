#include "lingohimal/core/translation_engine.hpp"
#include "lingohimal/common/utf8.hpp"
#include "lingohimal/language/language_detector.hpp"

#include <chrono>

namespace lingohimal::core {

TranslationEngine::TranslationEngine(EngineConfig config)
    : config_(std::move(config)),
      model_manager_(config_.models_directory),
      cache_(config_.max_cache_entries) {}

void TranslationEngine::RegisterBackend(std::shared_ptr<translation::ITranslationBackend> backend) {
    if (!backend) {
        return;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    backends_.push_back(std::move(backend));
}

Error TranslationEngine::LoadModel(const models::ModelManifest& manifest) {
    const Error verify_err = model_manager_.VerifyModel(manifest);
    if (!verify_err.Ok()) {
        return verify_err;
    }

    std::shared_ptr<translation::ITranslationBackend> matched;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const auto& backend : backends_) {
            if (backend->BackendId() == manifest.backend) {
                matched = backend;
                break;
            }
        }
    }

    if (!matched) {
        return Error::Make(ErrorCode::BackendError,
                           "No registered backend matches: " + manifest.backend);
    }

    const Error load_err = matched->LoadModel(manifest, config_);
    if (!load_err.Ok()) {
        return load_err;
    }

    {
        std::lock_guard<std::mutex> lock(mutex_);
        active_model_id_ = manifest.id;
    }
    cache_.Clear();
    return Error::Success();
}

Result<translation::TranslationResponse>
TranslationEngine::Translate(const translation::TranslationRequest& request) {
    const auto start_time = std::chrono::steady_clock::now();

    if (request.cancellation.IsCancelled()) {
        return Result<translation::TranslationResponse>::Failure(ErrorCode::Cancelled,
                                                                 "Translation cancelled.");
    }

    if (request.text.empty()) {
        return Result<translation::TranslationResponse>::Failure(ErrorCode::InvalidInput,
                                                                 "Input text is empty.");
    }

    if (request.text.size() > config_.max_input_bytes) {
        return Result<translation::TranslationResponse>::Failure(
            ErrorCode::LimitExceeded,
            "Input text exceeds configured maximum byte limit.");
    }

    if (!utf8::IsValid(request.text)) {
        return Result<translation::TranslationResponse>::Failure(ErrorCode::InvalidUtf8,
                                                                 "Input text is not valid UTF-8.");
    }

    std::string source_lang = request.source_lang;
    std::string target_lang = request.target_lang;

    if (request.auto_detect || source_lang.empty() || source_lang == "auto") {
        const auto detected = language::DetectLanguage(request.text);
        if (detected.language_code == "und") {
            return Result<translation::TranslationResponse>::Failure(
                ErrorCode::InvalidInput,
                "Could not detect source language from input text.");
        }
        source_lang = detected.language_code;
    }

    if (target_lang.empty()) {
        target_lang = (source_lang == "ne") ? "en" : "ne";
    }

    const std::string cache_key = BuildCacheKey(source_lang, target_lang, request.text);
    if (auto cached = cache_.Get(cache_key)) {
        const auto elapsed = std::chrono::duration<double, std::milli>(
                                 std::chrono::steady_clock::now() - start_time)
                                 .count();
        translation::TranslationResponse response;
        response.translated_text = std::move(*cached);
        response.detected_source_lang = source_lang;
        response.target_lang = target_lang;
        response.from_cache = true;
        response.elapsed_ms = elapsed;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            response.model_id = active_model_id_;
        }
        return Result<translation::TranslationResponse>::Success(std::move(response));
    }

    std::shared_ptr<translation::ITranslationBackend> selected;
    std::string model_id;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        model_id = active_model_id_;
        for (const auto& backend : backends_) {
            if (backend->IsLoaded() && backend->SupportsPair(source_lang, target_lang)) {
                selected = backend;
                break;
            }
        }
    }

    if (!selected) {
        return Result<translation::TranslationResponse>::Failure(
            ErrorCode::ModelNotLoaded,
            "No loaded model supports language pair " + source_lang + " to " + target_lang +
                ". Import a compatible model into '" + config_.models_directory + "' first.");
    }

    if (request.cancellation.IsCancelled()) {
        return Result<translation::TranslationResponse>::Failure(ErrorCode::Cancelled,
                                                                 "Translation cancelled.");
    }

    translation::TranslationRequest resolved = request;
    resolved.source_lang = source_lang;
    resolved.target_lang = target_lang;

    auto backend_result = selected->Translate(resolved);
    if (!backend_result.Ok()) {
        return Result<translation::TranslationResponse>::Failure(backend_result.error.code,
                                                                 backend_result.error.message);
    }

    cache_.Put(cache_key, backend_result.value);

    const auto elapsed = std::chrono::duration<double, std::milli>(
                             std::chrono::steady_clock::now() - start_time)
                             .count();
    translation::TranslationResponse response;
    response.translated_text = std::move(backend_result.value);
    response.detected_source_lang = std::move(source_lang);
    response.target_lang = std::move(target_lang);
    response.model_id = std::move(model_id);
    response.from_cache = false;
    response.elapsed_ms = elapsed;

    return Result<translation::TranslationResponse>::Success(std::move(response));
}

void TranslationEngine::ClearCache() {
    cache_.Clear();
}

std::string TranslationEngine::BuildCacheKey(const std::string& source_lang,
                                             const std::string& target_lang,
                                             const std::string& text) const {
    std::string key;
    key.reserve(source_lang.size() + target_lang.size() + text.size() + 2);
    key.append(source_lang);
    key.push_back('|');
    key.append(target_lang);
    key.push_back('|');
    key.append(text);
    return key;
}

} /* namespace lingohimal::core */
