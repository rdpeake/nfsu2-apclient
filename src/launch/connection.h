/*
 * connection.h - the game side's record of the connection network_thread.cpp
 * reports: its status and texts, the seed from the room's slot data and how
 * far it is accepted. Any thread may read it.
 */
#ifndef NFSU2_AP_CONNECTION_H
#define NFSU2_AP_CONNECTION_H

#include "core/fixed_text.h"
#include "launch/slot_data.h"
#include "network_thread.h"

#include <string_view>

namespace launch {

/* As last reported (launch::on_status). */
network::status status();
std::string_view status_name(network::status status);
/* Reconnect attempts since the last connect. */
int retry_count();

/* The window's "last event" line. */
void set_last_event(std::string_view text);
struct status_texts {
    network::status status = network::status::idle;
    core::fixed_text<160> last_event;
    core::fixed_text<400> detail;
};
/* The status with its texts, copied whole: three threads write them. */
status_texts status_text();

/* Connect, with the client stopped: a new Connect may name another room or
 * slot, so nothing the previous connection delivered survives it. */
void forget_connection();

/* The seed this connection's slot data named. Rewritten only while no frame
 * reads it (see launch::on_slot_data). */
const seed_settings &seed();
/* The layout pass's verdict, verified or refused (with the status saying why). */
void seed_layout_verdict(seed_acceptance verdict, std::string_view why);

} // namespace launch

#endif /* NFSU2_AP_CONNECTION_H */
