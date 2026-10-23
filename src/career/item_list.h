/*
 * item_list.h - the slot's received items, in the room's order, and the
 * merge of one ReceivedItems packet into them. No Win32, host-tested.
 *
 * Index 0 restates the list, so it is written in place; a positive index
 * writes at its own position; a negative one appends. The count only grows:
 * an AP slot's item list is append-only, so overwriting in place converges
 * on the same list without ever showing a reader a shortened one. A gap left
 * by a skipped index holds 0 until the room fills it.
 *
 * Threads: the client thread merges; any thread reads. Each id is stored
 * before the count that covers it (a release store), so every id below a
 * count read with acquire is whole. clear() runs with the client stopped.
 */
#ifndef NFSU2_AP_ITEM_LIST_H
#define NFSU2_AP_ITEM_LIST_H

#include <array>
#include <atomic>
#include <cstddef>
#include <span>

namespace career {

template <std::size_t Capacity> class item_list {
public:
    struct merge_result {
        std::size_t at = 0;      /* the position of the packet's first item */
        bool changed = false;    /* an id was added or differs from the one in its place */
        std::size_t dropped = 0; /* items past the capacity */
    };

    constexpr item_list() = default;
    item_list(const item_list &) = delete;
    item_list &operator=(const item_list &) = delete;

    /* first_index < 0: append. */
    merge_result merge(std::span<const long long> ids, int first_index) {
        merge_result result;
        std::size_t count = count_.load(std::memory_order_relaxed);
        result.at = first_index < 0 ? count : static_cast<std::size_t>(first_index);
        for (std::size_t i = 0; i < ids.size(); i++) {
            const std::size_t position = result.at + i;
            if (position >= Capacity) {
                result.dropped++;
                continue;
            }
            while (count < position) {
                ids_[count] = 0;
                count++;
                count_.store(count, std::memory_order_release);
            }
            if (position == count || ids_[position] != ids[i]) { result.changed = true; }
            ids_[position] = ids[i];
            if (position >= count) {
                count = position + 1;
                count_.store(count, std::memory_order_release);
            }
        }
        return result;
    }

    std::size_t size() const { return count_.load(std::memory_order_acquire); }
    long long at(std::size_t position) const { return ids_[position]; }
    bool received(long long id) const {
        const std::size_t count = size();
        for (std::size_t i = 0; i < count; i++) {
            if (ids_[i] == id) { return true; }
        }
        return false;
    }
    unsigned count_of(long long id) const {
        const std::size_t count = size();
        unsigned found = 0;
        for (std::size_t i = 0; i < count; i++) {
            if (ids_[i] == id) { found++; }
        }
        return found;
    }
    void clear() { count_.store(0, std::memory_order_release); }

private:
    std::array<long long, Capacity> ids_{};
    std::atomic<std::size_t> count_{0};
};

} // namespace career

#endif /* NFSU2_AP_ITEM_LIST_H */
