/*
 * pending_part_checks.h - the performance-part checks queued but not yet
 * confirmed by the server, kept in a file of the client's own in the seed's
 * save folder (pending_part_checks.cpp). Host-tested.
 *
 * A part check is added when it is queued and removed when the server's
 * checked list has it; what is left is queued again on the next connect, and
 * the shop shows it as bought, so a purchase survives a crash or a quit
 * before the server heard of it. The file is
 * <save root>\<save_leaf>\Archipelago pending checks.txt, one location id per
 * line, replaced whole (written beside it, then moved over it). The game's
 * save is never touched. Threads: the game thread adds and reads, the
 * network thread confirms and copies; one lock.
 */
#ifndef NFSU2_AP_PENDING_PART_CHECKS_H
#define NFSU2_AP_PENDING_PART_CHECKS_H

#include "core/exclusive_lock.h"
#include "core/fixed_text.h"
#include "lookup/archipelago_ids.h"
#include "network_thread.h"

#include <array>
#include <cstddef>
#include <span>
#include <string_view>

namespace career {

class pending_part_checks {
public:
    /* Every part check a seed can have: one per part per garage slot. */
    static constexpr std::size_t capacity =
        ids::catalogue_parts * static_cast<std::size_t>(ids::car_slots);
    static_assert(capacity == pending_part_locations_max);
    static constexpr std::string_view file_name = "Archipelago pending checks.txt";

    constexpr pending_part_checks() = default;
    pending_part_checks(const pending_part_checks &) = delete;
    pending_part_checks &operator=(const pending_part_checks &) = delete;

    /* Reads the file in `seed_folder` and keeps it there from now on; what
     * was added before is kept too. How many the file held. */
    std::size_t load(std::string_view seed_folder);
    /* Holds each of `locations` not yet held, and saves. False when one did
     * not fit (the rest are held). */
    bool add(std::span<const long long> locations);
    /* Drops each of `checked` that is held, and saves when one was. How many. */
    std::size_t confirm(std::span<const long long> checked);
    bool contains(long long location) const;
    /* The held locations into `out`, as many as fit; how many. */
    std::size_t copy(std::span<long long> out) const;

private:
    using path_text = core::fixed_text<MAX_PATH>;
    /* Under the lock: the file replaced by the held set. */
    bool save();
    bool holds(long long location) const;

    mutable core::exclusive_lock lock_;
    std::array<long long, capacity> locations_{};
    std::size_t count_ = 0;
    path_text file_; /* empty until load(): nothing is saved */
};

/* This seed's pending part checks. */
pending_part_checks &pending_checks();

} // namespace career

#endif /* NFSU2_AP_PENDING_PART_CHECKS_H */
