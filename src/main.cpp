/*
 * main.cpp - DllMain. nfsu2_ap.asi is the Archipelago client for NFS
 * Underground 2, loaded into retail SPEED2.EXE by an ASI loader.
 *
 * The stages, in order, and where each lives:
 *   memory, log, fixed text: used everywhere             core/
 *   every address, id, wait and pace, with its unit      lookup/
 */
#include "core/log.h"
#include "core/module.h"

#include <windows.h>

/* The loader's entry point; <windows.h> does not declare it. */
BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved);

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_DETACH) {
        core::log_detach(reserved ? "process-exit" : "unload");
        return TRUE;
    }
    if (reason != DLL_PROCESS_ATTACH) { return TRUE; }

    DisableThreadLibraryCalls(inst);

    core::record_module(inst);
    core::start_log();

    core::log("");
    core::log("startup: loaded pid={} module=\"{}\"", GetCurrentProcessId(), core::module().file);
    return TRUE;
}
