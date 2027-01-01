#include "lingohimal/common/utf8.hpp"

namespace lingohimal::utf8 {

bool NextCodepoint(std::string_view text, std::size_t& index, char32_t& out) noexcept {
    if (index >= text.size()) {
        return false;
    }

    const auto b0 = static_cast<unsigned char>(text[index]);
    if (b0 < 0x80) {
        out = static_cast<char32_t>(b0);
        index += 1;
        return true;
    }

    if ((b0 & 0xE0) == 0xC0) {
        if (index + 1 >= text.size()) {
            return false;
        }
        const auto b1 = static_cast<unsigned char>(text[index + 1]);
        if ((b1 & 0xC0) != 0x80) {
            return false;
        }
        const char32_t cp = (static_cast<char32_t>(b0 & 0x1F) << 6) |
                            static_cast<char32_t>(b1 & 0x3F);
        if (cp < 0x80) {
            return false;
        }
        out = cp;
        index += 2;
        return true;
    }

    if ((b0 & 0xF0) == 0xE0) {
        if (index + 2 >= text.size()) {
            return false;
        }
        const auto b1 = static_cast<unsigned char>(text[index + 1]);
        const auto b2 = static_cast<unsigned char>(text[index + 2]);
        if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80) {
            return false;
        }
        const char32_t cp = (static_cast<char32_t>(b0 & 0x0F) << 12) |
                            (static_cast<char32_t>(b1 & 0x3F) << 6) |
                            static_cast<char32_t>(b2 & 0x3F);
        if (cp < 0x800 || (cp >= 0xD800 && cp <= 0xDFFF)) {
            return false;
        }
        out = cp;
        index += 3;
        return true;
    }

    if ((b0 & 0xF8) == 0xF0) {
        if (index + 3 >= text.size()) {
            return false;
        }
        const auto b1 = static_cast<unsigned char>(text[index + 1]);
        const auto b2 = static_cast<unsigned char>(text[index + 2]);
        const auto b3 = static_cast<unsigned char>(text[index + 3]);
        if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80 || (b3 & 0xC0) != 0x80) {
            return false;
        }
        const char32_t cp = (static_cast<char32_t>(b0 & 0x07) << 18) |
                            (static_cast<char32_t>(b1 & 0x3F) << 12) |
                            (static_cast<char32_t>(b2 & 0x3F) << 6) |
                            static_cast<char32_t>(b3 & 0x3F);
        if (cp < 0x10000 || cp > 0x10FFFF) {
            return false;
        }
        out = cp;
        index += 4;
        return true;
    }

    return false;
}

bool IsValid(std::string_view text) noexcept {
    std::size_t index = 0;
    char32_t cp = 0;
    while (index < text.size()) {
        if (!NextCodepoint(text, index, cp)) {
            return false;
        }
    }
    return true;
}

std::size_t CountCodepoints(std::string_view text) noexcept {
    std::size_t index = 0;
    std::size_t count = 0;
    char32_t cp = 0;
    while (index < text.size()) {
        if (!NextCodepoint(text, index, cp)) {
            return 0;
        }
        ++count;
    }
    return count;
}

std::vector<std::string_view> SplitLines(std::string_view text) {
    std::vector<std::string_view> lines;
    std::size_t start = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\n') {
            std::size_t end = i;
            if (end > start && text[end - 1] == '\r') {
                --end;
            }
            lines.push_back(text.substr(start, end - start));
            start = i + 1;
        }
    }
    if (start <= text.size()) {
        std::size_t end = text.size();
        if (end > start && text[end - 1] == '\r') {
            --end;
        }
        lines.push_back(text.substr(start, end - start));
    }
    return lines;
}

std::size_t CountWords(std::string_view text) noexcept {
    std::size_t index = 0;
    std::size_t words = 0;
    bool in_word = false;
    char32_t cp = 0;
    while (index < text.size()) {
        if (!NextCodepoint(text, index, cp)) {
            break;
        }
        const bool is_space = (cp == U' ' || cp == U'\t' || cp == U'\n' || cp == U'\r' ||
                               cp == U'\u00A0' || cp == U'\u200B');
        if (is_space) {
            in_word = false;
        } else if (!in_word) {
            in_word = true;
            ++words;
        }
    }
    return words;
}

} /* namespace lingohimal::utf8 */
