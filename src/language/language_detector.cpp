#include "lingohimal/language/language_detector.hpp"
#include "lingohimal/common/utf8.hpp"

namespace lingohimal::language {

namespace {

bool IsDevanagari(char32_t cp) noexcept {
    return (cp >= 0x0900 && cp <= 0x097F) || (cp >= 0xA8E0 && cp <= 0xA8FF);
}

bool IsLatinLetter(char32_t cp) noexcept {
    return (cp >= U'A' && cp <= U'Z') || (cp >= U'a' && cp <= U'z') ||
           (cp >= 0x00C0 && cp <= 0x024F);
}

} /* namespace */

DetectionResult DetectLanguage(std::string_view text) {
    DetectionResult result;
    std::size_t devanagari_count = 0;
    std::size_t latin_count = 0;

    std::size_t index = 0;
    char32_t cp = 0;
    while (index < text.size()) {
        if (!utf8::NextCodepoint(text, index, cp)) {
            break;
        }
        if (IsDevanagari(cp)) {
            ++devanagari_count;
        } else if (IsLatinLetter(cp)) {
            ++latin_count;
        }
    }

    const std::size_t total = devanagari_count + latin_count;
    if (total == 0) {
        result.language_code = "und";
        result.confidence = 0.0;
        return result;
    }

    if (devanagari_count > 0 && latin_count > 0) {
        result.is_mixed = true;
    }

    if (devanagari_count >= latin_count) {
        result.language_code = "ne";
        result.confidence = static_cast<double>(devanagari_count) / static_cast<double>(total);
    } else {
        result.language_code = "en";
        result.confidence = static_cast<double>(latin_count) / static_cast<double>(total);
    }

    return result;
}

} /* namespace lingohimal::language */
