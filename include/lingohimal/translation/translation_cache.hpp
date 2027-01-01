#ifndef LINGOHIMAL_TRANSLATION_CACHE_HPP
#define LINGOHIMAL_TRANSLATION_CACHE_HPP

#include <cstddef>
#include <list>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

namespace lingohimal::translation {

/* Thread-safe bounded LRU cache for translated segments. */
class TranslationCache {
public:
    explicit TranslationCache(std::size_t max_entries);

    std::optional<std::string> Get(const std::string& key);
    void Put(const std::string& key, std::string value);
    void Clear();
    std::size_t Size() const;
    std::size_t Capacity() const noexcept {
        return max_entries_;
    }

private:
    using ListType = std::list<std::pair<std::string, std::string>>;

    std::size_t max_entries_;
    mutable std::mutex mutex_;
    ListType items_;
    std::unordered_map<std::string, ListType::iterator> index_;
};

} /* namespace lingohimal::translation */

#endif /* LINGOHIMAL_TRANSLATION_CACHE_HPP */
