/*
 * frame_hook.cpp - the per-frame hook, where every game-memory write after
 * the release happens, the work owed to it, and the guest-tick exports.
 *
 * A pre-hook at game::frame_hook_site (`mov eax, ds:[D3D9 device]`): once per
 * frame before Present, on the thread that owns every career structure.
 *
 * The guest-tick exports are declared, with their contract, in frame_hook.h.
 */
#include "frame_hook.h"
#include "settings.h"
#include "parts/perf_shop.h"
#include "career/location_checks.h"
#include "career/race_unlocks.h"
#include "career/races.h"
#include "career/received_items.h"
#include "launch/connection.h"
#include "trackers/trackers.h"
#include "lookup/game_addresses.h"
#include "lookup/timing.h"
#include "hud/hud.h"
#include "core/log.h"
#include "core/game_memory.h"

#include <windows.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <utility>

namespace frame_hook {

using core::log;

namespace {

/* part_grants and stage_rebaseline start raised (frame_hook.h). */
constexpr bool starts_raised(work owed) {
    switch (owed) {
        case work::part_grants:
        case work::stage_rebaseline:
            return true;
        case work::layout:
        case work::race_items:
        case work::stage_goals:
        case work::career_refresh:
        case work::cash:
            return false;
    }
    return false;
}

constexpr std::size_t work_kinds = std::to_underlying(work::cash) + 1;
using owed_flags = std::array<std::atomic<bool>, work_kinds>;

template <std::size_t... Index> constexpr owed_flags owed_at_start(std::index_sequence<Index...>) {
    return {std::atomic<bool>(starts_raised(static_cast<work>(Index)))...};
}

/* The value nfsu2_ap_frame_hook_state() returns. */
enum class site_state : int { undecided = 0, ours = 1, released = 2 };
using guest_tick = void (*)(void);

/* The hook and what it reports. The gate installs it and decides the site's
 * state on the game thread; the frame and the unlock-all guard are the game
 * thread's; a guest registers from any thread; any thread owes work. */
struct frame_hook_record {
    bool installed = false;
    std::atomic<site_state> site{site_state::undecided};
    std::atomic<unsigned> ticks{0};
    std::atomic<guest_tick> guest{nullptr};
    bool guest_running = false; /* a guest that pumps messages cannot re-enter */
    std::atomic<unsigned> guest_calls{0};
    owed_flags owed = owed_at_start(std::make_index_sequence<work_kinds>{});
    unsigned unlock_all_cleared = 0;
    unsigned unlock_all_told_tick = 0;
    ready level = ready::nothing;
};
constinit frame_hook_record g_hook;

std::atomic<bool> &owed_flag(work owed) { return g_hook.owed[std::to_underlying(owed)]; }

/* game::unlock_all_things lists every performance part and level in a career shop (the game's
 * predicates test it before our detours' narrowed mask), every visual part in shops and garage
 * storage (which then sells them), the lot's two region cars, and Quick Race's tracks and cars.
 * Held at 0 (ExtraOptions: UnlockAllThings, F5); told at most every timing::unlock_all_tell_ms. */
void unlock_all_guard() {
    if (core::read_u8(game::unlock_all_things) <= 0) { return; }
    if (!core::write_u8("UnlockAllThings", game::unlock_all_things, 0,
                        core::write_log::failures_only)) {
        return;
    }

    g_hook.unlock_all_cleared++;
    const unsigned now = GetTickCount();
    if (g_hook.unlock_all_told_tick &&
        now - g_hook.unlock_all_told_tick < timing::unlock_all_tell_ms) {
        return;
    }
    g_hook.unlock_all_told_tick = now;
    log("unlock-all: cleared at=0x{:08X} count={}", game::unlock_all_things,
        g_hook.unlock_all_cleared);
    hud::announce("UnlockAllThings is switched off while Archipelago runs");
}

/* The highest level this frame has reached (frame_hook.h). */
ready decide_level() {
    if (!career::race_table_readable()) { return ready::nothing; }
    if (!launch::seed_reached(launch::seed_level::named)) { return ready::races_bound; }
    if (!launch::seed_reached(launch::seed_level::verified)) { return ready::seed_named; }
    if (!career::career_loaded()) { return ready::seed_verified; }
    if (!career::stage_settled()) { return ready::career_loaded; }
    return ready::stage_settled;
}

/* Every per-frame step. Two orders matter: the layout pass
 * (career::race_table_tick) runs before anything that reads a race's tier or
 * item, and the check poll runs after the steps that rebuild what it reads. */
void frame_tick_work() {
    g_hook.ticks++;
    unlock_all_guard();
    hud::notice_tick();
    career::race_table_tick();
    g_hook.level = decide_level();

    hud::pin_chooser_tick();
    hud::menu_dialog_tick();
    /* Not gated: the part tables are parsed with the global bundle long
     * before any career, and a part grant must land on a car the frame after
     * a trade-in wiped it. It validates its own reads. */
    parts::tick();
    career::apply_stage_goals();
    career::apply_item_batch();
    career::cash_grant_tick();
    if (career::check_poll_tick()) {
        g_hook.level = decide_level();
        trackers::poll();
    }
    career::career_refresh_tick();
}

__attribute__((force_align_arg_pointer)) void __cdecl frame_tick() {
    if (g_hook.ticks == 0) { log("frame: first-tick thread={}", GetCurrentThreadId()); }
    frame_tick_work();

    /* After our own work, so a guest that hangs or faults cannot cost this
     * frame's grants. Not re-entrant: the guest may pump messages. */
    const guest_tick guest = g_hook.guest;
    if (guest && !g_hook.guest_running) {
        g_hook.guest_running = true;
        g_hook.guest_calls++;
        guest();
        g_hook.guest_running = false;
    }
}

} // namespace
} // namespace frame_hook

