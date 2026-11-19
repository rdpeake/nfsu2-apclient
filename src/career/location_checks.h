/*
 * location_checks.h - when each location check, and the goal, is sent
 * (location_checks.cpp), and the latches of what was sent.
 */
#ifndef NFSU2_AP_LOCATION_CHECKS_H
#define NFSU2_AP_LOCATION_CHECKS_H

#include "career/checks_sent.h"

#include <string_view>

namespace career {

/* What this connection has sent or the server lists, and what the room has. */
checks_sent &checks();
const room_locations &room();
/* launch::forget_connection's career part: the latches, the room and the items. */
void forget_connection();
/* Career checks queued this session, for the Details box. Any thread. */
int checks_queued();
/* Reads this seed's pending part checks (pending_part_checks.h) from
 * `seed_folder`, drops the ones the server has listed and queues the rest.
 * Launch gate, before release. */
void resume_pending_part_checks(std::string_view seed_folder);

/* `hash` is already filed in stage `stage`'s counter (0 regularWins, 1
 * urlWins); false until the frame reaches frame_hook::ready::career_loaded. */
bool win_filed(unsigned stage, unsigned counter, unsigned hash);
/* The checks still open at stage `stage`, for the finale banner: gated
 * races at that tier with a location, unsent, `excluded` aside (and of
 * those, how many still wait for their item); plus the room's unsent sponsor
 * slots and win counts there. */
struct checks_left {
    int races = 0;
    int locked = 0;
    int sponsor_slots = 0;
    int wins = 0;
};
checks_left checks_left_at_stage(unsigned stage, unsigned excluded);
/* A career is loaded and its stage has held since the load; read by the
 * frame's readiness (frame_hook::ready::stage_settled). */
bool stage_settled();
/* Forgets where each race's progression entry was: a new table or seed. */
void forget_progression();
/* The check poll; the frame hook calls it every frame, it runs every
 * timing::check_poll_ms and returns true when it ran. */
bool check_poll_tick();

} // namespace career

#endif /* NFSU2_AP_LOCATION_CHECKS_H */
