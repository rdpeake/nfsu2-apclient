/*
 * perf_part_grant.h - which (car, part) pairs a performance-part grant adds.
 *
 * Grants are per garage SLOT: each slot has its own granted mask. A part
 * item that grants to every car (`perf_sanity: career`) sets its bit in every
 * slot's mask; a per-slot item (`per_car`) in that slot's mask only.
 *
 * The owned mask in each career car record (u32[4], one bit per catalogue id)
 * is OWNERSHIP: uninstalling a part in the garage clears installed[] and never
 * touches it. So a bit that is newly set in a car's owned mask is the one
 * moment a part arrives on that car, and the fit runs only for those bits:
 *
 *   - a part received from the room is new on every occupied car whose slot
 *     it is granted to, and is added to each of them, and to nothing else;
 *   - a car acquired into a slot (empty slot, or a trade-in that rebuilt the
 *     record) has no granted bits, so it receives every part granted to the
 *     slot once: the parts belong to the slot, not the car;
 *   - a part the player took off keeps its owned bit, so it is never fitted
 *     again;
 *   - an empty slot holds no granted bits, so a part granted to it waits for
 *     the car that next fills it.
 *
 * The frontend car instance mirrors the ACTIVE car, so it is fitted with
 * exactly what that car's record gained. When the active slot is unknown it
 * gets only what every occupied car gained in the same step - a part that
 * was on none of them before, which no removal can have touched.
 *
 * No platform headers, so the host tests can compile it.
 */
#ifndef NFSU2_AP_PERF_PART_GRANT_H
#define NFSU2_AP_PERF_PART_GRANT_H

#include <array>
#include <span>

namespace parts {

/* 128 owned bits, one per catalogue id. */
using part_mask = std::array<unsigned, 4>;

inline bool any_part(const part_mask &mask) { return (mask[0] | mask[1] | mask[2] | mask[3]) != 0; }

inline bool has_part(const part_mask &mask, unsigned part) {
    return part < 128u && ((mask[part >> 5] >> (part & 31)) & 1u);
}

inline void add_part(part_mask &mask, unsigned part) {
    if (part < 128u) { mask[part >> 5] |= 1u << (part & 31); }
}

/* What one grant step did. */
struct grant_outcome {
    bool any_added = false; /* some slot gained a bit */
    part_mask frontend{};   /* the bits to fit on the frontend instance */
};

/* One step over the garage slots (car.size() of them).
 *   granted     each slot's granted mask
 *   car         each slot's owned mask, updated in place
 *   occupied    each slot's hasCar
 *   active      the active slot, or -1 when unknown
 *   added       filled: the bits this step set in each slot's mask */
inline grant_outcome grant_step(std::span<const part_mask> granted, std::span<part_mask> car,
                                std::span<const unsigned char> occupied, int active,
                                std::span<part_mask> added) {
    part_mask common = {~0u, ~0u, ~0u, ~0u};
    grant_outcome outcome;
    int occupied_count = 0;
    for (std::size_t i = 0; i < car.size(); i++) {
        added[i] = {};
        if (!occupied[i]) {
            for (std::size_t k = 0; k < 4; k++) { car[i][k] &= ~granted[i][k]; }
            continue;
        }
        occupied_count++;
        for (std::size_t k = 0; k < 4; k++) {
            added[i][k] = granted[i][k] & ~car[i][k];
            car[i][k] |= granted[i][k];
            if (added[i][k]) { outcome.any_added = true; }
            common[k] &= added[i][k];
        }
    }
    if (active >= 0) {
        const auto slot = static_cast<std::size_t>(active);
        if (slot < car.size() && occupied[slot]) { outcome.frontend = added[slot]; }
    }
    else if (occupied_count) { outcome.frontend = common; }
    return outcome;
}

/* Whether a newly owned part `part` is fitted on a car that owns `owned`.
 * A part carries the list of catalogue ids its install clears
 * (Bin34A15_C+0x40, a negative one ends it). Parts arrive one item at a
 * time in any order, so a lower grade owned after a better one is left off:
 * the car keeps the best grade it owns.
 * VANILLA: unlock_order */
inline bool fit_ok(unsigned part, const part_mask &owned, std::span<const int> conflicts) {
    for (const int conflict : conflicts) {
        if (conflict < 0) { break; }
        if (static_cast<unsigned>(conflict) > part &&
            has_part(owned, static_cast<unsigned>(conflict))) {
            return false;
        }
    }
    return true;
}

} // namespace parts

#endif /* NFSU2_AP_PERF_PART_GRANT_H */
