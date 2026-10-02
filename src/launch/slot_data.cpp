/*
 * slot_data.cpp - the slot data's value checks; see slot_data.h.
 */
#include "launch/slot_data.h"
#include "career/race_layout.h"

#include <string_view>

std::expected<launch::seed_settings, launch::refusal_text>
launch::seed_from_slot_data(const network::slot_data &slot_data) {
    refusal_text why;
    if (slot_data.version != network::slot_data_version) {
        const bool older = slot_data.version < network::slot_data_version;
        why.append("Slot data version {} is {} the mod's {}, {}.", slot_data.version,
                   older ? "older than" : "newer than", network::slot_data_version,
                   older ? "regenerate the seed" : "update nfsu2_ap.asi");
        return std::unexpected(why);
    }
    if (slot_data.park_tier < 0 || slot_data.park_tier > 9) {
        why.append("park_tier {} is outside 0..9.", slot_data.park_tier);
        return std::unexpected(why);
    }
    /* A zero base would send every check to a location id equal to an
     * offset. */
    if (slot_data.location_base <= 0 || slot_data.item_base <= 0) {
        why.append("The slot data has a non-positive item_base or location_base.");
        return std::unexpected(why);
    }
    /* Both shop location blocks exist, so an unknown value is refused rather
     * than guessed. */
    if (!slot_data.perf_sanity) {
        why.append(
            "The slot data has no perf_sanity, was the seed made with the matching apworld?");
        return std::unexpected(why);
    }
    seed_settings next;
    next.perf_sanity.append("{}", *slot_data.perf_sanity);
    if (next.perf_sanity.view() == "career") { next.perf_on = true; }
    else if (next.perf_sanity.view() == "per_car") {
        next.perf_on = true;
        next.perf_per_car = true;
    }
    else if (next.perf_sanity.view() != "off") {
        why.append("perf_sanity \"{}\" is unknown to this client, update nfsu2_ap.asi.",
                   next.perf_sanity.view());
        return std::unexpected(why);
    }

    next.park_tier = slot_data.park_tier;
    next.content_crc = slot_data.content_crc;
    next.location_base = slot_data.location_base;
    next.item_base = slot_data.item_base;
    next.perf_progressive = slot_data.perf_progressive != 0;
    next.race_order.append("{}", slot_data.race_order);
    next.hash.append("{}", slot_data.seed_hash);
    for (std::size_t stage = 0; stage < next.stage_goal_race.size(); stage++) {
        next.stage_goal_race[stage] = stage < slot_data.goals.size() ? slot_data.goals[stage] : -1;
    }

    /* "auto_send" is on; anything else is off (connection.cpp logs an unknown value). */
    next.stage_exit_auto_send = slot_data.stage_exit_checks == "auto_send";

    next.required_stages = slot_data.required_stages;
    if (next.required_stages < 1 || next.required_stages > career::playable_stages) {
        next.required_stages = 0;
    }

    /* 0 means a Cash item grants nothing, which is logged. */
    next.cash_amount = slot_data.cash_item_amount;
    if (next.cash_amount < 0 || next.cash_amount > 1000000) { next.cash_amount = 0; }
    return next;
}

launch::seed_acceptance launch::acceptance_after_verdict(seed_acceptance acceptance,
                                                         seed_acceptance verdict) {
    if (acceptance == seed_acceptance::none || acceptance == seed_acceptance::refused) {
        return acceptance;
    }
    return verdict;
}
