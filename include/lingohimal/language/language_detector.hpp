#ifndef LINGOHIMAL_LANGUAGE_DETECTOR_HPP
#define LINGOHIMAL_LANGUAGE_DETECTOR_HPP

#include <string>
#include <string_view>

namespace lingohimal::language {

struct DetectionResult {
    std::string language_code;
    double confidence = 0.0;
    bool is_mixed = false;
};

/* Detects primary language using Unicode script distribution. */
DetectionResult DetectLanguage(std::string_view text);

} /* namespace lingohimal::language */

#endif /* LINGOHIMAL_LANGUAGE_DETECTOR_HPP */
