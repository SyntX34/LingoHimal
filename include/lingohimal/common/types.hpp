#ifndef LINGOHIMAL_COMMON_TYPES_HPP
#define LINGOHIMAL_COMMON_TYPES_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

namespace lingohimal {

enum class ErrorCode {
    None = 0,
    InvalidInput,
    InvalidUtf8,
    Cancelled,
    ModelNotFound,
    ModelNotLoaded,
    ModelInvalid,
    IntegrityCheckFailed,
    UnsupportedLanguagePair,
    IoError,
    PathTraversal,
    LimitExceeded,
    BackendError
};

struct Error {
    ErrorCode code = ErrorCode::None;
    std::string message;

    bool Ok() const noexcept {
        return code == ErrorCode::None;
    }

    static Error Success() {
        return Error{ErrorCode::None, {}};
    }

    static Error Make(ErrorCode error_code, std::string msg) {
        return Error{error_code, std::move(msg)};
    }
};

template <typename T>
struct Result {
    T value{};
    Error error{};

    bool Ok() const noexcept {
        return error.Ok();
    }

    static Result<T> Success(T val) {
        return Result<T>{std::move(val), Error::Success()};
    }

    static Result<T> Failure(ErrorCode code, std::string msg) {
        return Result<T>{T{}, Error::Make(code, std::move(msg))};
    }
};

struct EngineConfig {
    std::size_t max_threads = 0;
    std::size_t max_cache_entries = 1024;
    std::size_t max_input_bytes = 1024 * 1024;
    std::size_t memory_budget_bytes = 2ULL * 1024ULL * 1024ULL * 1024ULL;
    bool prefer_gpu = true;
    std::string preferred_provider = "auto";
    std::string models_directory = "models";
};

} /* namespace lingohimal */

#endif /* LINGOHIMAL_COMMON_TYPES_HPP */
