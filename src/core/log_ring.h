/*
 * log_ring.h - the byte ring between the threads that log and the one thread
 * that writes nfsu2_ap.log.
 *
 * Lines go in whole or not at all: a line that does not fit is dropped and
 * counted, never split, so what reaches the file is always complete lines.
 * The put and taken counts run on; the capacity is a power of two and a
 * byte's place is its count masked by it. Callers hold the lock.
 *
 * No platform headers, so the host tests can compile it.
 */
#ifndef NFSU2_AP_LOG_RING_H
#define NFSU2_AP_LOG_RING_H

#include <cstddef>
#include <span>

namespace core {

class log_ring {
public:
    /* `storage` holds the bytes; its size is a power of two. */
    constexpr explicit log_ring(std::span<char> storage) : storage_(storage) {}

    std::size_t used() const { return put_count_ - taken_count_; }

    /* true = stored; false = no room: the line is dropped and counted. */
    bool put(std::span<const char> line) {
        if (line.size() > capacity() - used()) {
            dropped_lines_++;
            return false;
        }
        for (const char byte : line) {
            storage_[put_count_ & (capacity() - 1)] = byte;
            put_count_++;
        }
        return true;
    }

    /* Moves up to out.size() bytes out, oldest first. Returns how many. */
    std::size_t take(std::span<char> out) {
        std::size_t count = used();
        if (count > out.size()) { count = out.size(); }

        for (std::size_t i = 0; i < count; i++) {
            out[i] = storage_[taken_count_ & (capacity() - 1)];
            taken_count_++;
        }
        return count;
    }

    /* The lines refused since the last call; the count restarts at 0. */
    unsigned take_dropped_lines() {
        const unsigned dropped = dropped_lines_;
        dropped_lines_ = 0;
        return dropped;
    }

private:
    std::size_t capacity() const { return storage_.size(); }

    std::span<char> storage_;
    std::size_t put_count_ = 0;
    std::size_t taken_count_ = 0;
    unsigned dropped_lines_ = 0;
};

} // namespace core

#endif /* NFSU2_AP_LOG_RING_H */
