/*
 * trackers.h - the career state published to the room for trackers
 * (tracker_publish.cpp): read on the game thread, handed to the network
 * thread, which sets the stored keys and sends the bounces.
 */
#ifndef NFSU2_AP_TRACKERS_H
#define NFSU2_AP_TRACKERS_H

namespace trackers {

/* Reads the career and hands what changed to the network thread; the frame
 * hook calls it after each check poll. Game thread. */
void poll();

} // namespace trackers

#endif /* NFSU2_AP_TRACKERS_H */
