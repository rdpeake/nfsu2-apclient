/*
 * perf_shop.h - the performance shop's Archipelago state (perf_shop.cpp):
 * which parts the seed governs and what the room has granted. Game thread,
 * except the totals the window reads.
 */
#ifndef NFSU2_AP_PERF_SHOP_H
#define NFSU2_AP_PERF_SHOP_H

namespace parts {

/* VANILLA: cosmetics */
inline constexpr unsigned perf_categories = 9;

/* A part of the real performance categories, so the apworld has its item; category 9 or a
 * part no group claims is the game's. */
bool governed(unsigned part);
/* Parts the room's items grant now, and how many (part, slot) grants the
 * seed can make. Any thread. */
int granted_parts();
int grant_total();
/* The garage slot being driven, 0..4, or -1. */
int active_slot();
/* Once per frame: the part map, then the grants. */
void tick();

} // namespace parts

#endif /* NFSU2_AP_PERF_SHOP_H */
