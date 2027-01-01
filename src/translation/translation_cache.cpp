#include "lingohimal/translation/translation_cache.hpp"

namespace lingohimal::translation {

TranslationCache::TranslationCache(std::size_t max_entries)
    : max_entries_(max_entries) {}

std::optional<std::string> TranslationCache::Get(const std::string& key) {
    if (max_entries_ == 0) {
        return std::nullopt;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = index_.find(key);
    if (it == index_.end()) {
        return std::nullopt;
    }
    items_.splice(items_.begin(), items_, it->second);
    return it->second->second;
}

void TranslationCache::Put(const std::string& key, std::string value) {
    if (max_entries_ == 0) {
        return;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = index_.find(key);
    if (it != index_.end()) {
        it->second->second = std::move(value);
        items_.splice(items_.begin(), items_, it->second);
        return;
    }

    if (items_.size() >= max_entries_) {
        const auto& last = items_.back();
        index_.erase(last.first);
        items_.pop_back();
    }

    items_.emplace_front(key, std::move(value));
    index_[items_.front().first] = items_.begin();
}

void TranslationCache::Clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    items_.clear();
    index_.clear();
}

std::size_t TranslationCache::Size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return items_.size();
}

} /* namespace lingohimal::translation */