bool frame_hook::install() {
    static constexpr std::array<unsigned char, 5> want = {
        0xA1,
        static_cast<unsigned char>(game::d3d9_device),
        static_cast<unsigned char>(game::d3d9_device >> 8),
        static_cast<unsigned char>(game::d3d9_device >> 16),
        static_cast<unsigned char>(game::d3d9_device >> 24),
    };
    if (!g_hook.installed) {
        g_hook.installed = core::install_prehook("framehook", game::frame_hook_site, want.data(), 5,
                                                 reinterpret_cast<void *>(frame_tick), true);
    }
    if (g_hook.installed) { g_hook.site = site_state::ours; }
    return g_hook.installed;
}

void frame_hook::release_site(std::string_view why) {
    site_state undecided = site_state::undecided;
    if (!g_hook.site.compare_exchange_strong(undecided, site_state::released)) { return; }
    if (g_hook.guest.load()) {
        log("guest: released site=0x{:08X} why={}", game::frame_hook_site, why);
    }
}

unsigned frame_hook::ticks() { return g_hook.ticks; }

void frame_hook::owe(work owed) { owed_flag(owed).store(true, std::memory_order_release); }

bool frame_hook::owes(work owed) { return owed_flag(owed).load(std::memory_order_relaxed); }

bool frame_hook::reached(ready level) { return g_hook.level >= level; }

bool frame_hook::take(work owed) {
    std::atomic<bool> &flag = owed_flag(owed);
    return flag.load(std::memory_order_relaxed) && flag.exchange(false, std::memory_order_acq_rel);
}

namespace frame_hook {

extern "C" __declspec(dllexport) int nfsu2_ap_frame_hook_state() {
    return std::to_underlying(g_hook.site.load());
}

extern "C" __declspec(dllexport) int __cdecl nfsu2_ap_status_text(char *last_event, int last_size,
                                                                  char *detail, int detail_size) {
    const launch::status_texts texts = launch::status_text();
    if (last_event && last_size > 0) { lstrcpynA(last_event, texts.last_event.c_str(), last_size); }
    if (detail && detail_size > 0) { lstrcpynA(detail, texts.detail.c_str(), detail_size); }
    return std::to_underlying(texts.status);
}

extern "C" __declspec(dllexport) int nfsu2_ap_register_guest_tick(void (*fn)(void)) {
    const unsigned at = core::address_of(reinterpret_cast<const void *>(fn));

    if (!settings::ini().guest_tick) {
        core::log("guest: ! refused why=guest_tick-off");
        return 0;
    }
    if (!fn) {
        g_hook.guest = nullptr;
        core::log("guest: deregistered calls={}", g_hook.guest_calls.load());
        return 1;
    }
    /* Code of a module loaded now: not a stale pointer or a data address. */
    const core::code_module module = core::code_module_at(reinterpret_cast<const void *>(fn));
    if (!module.handle) {
        core::log("guest: ! refused at=0x{:08X} why=not-code", at);
        return 0;
    }
    guest_tick none = nullptr;
    if (!g_hook.guest.compare_exchange_strong(none, fn)) {
        core::log("guest: ! refused at=0x{:08X} why=already-registered", at);
        return 0;
    }
    core::log("guest: registered at=0x{:08X} module=\"{}\"", at, module.file);
    return 1;
}

} // namespace frame_hook
