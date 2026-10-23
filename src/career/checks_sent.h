/*
 * checks_sent.h - which of this seed's checks the server has, and which
 * locations the room has at all. No Win32, host-tested.
 *
 * checks_sent: a latch per check, set when it is sent or when the server
 * lists it as checked, and kept across career loads. Threads: the network
 * thread marks what the server lists, the game thread marks what it sends
 * and reads every latch, the window thread forgets them all (Connect, client
 * stopped). A latch only goes 0 -> 1 between forgets, and a late read only
 * re-sends a check the server ignores, so relaxed atomics are enough.
 *
 * Race checks are latched per race, which the game thread maps from the
 * server's race location offsets once the .APUNLOCK is loaded; the offsets
 * are marked as they arrive, often before it is, and a generation counter
 * tells the game thread a new one came.
 *
 * room_locations: every sponsor-slot and win-count location the room has
 * for this slot, written whole by the network thread and published with a
 * release store; the game thread reads it after an acquire. A reconnect to
 * the same room lists the same locations, and an unchanged list is not
 * rewritten, so the game thread never sees it unknown for that.
 */
#ifndef NFSU2_AP_CHECKS_SENT_H
#define NFSU2_AP_CHECKS_SENT_H

#include "career/unlock_file.h"
#include "lookup/archipelago_ids.h"

#include <array>
#include <atomic>
#include <span>

namespace career {

/* One win-counter's latches for a stage, index n-1 = win n. */
using win_latches = std::array<unsigned char, ids::wins_per_counter>;

class checks_sent {
public:
    constexpr checks_sent() = default;
    checks_sent(const checks_sent &) = delete;
    checks_sent &operator=(const checks_sent &) = delete;

    bool race_sent(unsigned race) const { return race < max_races && load(races_[race]); }
    /* True when the latch was newly set. */
    bool mark_race_sent(unsigned race) { return race < max_races && mark(races_[race]); }

    bool sponsor_slot_sent(unsigned stage, unsigned slot) const {
        return load(sponsor_[stage][slot]);
    }
    bool mark_sponsor_slot_sent(unsigned stage, unsigned slot) {
        return mark(sponsor_[stage][slot]);
    }

    /* `win` is 1-based. */
    bool win_sent(unsigned stage, unsigned counter, unsigned win) const {
        return load(wins_[stage][counter][win - 1]);
    }
    bool mark_win_sent(unsigned stage, unsigned counter, unsigned win) {
        return mark(wins_[stage][counter][win - 1]);
    }
    win_latches wins_sent(unsigned stage, unsigned counter) const {
        win_latches latches{};
        for (unsigned i = 0; i < ids::wins_per_counter; i++) {
            latches[i] = load(wins_[stage][counter][i]);
        }
        return latches;
    }

    bool perf_sent(unsigned part) const { return load(perf_[part]); }
    bool mark_perf_sent(unsigned part) { return mark(perf_[part]); }
    bool perf_car_sent(unsigned slot, unsigned part) const { return load(perf_car_[slot][part]); }
    bool mark_perf_car_sent(unsigned slot, unsigned part) { return mark(perf_car_[slot][part]); }

    /* A race location offset the server lists as checked. */
    void mark_checked_on_server(unsigned location_offset) {
        if (location_offset >= no_location || !mark(server_checked_[location_offset])) { return; }
        server_marks_.fetch_add(1, std::memory_order_relaxed);
    }
    bool checked_on_server(unsigned location_offset) const {
        return location_offset < no_location && load(server_checked_[location_offset]);
    }
    /* Rises with every new server mark and every forget. */
    unsigned server_marks() const { return server_marks_.load(std::memory_order_relaxed); }

    /* Connect: a new room may have other checks. */
    void forget() {
        for (auto &flag : races_) { flag.store(0, std::memory_order_relaxed); }
        for (auto &stage : sponsor_) {
            for (auto &flag : stage) { flag.store(0, std::memory_order_relaxed); }
        }
        for (auto &stage : wins_) {
            for (auto &counter : stage) {
                for (auto &flag : counter) { flag.store(0, std::memory_order_relaxed); }
            }
        }
        for (auto &flag : perf_) { flag.store(0, std::memory_order_relaxed); }
        for (auto &slot : perf_car_) {
            for (auto &flag : slot) { flag.store(0, std::memory_order_relaxed); }
        }
        for (auto &flag : server_checked_) { flag.store(0, std::memory_order_relaxed); }
        server_marks_.fetch_add(1, std::memory_order_relaxed);
    }

private:
    using latch = std::atomic<unsigned char>;
    static_assert(latch::is_always_lock_free);
    static bool load(const latch &flag) { return flag.load(std::memory_order_relaxed) != 0; }
    static bool mark(latch &flag) { return flag.exchange(1, std::memory_order_relaxed) == 0; }

