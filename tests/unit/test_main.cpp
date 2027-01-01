#include "lingohimal/common/cancellation.hpp"
#include "lingohimal/common/utf8.hpp"
#include "lingohimal/core/translation_engine.hpp"
#include "lingohimal/language/language_detector.hpp"
#include "lingohimal/models/model_manager.hpp"
#include "lingohimal/translation/translation_cache.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>

namespace {

int g_tests_run = 0;

void Check(bool condition, const char* name) {
    ++g_tests_run;
    if (!condition) {
        std::cerr << "TEST FAILED: " << name << '\n';
        std::abort();
    }
}

/* Test-only stub backend used to exercise engine orchestration without shipping a model. */
class StubBackend final : public lingohimal::translation::ITranslationBackend {
public:
    std::string BackendId() const override {
        return "stub";
    }

    bool SupportsPair(const std::string& source_lang,
                      const std::string& target_lang) const override {
        return source_lang == src_ && target_lang == dst_;
    }

    lingohimal::Error LoadModel(const lingohimal::models::ModelManifest& manifest,
                                const lingohimal::EngineConfig&) override {
        src_ = manifest.source_lang;
        dst_ = manifest.target_lang;
        loaded_ = true;
        return lingohimal::Error::Success();
    }

    void Unload() override {
        loaded_ = false;
    }

    bool IsLoaded() const noexcept override {
        return loaded_;
    }

    lingohimal::Result<std::string>
    Translate(const lingohimal::translation::TranslationRequest& request) override {
        ++calls_;
        return lingohimal::Result<std::string>::Success("[" + request.target_lang + "] " +
                                                        request.text);
    }

    int CallCount() const noexcept {
        return calls_;
    }

private:
    std::string src_;
    std::string dst_;
    bool loaded_ = false;
    int calls_ = 0;
};

void TestUtf8() {
    Check(lingohimal::utf8::IsValid("Hello"), "utf8 valid ascii");
    Check(lingohimal::utf8::IsValid("नमस्ते"), "utf8 valid devanagari");
    Check(!lingohimal::utf8::IsValid(std::string("\xFF\xFE", 2)), "utf8 rejects invalid bytes");
    Check(lingohimal::utf8::CountCodepoints("नमस्ते") == 6, "utf8 devanagari codepoint count");
    Check(lingohimal::utf8::CountWords("Hello   world\tfrom\nLingoHimal") == 4, "utf8 word count");
    const auto lines = lingohimal::utf8::SplitLines("a\nb\r\nc");
    Check(lines.size() == 3 && lines[0] == "a" && lines[1] == "b" && lines[2] == "c",
          "utf8 split lines");
}

void TestLanguageDetector() {
    const auto ne = lingohimal::language::DetectLanguage("म आज बजार जान्छु।");
    Check(ne.language_code == "ne" && !ne.is_mixed, "detect nepali");

    const auto en = lingohimal::language::DetectLanguage("Good morning everyone");
    Check(en.language_code == "en" && !en.is_mixed, "detect english");

    const auto mixed = lingohimal::language::DetectLanguage("Hello नमस्ते world");
    Check(mixed.is_mixed, "detect mixed script");

    const auto und = lingohimal::language::DetectLanguage("12345 !?");
    Check(und.language_code == "und", "detect undetermined");
}

void TestCache() {
    lingohimal::translation::TranslationCache cache(2);
    cache.Put("a", "1");
    cache.Put("b", "2");
    Check(cache.Get("a").value_or("") == "1", "cache hit updates lru");
    cache.Put("c", "3");
    Check(!cache.Get("b").has_value(), "cache evicts least recently used");
    Check(cache.Get("c").value_or("") == "3", "cache retains newest");
    cache.Clear();
    Check(cache.Size() == 0, "cache clear");
}

void TestPathSafetyAndEngine() {
    Check(lingohimal::models::ModelManager::IsSafeRelativePath("model/weights.bin"),
          "safe relative path");
    Check(!lingohimal::models::ModelManager::IsSafeRelativePath("../escape.bin"),
          "reject parent traversal");

    const auto temp_root = std::filesystem::temp_directory_path() / "lingohimal_unit_test_models";
    std::error_code ec;
    std::filesystem::remove_all(temp_root, ec);
    const auto src_dir = temp_root / "src_stub";
    std::filesystem::create_directories(src_dir, ec);
    {
        std::ofstream manifest_out(src_dir / "manifest.json");
        manifest_out << "{\n"
                     << "  \"id\": \"stub-en-ne\",\n"
                     << "  \"name\": \"Stub EN-NE\",\n"
                     << "  \"version\": \"1.0.0\",\n"
                     << "  \"backend\": \"stub\",\n"
                     << "  \"source_lang\": \"en\",\n"
                     << "  \"target_lang\": \"ne\"\n"
                     << "}\n";
    }

    lingohimal::EngineConfig cfg;
    cfg.models_directory = (temp_root / "managed").string();
    lingohimal::core::TranslationEngine engine(cfg);

    /* Without any loaded model, engine must fail honestly rather than faking output. */
    lingohimal::translation::TranslationRequest req;
    req.text = "Hello";
    req.source_lang = "en";
    req.target_lang = "ne";
    const auto missing = engine.Translate(req);
    Check(!missing.Ok() && missing.error.code == lingohimal::ErrorCode::ModelNotLoaded,
          "engine reports ModelNotLoaded");

    const auto imported = engine.Models().ImportModel(src_dir);
    Check(imported.Ok(), "model import succeeds");

    auto stub = std::make_shared<StubBackend>();
    engine.RegisterBackend(stub);
    const auto load_err = engine.LoadModel(imported.value);
    Check(load_err.Ok(), "engine loads manifest onto backend");

    const auto first = engine.Translate(req);
    Check(first.Ok() && !first.value.from_cache, "first translation misses cache");
    const auto second = engine.Translate(req);
    Check(second.Ok() && second.value.from_cache, "second translation hits cache");
    Check(stub->CallCount() == 1, "cache prevents redundant backend call");

    req.cancellation.Cancel();
    const auto cancelled = engine.Translate(req);
    Check(!cancelled.Ok() && cancelled.error.code == lingohimal::ErrorCode::Cancelled,
          "cancelled request returns Cancelled");

    std::filesystem::remove_all(temp_root, ec);
}

} /* namespace */

int main() {
    TestUtf8();
    TestLanguageDetector();
    TestCache();
    TestPathSafetyAndEngine();
    std::cout << "All " << g_tests_run << " unit assertions passed.\n";
    return 0;
}
