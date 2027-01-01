#include "lingohimal/translation/onnx_backend.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <vector>

#ifdef LINGOHIMAL_HAS_ONNXRUNTIME
#include <onnxruntime_cxx_api.h>
#endif

namespace lingohimal::translation {

namespace {

/* Parses a flat JSON object mapping token strings to integer IDs (vocab.json). */
std::unordered_map<std::string, std::int64_t> ParseVocabJson(const std::filesystem::path& path) {
    std::unordered_map<std::string, std::int64_t> vocab;
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return vocab;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    const std::string data = ss.str();

    std::size_t i = 0;
    const std::size_t n = data.size();
    while (i < n) {
        while (i < n && data[i] != '"') {
            ++i;
        }
        if (i >= n) {
            break;
        }
        ++i;
        std::string key;
        while (i < n && data[i] != '"') {
            if (data[i] == '\\' && i + 1 < n) {
                ++i;
                const char esc = data[i];
                if (esc == 'n') key.push_back('\n');
                else if (esc == 't') key.push_back('\t');
                else if (esc == 'r') key.push_back('\r');
                else key.push_back(esc);
            } else {
                key.push_back(data[i]);
            }
            ++i;
        }
        if (i >= n) {
            break;
        }
        ++i;
        while (i < n && (data[i] == ' ' || data[i] == '\t' || data[i] == '\r' || data[i] == '\n' || data[i] == ':')) {
            ++i;
        }
        bool neg = false;
        if (i < n && data[i] == '-') {
            neg = true;
            ++i;
        }
        std::int64_t val = 0;
        bool has_digit = false;
        while (i < n && std::isdigit(static_cast<unsigned char>(data[i]))) {
            has_digit = true;
            val = val * 10 + (data[i] - '0');
            ++i;
        }
        if (has_digit && !key.empty()) {
            vocab.emplace(std::move(key), neg ? -val : val);
        }
    }
    return vocab;
}

std::int64_t ParseConfigInt(const std::string& content, const std::string& key, std::int64_t fallback) {
    const std::string pattern = "\"" + key + "\"";
    std::size_t pos = content.find(pattern);
    if (pos == std::string::npos) {
        return fallback;
    }
    pos = content.find(':', pos + pattern.size());
    if (pos == std::string::npos) {
        return fallback;
    }
    ++pos;
    while (pos < content.size() && (content[pos] == ' ' || content[pos] == '\t')) {
        ++pos;
    }
    std::int64_t val = 0;
    bool has_digit = false;
    while (pos < content.size() && std::isdigit(static_cast<unsigned char>(content[pos]))) {
        has_digit = true;
        val = val * 10 + (content[pos] - '0');
        ++pos;
    }
    return has_digit ? val : fallback;
}

std::vector<std::int64_t> TokenizeWithVocab(
    const std::string& text,
    const std::unordered_map<std::string, std::int64_t>& vocab,
    const std::string& lang_prefix,
    std::int64_t unk_id,
    std::int64_t eos_id) {
    std::vector<std::int64_t> ids;
    if (!lang_prefix.empty()) {
        auto pit = vocab.find(lang_prefix);
        if (pit != vocab.end()) {
            ids.push_back(pit->second);
        }
    }

    const std::string spm_space = "\xE2\x96\x81"; /* U+2581 lower one eighth block */
    std::istringstream words(text);
    std::string word;
    while (words >> word) {
        const std::string marked = spm_space + word;
        auto it = vocab.find(marked);
        if (it != vocab.end()) {
            ids.push_back(it->second);
            continue;
        }
        auto raw_it = vocab.find(word);
        if (raw_it != vocab.end()) {
            ids.push_back(raw_it->second);
            continue;
        }
        /* Greedy longest-prefix subword fallback. */
        std::size_t pos = 0;
        while (pos < marked.size()) {
            std::size_t best_len = 0;
            std::int64_t best_id = unk_id;
            const std::size_t max_len = std::min<std::size_t>(marked.size() - pos, 32);
            for (std::size_t len = max_len; len >= 1; --len) {
                auto sub_it = vocab.find(marked.substr(pos, len));
                if (sub_it != vocab.end()) {
                    best_len = len;
                    best_id = sub_it->second;
                    break;
                }
            }
            ids.push_back(best_id);
            pos += (best_len > 0) ? best_len : 1;
        }
    }
    ids.push_back(eos_id);
    return ids;
}

std::string DetokenizeIds(
    const std::vector<std::int64_t>& ids,
    const std::unordered_map<std::int64_t, std::string>& id_to_token,
    std::int64_t pad_id,
    std::int64_t eos_id,
    std::int64_t bos_id) {
    const std::string spm_space = "\xE2\x96\x81";
    std::string out;
    for (std::int64_t id : ids) {
        if (id == eos_id) {
            break;
        }
        if (id == pad_id || id == bos_id) {
            continue;
        }
        auto it = id_to_token.find(id);
        if (it == id_to_token.end()) {
            continue;
        }
        std::string tok = it->second;
        if (tok == "<unk>" || tok == "<pad>" || tok == "</s>" || tok == "<s>") {
            continue;
        }
        if (tok.rfind(spm_space, 0) == 0) {
            if (!out.empty()) {
                out.push_back(' ');
            }
            out.append(tok.substr(spm_space.size()));
        } else {
            out.append(tok);
        }
    }
    return out;
}

} /* namespace */

struct OnnxTranslationBackend::Impl {
    std::string source_lang;
    std::string target_lang;
    std::string model_id;
    std::filesystem::path model_dir;
    std::unordered_map<std::string, std::int64_t> vocab;
    std::unordered_map<std::int64_t, std::string> id_to_token;
    std::int64_t pad_token_id = 64171;
    std::int64_t eos_token_id = 0;
    std::int64_t decoder_start_token_id = 64171;
    std::int64_t unk_token_id = 1;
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
    const std::filesystem::path vocab_path = manifest.directory / "vocab.json";
    std::error_code ec;
    if (!std::filesystem::is_regular_file(encoder_path, ec) ||
        !std::filesystem::is_regular_file(decoder_path, ec)) {
        return Error::Make(
            ErrorCode::ModelInvalid,
            "Model directory is missing encoder_model.onnx / decoder_model.onnx.");
    }

