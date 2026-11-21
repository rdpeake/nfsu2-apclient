/*
 * module.h - this .asi as it was loaded: its version, its handle, its file,
 * and the paths beside it. Recorded once by DllMain before any other thread
 * exists; read-only after that, from any thread.
 */
#ifndef NFSU2_AP_CORE_MODULE_H
#define NFSU2_AP_CORE_MODULE_H

#include <windows.h>

namespace core {

/* This client's release, as its tag names it (v0.1.0). */
inline constexpr char client_version[] = "0.1.0";

struct module_identity {
    HMODULE handle;
    DWORD load_tick;            /* GetTickCount() at DLL_PROCESS_ATTACH */
    char file[MAX_PATH];        /* the .asi itself; empty if Windows would not say */
    char folder[MAX_PATH];      /* the folder holding it, no trailing backslash */
    char game_folder[MAX_PATH]; /* the folder holding the game's executable; empty if unknown */
    char ini_path[MAX_PATH];    /* <folder>\nfsu2_ap.ini */
    char log_path[MAX_PATH];    /* <folder>\nfsu2_ap.log */
};

/* DllMain's first step. */
void record_module(HINSTANCE module);
const module_identity &module();

} // namespace core

#endif /* NFSU2_AP_CORE_MODULE_H */