    std::array<latch, max_races> races_{};
    std::array<std::array<latch, ids::sponsor_slots>, ids::stages> sponsor_{};
    std::array<std::array<std::array<latch, ids::wins_per_counter>, ids::win_counters>, ids::stages>
        wins_{};
    std::array<latch, ids::catalogue_parts> perf_{};
    std::array<std::array<latch, ids::catalogue_parts>, ids::car_slots> perf_car_{};
    std::array<latch, no_location> server_checked_{};
    std::atomic<unsigned> server_marks_{0};
};

class room_locations {
public:
    constexpr room_locations() = default;
    room_locations(const room_locations &) = delete;
    room_locations &operator=(const room_locations &) = delete;

    /* What a listing held. */
    struct listing {
        unsigned sponsor_slots = 0;
        unsigned wins = 0;
        bool unchanged = false; /* the same set was already known: nothing was written */
    };

    /* Network thread: the room's locations, ids of which `location_base` is
     * the first. A new set is not known while it is written, so no reader
     * takes a half-built list. */
    listing replace(std::span<const long long> location_ids, long long location_base) {
        if (lists_exactly(location_ids, location_base)) {
            return listing{sponsor_slot_count_, win_count_, true};
        }

        known_.store(false, std::memory_order_relaxed);
        clear();
        sponsor_slot_count_ = 0;
        win_count_ = 0;
        for (const long long location : location_ids) {
            const ids::location_key key = ids::classify_location(location - location_base);
            if (key.kind == ids::location_kind::sponsor) {
                sponsor_[key.stage][key.ordinal].store(1, std::memory_order_relaxed);
                sponsor_slot_count_++;
            }
            else if (key.kind == ids::location_kind::win) {
                wins_[key.stage][key.counter][key.win - 1].store(1, std::memory_order_relaxed);
                win_count_++;
            }
        }
        known_.store(true, std::memory_order_release);
        return listing{sponsor_slot_count_, win_count_, false};
    }
    /* Connect: nothing listed yet. */
    void forget() { known_.store(false, std::memory_order_relaxed); }

    /* False until the room has listed its locations. */
    bool known() const { return known_.load(std::memory_order_acquire); }
    bool has_sponsor_slot(unsigned stage, unsigned slot) const {
        return sponsor_[stage][slot].load(std::memory_order_relaxed) != 0;
    }
    bool has_win(unsigned stage, unsigned counter, unsigned win) const {
        return wins_[stage][counter][win - 1].load(std::memory_order_relaxed) != 0;
    }
    win_latches wins(unsigned stage, unsigned counter) const {
        win_latches listed{};
        for (unsigned i = 0; i < ids::wins_per_counter; i++) {
            listed[i] = wins_[stage][counter][i].load(std::memory_order_relaxed);
        }
        return listed;
    }

private:
    /* Known, and `location_ids` are exactly the held sponsor slots and wins:
     * each one held, and as many (the ids are distinct, as a set's are). */
    bool lists_exactly(std::span<const long long> location_ids, long long location_base) const {
        if (!known_.load(std::memory_order_relaxed)) { return false; }

        unsigned held = 0;
        for (const long long location : location_ids) {
            const ids::location_key key = ids::classify_location(location - location_base);
            if (key.kind == ids::location_kind::sponsor) {
                if (!has_sponsor_slot(key.stage, key.ordinal)) { return false; }
                held++;
            }
            else if (key.kind == ids::location_kind::win) {
                if (!has_win(key.stage, key.counter, key.win)) { return false; }
                held++;
            }
        }
        return held == sponsor_slot_count_ + win_count_;
    }
    void clear() {
        for (auto &stage : sponsor_) {
            for (auto &slot : stage) { slot.store(0, std::memory_order_relaxed); }
        }
        for (auto &stage : wins_) {
            for (auto &counter : stage) {
                for (auto &win : counter) { win.store(0, std::memory_order_relaxed); }
            }
        }
    }

    std::array<std::array<std::atomic<unsigned char>, ids::sponsor_slots>, ids::stages> sponsor_{};
    std::array<std::array<std::array<std::atomic<unsigned char>, ids::wins_per_counter>,
                          ids::win_counters>,
               ids::stages>
        wins_{};
    std::atomic<bool> known_{false};
    /* Network thread only: how many of each the held list has. */
    unsigned sponsor_slot_count_ = 0;
    unsigned win_count_ = 0;
};

} // namespace career

#endif /* NFSU2_AP_CHECKS_SENT_H */
