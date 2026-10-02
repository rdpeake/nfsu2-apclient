/*
 * slot_data.h - the seed as the room's slot data states it, and the value
 * checks that accept or refuse it. No Win32, host-tested; launch::on_slot_data()
 * (connection.cpp) publishes the result.
 */
#ifndef NFSU2_AP_SLOT_DATA_H
#define NFSU2_AP_SLOT_DATA_H

#include "core/fixed_text.h"
#include "network_thread.h"

#include <array>
#include <expected>

namespace launch {

/* The seed, as the room's slot data states it. */
struct seed_settings {
    int park_tier = 0;       /* the tier a gated race waits at for its item */
    int required_stages = 0; /* 0 = no goal is ever sent */
    std::array<int, network::career_stages> stage_goal_race{};
    core::fixed_text<32> race_order;
    core::fixed_text<64> hash;
    long long item_base = 0;
    long long location_base = 0;
    unsigned content_crc = 0;
    core::fixed_text<32> perf_sanity;
    bool perf_on = false;      /* the shop's parts are checks and items */
    bool perf_per_car = false; /* perf_sanity == "per_car" */
    bool perf_progressive = false;
    int cash_amount = 0;               /* per Cash item; 0 = no grants */
    bool stage_exit_auto_send = false; /* stage_exit_checks: auto_send, else missable */
    bool operator==(const seed_settings &) const = default;
};

/* none -> slot data ok -> verified | refused, again from "slot data ok" on
 * every new slot data. The gate releases on "slot data ok"; the layout pass
 * (race_unlocks.cpp) compares the content CRC once the engine has bound the
 * tables, and checks wait for "verified". */
enum class seed_acceptance { none, slot_data_ok, verified, refused };

/* The acceptance after the layout pass's verdict: no slot data and a refusal
 * both stay as they are. */
seed_acceptance acceptance_after_verdict(seed_acceptance acceptance, seed_acceptance verdict);

/* A refusal's reason, in words a player can act on. */
using refusal_text = core::fixed_text<400>;

/* The seed `slot_data` describes, or the reason a value is refused. An
 * out-of-range required_stages or cash_item_amount is not a refusal: it
 * becomes 0, which the caller logs. The files the seed names are checked by
 * launch::name_seed_files(), not here. */
std::expected<seed_settings, refusal_text> seed_from_slot_data(const network::slot_data &slot_data);

} // namespace launch

#endif /* NFSU2_AP_SLOT_DATA_H */
