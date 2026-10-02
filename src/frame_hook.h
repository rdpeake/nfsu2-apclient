/*
 * frame_hook.h - the per-frame hook on the game thread (frame_hook.cpp), and
 * the state the guest-tick exports report.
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
