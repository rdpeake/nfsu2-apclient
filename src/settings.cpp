/*
 * settings.cpp - nfsu2_ap.ini's [ap] section; see settings.h.
 */
#include "settings.h"
#include "core/log.h"
#include "core/module.h"

#include <windows.h>

#include <array>

namespace {

constinit settings::ini_values g_ini;

/* A 0/1 key: any non-zero number is on. */
bool read_switch(const char *file, const char *key, bool fallback) {
    return GetPrivateProfileIntA("ap", key, fallback ? 1 : 0, file) != 0;
}

} // namespace

const settings::ini_values &settings::ini() { return g_ini; }

void settings::read_ini() {
    /* Keys this mod does not read: what they would name comes from the room's
     * slot data, so a value is reported and never used. */
    static constexpr std::array<const char *, 5> stale = {"seed", "globalb", "globalb_lzc",
                                                          "save_leaf", "timeout_ms"};
    const char *const file = core::module().ini_path;
    char value[8];

    if (GetFileAttributesA(file) == INVALID_FILE_ATTRIBUTES) {
        core::log("config: absent file={}", file);
        return;
    }
    settings::login &login = g_ini.saved_login;
    GetPrivateProfileStringA("ap", "host", "archipelago.gg:38281", login.host, sizeof login.host,
                             file);
    GetPrivateProfileStringA("ap", "slot", "", login.slot, sizeof login.slot, file);
    /* The password lives in memory only; a password key is reported, never used. */
    if (GetPrivateProfileStringA("ap", "password", "", value, sizeof value, file)) {
        core::log("config: ignored key=password");
    }
    g_ini.guest_tick = read_switch(file, "guest_tick", g_ini.guest_tick);
#ifdef NFSU2_AP_DIAG
    g_ini.perf_takeover = read_switch(file, "perf_takeover", g_ini.perf_takeover);
    g_ini.perf_probe = read_switch(file, "perf_probe", g_ini.perf_probe);
#endif
    g_ini.menu_popup = read_switch(file, "menu_popup", g_ini.menu_popup);
    g_ini.stage_finale_banner = read_switch(file, "stage_finale_banner", g_ini.stage_finale_banner);
    g_ini.race_name_banner = read_switch(file, "race_name_banner", g_ini.race_name_banner);
    for (const char *key : stale) {
        if (GetPrivateProfileStringA("ap", key, "", value, sizeof value, file)) {
            core::log("config: ignored key={}", key);
        }
    }

    core::log("config: read host={} slot={} stage_finale_banner={:d} race_name_banner={:d} "
              "menu_popup={:d}",
              login.host, login.slot, g_ini.stage_finale_banner, g_ini.race_name_banner,
              g_ini.menu_popup);
}
