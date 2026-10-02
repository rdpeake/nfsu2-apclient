/*
 * bounded_queue.h - a first-in first-out queue of fixed capacity that two
 * threads share under one core::exclusive_lock. It never allocates, so the
 * game thread may add to it inside a frame.
 *
 *   constinit core::bounded_queue<long long, 2048> g_checks;
 *   if (!g_checks.push(location_ids)) { ... nothing was added: full ... }
 */
#ifndef NFSU2_AP_CORE_BOUNDED_QUEUE_H
#define NFSU2_AP_CORE_BOUNDED_QUEUE_H

#include "core/exclusive_lock.h"

#include <array>
#include <cstddef>
#include <mutex>
#include <span>

namespace core {

template <typename Value, std::size_t Capacity> class bounded_queue {
public:
    static constexpr std::size_t capacity = Capacity;

    constexpr bounded_queue() = default;
    bounded_queue(const bounded_queue &) = delete;
    bounded_queue &operator=(const bounded_queue &) = delete;

    /* Adds every value, or none when they do not all fit. */
    bool push(std::span<const Value> values) noexcept {
        const std::lock_guard hold(lock_);
        if (values.size() > Capacity - count_) { return false; }
        for (const Value &value : values) {
            values_[(first_ + count_) % Capacity] = value;
            count_++;
        }
        return true;
    }

    /* Moves the oldest values into `out`, as many as fit; returns how many. */
    std::size_t take(std::span<Value> out) noexcept {
        const std::lock_guard hold(lock_);
        std::size_t taken = 0;
        while (taken < out.size() && count_ > 0) {
            out[taken] = values_[first_];
            taken++;
            first_ = (first_ + 1) % Capacity;
            count_--;
        }
        return taken;
    }

    std::size_t size() const noexcept {
        const std::lock_guard hold(lock_);
        return count_;
    }

    void clear() noexcept {
        const std::lock_guard hold(lock_);
        first_ = 0;
        count_ = 0;
    }

private:
    mutable exclusive_lock lock_;
    std::array<Value, Capacity> values_{};
    std::size_t first_ = 0;
    std::size_t count_ = 0;
};

} // namespace core

#endif /* NFSU2_AP_CORE_BOUNDED_QUEUE_H */
