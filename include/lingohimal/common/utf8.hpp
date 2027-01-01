#ifndef LINGOHIMAL_COMMON_UTF8_HPP
#define LINGOHIMAL_COMMON_UTF8_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace lingohimal::utf8 {

/* Validates that the byte sequence is well-formed UTF-8. */
bool IsValid(std::string_view text) noexcept;

/* Counts Unicode scalar values in a valid UTF-8 string. Returns 0 if invalid. */
std::size_t CountCodepoints(std::string_view text) noexcept;

/* Decodes the next codepoint at index, advancing index. Returns false on invalid input. */
bool NextCodepoint(std::string_view text, std::size_t& index, char32_t& out) noexcept;

/* Splits text on LF or CRLF while preserving line content without line endings. */
std::vector<std::string_view> SplitLines(std::string_view text);

/* Counts whitespace-delimited words using basic Unicode-safe boundaries. */
std::size_t CountWords(std::string_view text) noexcept;

} /* namespace lingohimal::utf8 */

#endif /* LINGOHIMAL_COMMON_UTF8_HPP */
