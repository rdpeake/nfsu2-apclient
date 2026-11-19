/*
 * perf_shop.h - the performance shop's Archipelago state (perf_shop.cpp):
 * which parts the seed governs, what the room has granted, and the checks a
 * purchase sends. Game thread, except the counters and totals the window
 * reads.
 */
#ifndef NFSU2_AP_PERF_SHOP_H
#define NFSU2_AP_PERF_SHOP_H

#include "parts/purchase_checks.h"

#include <atomic>
#include <optional>
#include <span>

namespace parts {

/* VANILLA: cosmetics */
inline constexpr unsigned perf_categories = 9;

/* What a governed row (a part or a package) is in the shop, from AP state alone. */
enum class part_view {
    vanilla,  /* not a governed part: the game decides */
    for_sale, /* the check has not been sent: sold at the shipped price */
    bought,   /* sent, item in or not: greyed, not buyable */
    unkeyed   /* per_car and the active garage slot matches no career car */
};
struct part_in_shop {
    part_view view = part_view::vanilla;
    int slot = -1; /* the garage slot the check is keyed on, -1 for every car */
};

/* For the Details box, which prints every one: calls into each replaced
 * slot (_calls), calls where AP's answer replaced the game's (_answered),
 * purchases and deliberate refusals. Any thread. */
struct shop_counters {
    std::atomic<unsigned> member_paint_calls, action_calls, paint_calls, grey_calls;
    std::atomic<unsigned> package_action_calls, message_calls;
    std::atomic<unsigned> actions_answered, paints_answered, greys_answered;
    std::atomic<unsigned> package_actions_answered;
    std::atomic<unsigned> purchases, package_purchases, labelled, availability_narrowed;
    std::atomic<unsigned> refused_cash, refused_bought, refused_busy, unkeyed;
#ifdef NFSU2_AP_DIAG
    /* Calls into the vanilla transactions while in a career shop. */
    std::atomic<unsigned> vanilla_purchases, vanilla_package_purchases, vanilla_installs;
    std::atomic<unsigned> vanilla_group_installs, vanilla_owned_writes, vanilla_owned_violations;
#endif
};
shop_counters &counters();

/* A part of the real performance categories, so the apworld has its item; category 9 or a
 * part no group claims is the game's. */
bool governed(unsigned part);
/* The location offset a purchase of `part` is sent under: keyed on garage `slot` for a per_car
 * seed; none when that slot is no garage slot. */
std::optional<long long> check_offset(unsigned part, int slot);
/* Whether `part` is granted to garage `slot` (-1: by the every-car items alone); none when it
 * is not ours. */
std::optional<bool> part_received(unsigned part, int slot);
/* Parts the room's items grant now, and how many (part, slot) grants the
 * seed can make. Any thread. */
int granted_parts();
int grant_total();
/* The garage slot being driven, 0..4, or -1. */
int active_slot();
part_in_shop shop_view(unsigned part);
unsigned price(unsigned part);
/* The career's shop screen, not the garage's customise screen. */
bool in_career_shop();
/* A career shop, the takeover live and the map built: AP decides. The garage, quick race and
 * online are the shipped functions'. */
bool ap_governs_this_shop();
/* A purchase's checks, one per part bought at garage slot `slot`. `charged`
 * is what the purchase cost, for the log. */
purchase_checks queue_purchase_checks(std::span<const unsigned> bought_parts, int slot,
                                      int charged);
/* Once per frame: the part map, then the grants. */
void tick();

} // namespace parts

#endif /* NFSU2_AP_PERF_SHOP_H */
