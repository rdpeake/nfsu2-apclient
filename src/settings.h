/*
 * settings.h - nfsu2_ap.ini's [ap] section (settings.cpp). Read once by
 * DllMain before any other thread exists; read-only after that, from any
 * thread. The window saves the host and slot back to the file, not here; the
 * password is never read from it or written to it.
 */
#ifndef NFSU2_AP_SETTINGS_H
#define NFSU2_AP_SETTINGS_H

namespace settings {

/* The room and slot a connection logs in with, as the file keeps them. */
struct login {
    char host[160] = {};
    char slot[64] = {};
};

struct ini_values {
    login saved_login;               /* what the window's fields start with */
    bool guest_tick = true;          /* a guest may register for the frame hook */
    bool menu_popup = false;         /* notices outside free roam go to a menu dialog */
    bool stage_finale_banner = true; /* the stage finale's pin banner */
    bool race_name_banner = true;    /* a shared pin's race-name banner */
#ifdef NFSU2_AP_DIAG
    bool perf_takeover = true;
    bool perf_probe = true;
#endif
};

/* DllMain, once. */
void read_ini();
const ini_values &ini();

} // namespace settings

#endif /* NFSU2_AP_SETTINGS_H */
