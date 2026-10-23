/*
 * archipelago_ids.h - the fixed id blocks this client shares with the
 * apworld's ids.py, as offsets from item_base / location_base. Race ids are
 * not here: the .APUNLOCK names them (unlock_file.h). tests/ checks these
 * against vectors from ids.py. No Win32, host-tested.
 */
#ifndef NFSU2_AP_ARCHIPELAGO_IDS_H
#define NFSU2_AP_ARCHIPELAGO_IDS_H

#include <nfsu2.h>
#include <optional>

#include "network_thread.h"

namespace ids {

inline constexpr long long sponsor_location_block = 2000;
inline constexpr long long perf_part_location_block = 5000;
inline constexpr long long perf_part_car_location_block = 6000;
inline constexpr long long win_location_block = 8000;

inline constexpr long long perf_part_item_block = 7000;
inline constexpr long long perf_progressive_item_block = 7100;
inline constexpr long long perf_slot_item_block = 8000;
/* within a slot's hundred: 80 + category */
inline constexpr long long slot_progressive_within = 80;
inline constexpr long long cash_item = 9000;

inline constexpr int stages = 8;                  /* career stages */
inline constexpr unsigned sponsor_slots = 3u;     /* sponsor-race slots per stage */
inline constexpr unsigned win_counters = 2u;      /* regularWins, urlWins */
inline constexpr unsigned wins_per_counter = 35u; /* the larger counter's capacity */
inline constexpr unsigned catalogue_parts = 68u;  /* bin34A15_C catalogue ids 0..67 */
/* VANILLA: cars */
inline constexpr int car_slots = 5;
static_assert(stages == network::career_stages && stages == NFSU2_N_CAREER_STAGES);
static_assert(car_slots == NFSU2_N_CAREER_CAR_SLOTS);

/* ---- encoders: the offset from location_base / item_base ------------- */
constexpr long long sponsor_slot_location(unsigned stage, unsigned ordinal) {
    return sponsor_location_block + static_cast<long long>(stage) * 10 +
           static_cast<long long>(ordinal);
}

constexpr long long win_location(unsigned stage, unsigned counter, unsigned win) {
    return win_location_block + static_cast<long long>(stage) * 100 +
           static_cast<long long>(counter) * 50 + static_cast<long long>(win);
}

constexpr long long perf_part_location(unsigned part) {
    return perf_part_location_block + static_cast<long long>(part);
}

constexpr long long perf_part_car_location(unsigned slot, unsigned part) {
    return perf_part_car_location_block + static_cast<long long>(slot) * 100 +
           static_cast<long long>(part);
}

constexpr long long perf_part_item(unsigned part) {
    return perf_part_item_block + static_cast<long long>(part);
}

constexpr long long perf_progressive_item(unsigned category) {
    return perf_progressive_item_block + static_cast<long long>(category);
}

constexpr long long perf_part_slot_item(unsigned slot, unsigned part) {
    return perf_slot_item_block + static_cast<long long>(slot) * 100 + static_cast<long long>(part);
}

constexpr long long perf_progressive_slot_item(unsigned slot, unsigned category) {
    return perf_slot_item_block + static_cast<long long>(slot) * 100 + slot_progressive_within +
           static_cast<long long>(category);
}

/* ---- the performance-part item decoder --------------------------------
 * none: not a part item. bad: inside a part block's span but not a key of
 * it. */
enum class item_kind { none, part, progressive, bad };

struct item_key {
    item_kind kind = item_kind::none;
    std::optional<unsigned> slot; /* garage slot; none: every car */
    unsigned part = 0;            /* part: catalogue id */
    unsigned category = 0;        /* progressive: category */
};

constexpr item_key classify_item(long long offset) {
    item_key key;
    const long long parts = static_cast<long long>(catalogue_parts);
    if (offset >= perf_part_item_block && offset < perf_part_item_block + parts) {
        key.part = static_cast<unsigned>(offset - perf_part_item_block);
        key.kind = item_kind::part;
        return key;
    }
    if (offset >= perf_progressive_item_block && offset < perf_progressive_item_block + 100) {
        key.category = static_cast<unsigned>(offset - perf_progressive_item_block);
        key.kind = item_kind::progressive;
        return key;
    }
    if (offset >= perf_slot_item_block &&
        offset < perf_slot_item_block + static_cast<long long>(car_slots) * 100) {
        const long long within = (offset - perf_slot_item_block) % 100;
        if (within < parts) {
            key.slot = static_cast<unsigned>((offset - perf_slot_item_block) / 100);
            key.part = static_cast<unsigned>(within);
            key.kind = item_kind::part;
            return key;
        }
        if (within >= slot_progressive_within) {
            key.slot = static_cast<unsigned>((offset - perf_slot_item_block) / 100);
            key.category = static_cast<unsigned>(within - slot_progressive_within);
            key.kind = item_kind::progressive;
            return key;
        }
        key.kind = item_kind::bad;
        return key;
    }
    return key;
}

/* ---- the location decoder ---------------------------------------------
 * none: not a fixed block (a race location). bad: inside a block's span but
 * not a key of it. */
enum class location_kind { none, sponsor, win, perf, perf_car, bad };

struct location_key {
    location_kind kind = location_kind::none;
    unsigned stage = 0;   /* sponsor, win */
    unsigned ordinal = 0; /* sponsor: 0-based slot */
    unsigned counter = 0; /* win: 0 regular, 1 URL */
    unsigned win = 0;     /* win: 1-based win count */
    unsigned slot = 0;    /* perf_car: garage slot */
    unsigned part = 0;    /* perf, perf_car: catalogue id */
};

constexpr location_key classify_location(long long offset) {
    location_key key;
    const long long parts = static_cast<long long>(catalogue_parts);
    if (offset >= sponsor_location_block &&
        offset < sponsor_location_block + static_cast<long long>(stages) * 10) {
        const long long ordinal = (offset - sponsor_location_block) % 10;
        if (ordinal >= static_cast<long long>(sponsor_slots)) {
            key.kind = location_kind::bad;
            return key;
        }
        key.stage = static_cast<unsigned>((offset - sponsor_location_block) / 10);
        key.ordinal = static_cast<unsigned>(ordinal);
        key.kind = location_kind::sponsor;
        return key;
    }
    if (offset >= win_location_block &&
        offset < win_location_block + static_cast<long long>(stages) * 100) {
        const long long within_block = offset - win_location_block;
        const long long win = within_block % 50;
        if (win < 1 || win > static_cast<long long>(wins_per_counter)) {
            key.kind = location_kind::bad;
            return key;
        }
        key.stage = static_cast<unsigned>(within_block / 100);
        key.counter = static_cast<unsigned>((within_block % 100) / 50);
        key.win = static_cast<unsigned>(win);
        key.kind = location_kind::win;
        return key;
    }
    if (offset >= perf_part_location_block && offset < perf_part_location_block + parts) {
        key.part = static_cast<unsigned>(offset - perf_part_location_block);
        key.kind = location_kind::perf;
        return key;
    }
    if (offset >= perf_part_car_location_block &&
        offset < perf_part_car_location_block + static_cast<long long>(car_slots) * 100) {
        const long long within_block = offset - perf_part_car_location_block;
        if (within_block % 100 >= parts) {
            key.kind = location_kind::bad;
            return key;
        }
        key.slot = static_cast<unsigned>(within_block / 100);
        key.part = static_cast<unsigned>(within_block % 100);
        key.kind = location_kind::perf_car;
        return key;
    }
    return key;
}

} // namespace ids

#endif /* NFSU2_AP_ARCHIPELAGO_IDS_H */
