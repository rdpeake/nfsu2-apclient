/*
 * location_checks.h - when each location check, and the goal, is sent
 * (location_checks.cpp), and the latches of what was sent.
 */
#ifndef NFSU2_AP_LOCATION_CHECKS_H
#define NFSU2_AP_LOCATION_CHECKS_H

#include "career/checks_sent.h"

namespace career {

/* What this connection has sent or the server lists, and what the room has. */
checks_sent &checks();
const room_locations &room();
/* launch::forget_connection's career part: the latches, the room and the items. */
void forget_connection();
/* Career checks queued this session, for the Details box. Any thread. */
int checks_queued();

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
