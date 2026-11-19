/*
 * frame_hook.h - the per-frame hook on the game thread (frame_hook.cpp), the
 * work owed to it, and the state the guest-tick exports report.
 */
#ifndef NFSU2_AP_FRAME_HOOK_H
#define NFSU2_AP_FRAME_HOOK_H

#include <string_view>

namespace frame_hook {

/* Installs the hook; a guest is then told the site is ours. Launch gate. */
bool install();
/* The hook will never be installed: a guest is told the site is free. No
 * effect once installed or released. */
void release_site(std::string_view why);
/* Frames the hook has run. Any thread. */
unsigned ticks();

/* Work owed to the game thread. Any thread raises a flag; only the step that
 * serves it lowers it, by take() BEFORE the work, so a raise during the work
 * is kept; a step that cannot finish raises it again.
 *   work              raised by                           served by
 *   layout            slot data                           career::race_table_tick
 *   race_items        slot data, items, career reload     career::apply_item_batch
 *   stage_goals       slot data, career reload            career::apply_stage_goals
 *   career_refresh    career::apply_item_batch            career::career_refresh_tick
 *   part_grants       items, the part map built           parts::tick
 *   stage_rebaseline  career reload, a profile load seen  career::check_poll_tick
 *   cash              slot data, items                    career::cash_grant_tick (recounts Cash)
 * part_grants is a flag, not a length: a reconnect replaces the item list,
 * and a replay of the same length must still rebuild. stage_rebaseline: the
 * next currentStage read is a load, not an advance, so the stage-exit sweep
 * starts over from it. part_grants and stage_rebaseline start raised. */
enum class work : unsigned {
    layout,
    race_items,
    stage_goals,
    career_refresh,
    part_grants,
    stage_rebaseline,
    cash
};
void owe(work owed);
bool owes(work owed);
/* Lowers the flag; true when it was raised. An idle frame takes no lock. */
bool take(work owed);

/* What a frame's steps may rely on, decided after the race table's tick and again after the check
 * poll (the step that settles the career's stage); each level implies the ones before it.
 *   races_bound    the engine has bound the career race table and it is readable
 *   seed_named     ...and this connection's slot data passed (launch::seed_level::named)
 *   seed_verified  ...and the layout pass matched the files to the room's seed: race items
 *                  apply, checks queue
 *   career_loaded  ...and a profile's career is in place (its progression log has entries)
 *   stage_settled  ...and the career's stage has held since the load: Cash is paid, trackers
 *                  publish */
enum class ready { nothing, races_bound, seed_named, seed_verified, career_loaded, stage_settled };
/* This frame has reached `level`. Game thread. */
bool reached(ready level);

/* ---- the guest tick (a stable exported interface) ------------------------
 * The site holds one mod's hook; this mod owns it and lends it to one guest.
 * Registering is not ticking: the hook goes in only when the gate arms the
 * seed, which can refuse, so a guest polls the state. A fault in the guest
 * kills the game and cannot be caught; re-entry is refused. */
extern "C" {
/* AP_FRAME_UNDECIDED (0): the launch gate has not decided yet, wait;
 * AP_FRAME_OURS (1): this mod hooks the site and calls the guest;
 * AP_FRAME_RELEASED (2): this mod will not hook, the site is free. */
__declspec(dllexport) int nfsu2_ap_frame_hook_state();
/* `fn` is called every frame AFTER this mod's work; nullptr deregisters. 0
 * if [ap] guest_tick=0, `fn` is not code in a loaded module, or a guest is
 * already registered. */
__declspec(dllexport) int nfsu2_ap_register_guest_tick(void (*fn)(void));
/* The connection window's last event and detail, cut to the sizes given;
 * returns the status (network::status, network_thread.h). */
__declspec(dllexport) int __cdecl nfsu2_ap_status_text(char *last_event, int last_size,
                                                       char *detail, int detail_size);
}

} // namespace frame_hook

#endif /* NFSU2_AP_FRAME_HOOK_H */
