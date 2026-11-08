/*
 * main.cpp - DllMain. nfsu2_ap.asi is the Archipelago client for NFS
 * Underground 2, loaded into retail SPEED2.EXE by an ASI loader.
 *
 * The stages, in order, and where each lives:
 *   DllMain: read the ini, hook main(), open the window  main.cpp, settings.cpp
 *   hold main() until connected and the seed is on disk  launch/launch_gate.cpp,
 *                                                        launch/connect_window.cpp
 *   network thread: apclientpp, via network_thread.h     network_thread.cpp, launch/connection.cpp
 *   arm: seed files, unlock file, frame hook             launch/launch_gate.cpp (calls
 *                                                        frame_hook.cpp)
 *   every frame, on the game thread: owed work, in order frame_hook.cpp
 *   items: race unlocks, parts, Cash                     career/, parts/
 *   checks: races polled each timing::check_poll_ms; the career/location_checks.cpp
 *           network thread sends
 *   player sees and picks: banner notices, pin banners,  hud/
 *           the shared-pin chooser
 *   memory, log, fixed text: used everywhere             core/
 *   every address, id, wait and pace, with its unit      lookup/
 */
#include "settings.h"
#include "career/location_checks.h"
#include "launch/launch_gate.h"
#include "core/log.h"
#include "core/module.h"
#include "network_thread.h"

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
    career::forget_progression();

    core::log("");
    core::log("startup: loaded pid={} module=\"{}\" client={} id_scheme=v{}/{} slot_data=v{}",
              GetCurrentProcessId(), core::module().file,
              network::available() ? "present" : "absent", network::id_scheme_version,
              network::id_scheme_hash, network::slot_data_version);
    settings::read_ini();

    /* The gate must be in place before main() runs, and DllMain is the only
     * place where that is true. Everything that allocates, threads or blocks
     * happens off the loader lock. */
    if (!launch::install_gate()) {
        core::log("gate: ! not-installed");
        launch::warn_duplicate_client_later();
        return TRUE;
    }
    if (!launch::start_window()) {
        /* A window that never appears must not become a hold that never ends. */
        core::log("gate: ! no-dialog-thread");
    }
    return TRUE;
}
