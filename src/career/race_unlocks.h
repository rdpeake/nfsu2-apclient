/*
 * race_unlocks.h - how a seed gates races, and applying race items
 * (race_unlocks.cpp). Game thread, except where a function says otherwise.
 */
#ifndef NFSU2_AP_RACE_UNLOCKS_H
#define NFSU2_AP_RACE_UNLOCKS_H

namespace career {

/* `item` opens one of this seed's gated races. Any thread. */
bool is_race_item(long long item);
/* Gated races whose item has arrived. Any thread. */
int races_unlocked();
/* The layout pass gave race `race` a tier of the seed's. */
bool race_is_gated(unsigned race);
/* Received, its tier written by this client, and not won. */
bool race_granted(unsigned race);
/* Race items applied since the tables were bound. Any thread. */
int races_applied();
/* Why the offer rebuild cannot run now, or nullptr. Pure reads. */
const char *rebuild_blocked();

/* Once per frame: applies the received race items when owed
 * (frame_hook::work::race_items), a bounded number per frame. */
void apply_item_batch();
/* The career refresh owed after a batch, once the game allows it. */
void career_refresh_tick();

} // namespace career

#endif /* NFSU2_AP_RACE_UNLOCKS_H */
