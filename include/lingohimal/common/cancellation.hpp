#ifndef LINGOHIMAL_COMMON_CANCELLATION_HPP
#define LINGOHIMAL_COMMON_CANCELLATION_HPP

#include <atomic>
#include <memory>

namespace lingohimal {

class CancellationToken {
public:
    CancellationToken()
        : cancelled_(std::make_shared<std::atomic<bool>>(false)) {}

    void Cancel() noexcept {
        cancelled_->store(true, std::memory_order_release);
    }

    void Reset() noexcept {
        cancelled_->store(false, std::memory_order_release);
    }

    bool IsCancelled() const noexcept {
        return cancelled_->load(std::memory_order_acquire);
    }

private:
    std::shared_ptr<std::atomic<bool>> cancelled_;
};

} /* namespace lingohimal */

#endif /* LINGOHIMAL_COMMON_CANCELLATION_HPP */
