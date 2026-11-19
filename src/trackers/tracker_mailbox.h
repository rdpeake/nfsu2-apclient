/*
 * tracker_mailbox.h - the hand-over of tracker state from the game thread to
 * the network thread: the latest value of each stored key, versioned, and the
 * bounces waiting to go. Host-tested (tests/win32 stands in for the lock's
 * <windows.h>).
 *
 * The game thread posts, the network thread takes; both under the mailbox's
 * own lock, held for one copy. A full bounce queue drops its oldest.
 */
#ifndef NFSU2_AP_TRACKER_MAILBOX_H
#define NFSU2_AP_TRACKER_MAILBOX_H

#include "core/exclusive_lock.h"
#include "trackers/tracker_state.h"

#include <array>
#include <mutex>
#include <optional>
#include <string_view>
#include <utility>

namespace trackers {

inline constexpr unsigned bounces_waiting_max = 8;

class mailbox {
public:
    constexpr mailbox() = default;
    mailbox(const mailbox &) = delete;
    mailbox &operator=(const mailbox &) = delete;

    void post_stored(stored_key key, const published_value &value) {
        std::lock_guard hold(lock_);
        stored_[std::to_underlying(key)] = value;
    }
    /* True when the oldest waiting bounce was dropped to make room. */
    bool post_bounce(std::string_view text) {
        std::lock_guard hold(lock_);
        const bool full = waiting_ == bounces_waiting_max;
        if (full) {
            oldest_ = (oldest_ + 1) % bounces_waiting_max;
            waiting_--;
        }
        bounces_[(oldest_ + waiting_) % bounces_waiting_max].assign("{}", text);
        waiting_++;
        return full;
    }

    /* The key's value when its version is not `sent_version`. */
    std::optional<published_value> take_stored(stored_key key, unsigned sent_version) const {
        std::lock_guard hold(lock_);
        const published_value &value = stored_[std::to_underlying(key)];
        if (!value.due(sent_version)) { return std::nullopt; }
        return value;
    }
    /* The oldest waiting bounce, removed. */
    std::optional<bounce_text> take_bounce() {
        std::lock_guard hold(lock_);
        if (!waiting_) { return std::nullopt; }
        const bounce_text text = bounces_[oldest_];
        oldest_ = (oldest_ + 1) % bounces_waiting_max;
        waiting_--;
        return text;
    }

private:
    mutable core::exclusive_lock lock_;
    std::array<published_value, stored_key_count> stored_{};
    std::array<bounce_text, bounces_waiting_max> bounces_{};
    unsigned oldest_ = 0;
    unsigned waiting_ = 0;
};

} // namespace trackers

#endif /* NFSU2_AP_TRACKER_MAILBOX_H */