    auto vocab = ParseVocabJson(vocab_path);
    if (vocab.empty()) {
        return Error::Make(ErrorCode::ModelInvalid,
                           "Failed to load vocab.json from model directory.");
    }

    std::ifstream cfg_in(manifest.directory / "config.json", std::ios::binary);
    if (cfg_in) {
        std::ostringstream ss;
        ss << cfg_in.rdbuf();
        const std::string cfg = ss.str();
        impl_->pad_token_id = ParseConfigInt(cfg, "pad_token_id", impl_->pad_token_id);
        impl_->eos_token_id = ParseConfigInt(cfg, "eos_token_id", impl_->eos_token_id);
        impl_->decoder_start_token_id =
            ParseConfigInt(cfg, "decoder_start_token_id", impl_->pad_token_id);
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

    impl_->id_to_token.clear();
    for (const auto& [tok, id] : vocab) {
        impl_->id_to_token.emplace(id, tok);
    }
    impl_->vocab = std::move(vocab);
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
    impl_->vocab.clear();
    impl_->id_to_token.clear();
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
    try {
        Ort::MemoryInfo mem_info = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);

        std::string lang_prefix;
        if (request.target_lang == "ne") {
            lang_prefix = ">>nep<<";
        } else if (request.target_lang == "ko") {
            lang_prefix = ">>kor<<";
        }

        std::vector<std::int64_t> input_ids = TokenizeWithVocab(
            request.text, impl_->vocab, lang_prefix, impl_->unk_token_id, impl_->eos_token_id);
        const std::int64_t seq_len = static_cast<std::int64_t>(input_ids.size());
        std::vector<std::int64_t> attention_mask(input_ids.size(), 1);
        const std::int64_t enc_shape[2] = {1, seq_len};

        Ort::Value enc_input_ids = Ort::Value::CreateTensor<std::int64_t>(
            mem_info, input_ids.data(), input_ids.size(), enc_shape, 2);
        Ort::Value enc_attn_mask = Ort::Value::CreateTensor<std::int64_t>(
            mem_info, attention_mask.data(), attention_mask.size(), enc_shape, 2);

        const char* enc_input_names[] = {"input_ids", "attention_mask"};
        const char* enc_output_names[] = {"last_hidden_state"};
        std::vector<Ort::Value> enc_inputs;
        enc_inputs.push_back(std::move(enc_input_ids));
        enc_inputs.push_back(std::move(enc_attn_mask));

        auto enc_outputs = impl_->encoder_session->Run(
            Ort::RunOptions{nullptr},
            enc_input_names, enc_inputs.data(), enc_inputs.size(),
            enc_output_names, 1);

        auto& encoder_hidden = enc_outputs[0];
        const auto hidden_shape = encoder_hidden.GetTensorTypeAndShapeInfo().GetShape();
        const float* hidden_data = encoder_hidden.GetTensorData<float>();
        const std::size_t hidden_count = encoder_hidden.GetTensorTypeAndShapeInfo().GetElementCount();

        std::vector<std::int64_t> decoder_ids{impl_->decoder_start_token_id};
        std::vector<std::int64_t> generated;
        constexpr std::size_t kMaxNewTokens = 128;

        const char* dec_input_names[] = {
            "input_ids", "encoder_hidden_states", "encoder_attention_mask"
        };
        const char* dec_output_names[] = {"logits"};

        for (std::size_t step = 0; step < kMaxNewTokens; ++step) {
            if (request.cancellation.IsCancelled()) {
                return Result<std::string>::Failure(ErrorCode::Cancelled, "Translation cancelled.");
            }

            const std::int64_t dec_shape[2] = {1, static_cast<std::int64_t>(decoder_ids.size())};
            Ort::Value dec_input_ids = Ort::Value::CreateTensor<std::int64_t>(
                mem_info, decoder_ids.data(), decoder_ids.size(), dec_shape, 2);
            Ort::Value dec_hidden = Ort::Value::CreateTensor<float>(
                mem_info, const_cast<float*>(hidden_data), hidden_count,
                hidden_shape.data(), hidden_shape.size());
            Ort::Value dec_attn = Ort::Value::CreateTensor<std::int64_t>(
                mem_info, attention_mask.data(), attention_mask.size(), enc_shape, 2);

            std::vector<Ort::Value> dec_inputs;
            dec_inputs.push_back(std::move(dec_input_ids));
            dec_inputs.push_back(std::move(dec_hidden));
            dec_inputs.push_back(std::move(dec_attn));

            auto dec_outputs = impl_->decoder_session->Run(
                Ort::RunOptions{nullptr},
                dec_input_names, dec_inputs.data(), dec_inputs.size(),
                dec_output_names, 1);

            const auto& logits_val = dec_outputs[0];
            const auto logits_shape = logits_val.GetTensorTypeAndShapeInfo().GetShape();
            const std::size_t vocab_size = static_cast<std::size_t>(logits_shape.back());
            const std::size_t last_offset =
                (static_cast<std::size_t>(logits_shape[1]) - 1) * vocab_size;
            const float* logits = logits_val.GetTensorData<float>() + last_offset;

            std::int64_t best_id = 0;
            float best_score = logits[0];
            for (std::size_t v = 1; v < vocab_size; ++v) {
                if (logits[v] > best_score) {
                    best_score = logits[v];
                    best_id = static_cast<std::int64_t>(v);
                }
            }

            if (best_id == impl_->eos_token_id) {
                break;
            }
            decoder_ids.push_back(best_id);
            generated.push_back(best_id);
        }

        const std::string output = DetokenizeIds(
            generated, impl_->id_to_token,
            impl_->pad_token_id, impl_->eos_token_id, impl_->decoder_start_token_id);
        return Result<std::string>::Success(output);
    } catch (const Ort::Exception& ex) {
        return Result<std::string>::Failure(
            ErrorCode::BackendError,
            std::string("ONNX Runtime inference failed: ") + ex.what());
    }
#endif
}

} /* namespace lingohimal::translation */
