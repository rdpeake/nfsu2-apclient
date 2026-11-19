/*
 * perf_shop_hooks.cpp - installing and removing the performance shop's hooks.
 *
 * Release build: the eight vtable slots of perf_shop_screens.cpp and two
 * availability detours, all or nothing: the player cannot see which half of
 * a half-taken shop is ours.
 *
 * Diagnostic build (NFSU2_AP_DIAG, ./build_ap.sh --diag) adds:
 *   [ap] perf_probe=1    five observer detours on the vanilla transactions
 *                        the takeover makes unreachable, counting calls
 *                        made in a career shop (the status window shows
 *                        them; for governed parts they stay 0);
 *   [ap] perf_takeover=0 leaves the shop vanilla: no check can be sent and
 *                        a purchase grants the part.
 */
#include "parts/perf_shop_hooks.h"
#include "parts/perf_shop.h"
#include "parts/perf_shop_screens.h"
#include "settings.h"
#include "launch/connection.h"
#include "core/path_names.h"
#include "core/fixed_text.h"
#include "core/game_memory.h"
#include "core/log.h"
#include "lookup/game_addresses.h"

#include <windows.h>

#include <array>
#include <atomic>
#include <optional>

namespace parts {

using core::detour;
using core::fixed_text;
using core::log;
using core::peek_u32;
using core::write_u32;
namespace fn = game::fn;

namespace {

/* ---- availability: the seed's unlock rule, not "you already own it" ------
 * The shop passes mask 6 (NFSU2_FN_GAME_MODE_MASK), and both predicates read bit 2 as
 * ownership: the part predicate "owned on the active car", the group
 * predicate "any member owned". In the shipped game owning implies the unlock
 * condition was met; here the item grants what the shop has not unlocked, and
 * one granted part would open its whole group. So in a career shop, for a
 * governed part or a performance group, bit 2 is cleared and the answer is
 * bit 4 alone - the upgrade condition (NFSU2_FN_UPGRADE_AVAILABLE) over the seed-rewritten
 * career tables. The original always runs, with the narrower question:
 * game::fn::part_available and game::fn::group_available. */
using availability = int __cdecl(unsigned mask, unsigned a, unsigned b);

/* The shipped functions the detours fall through to. */
struct detour_originals {
    availability *part_available = nullptr;
    availability *group_available = nullptr;
#ifdef NFSU2_AP_DIAG
    using this_with_one = void __attribute__((fastcall)) (unsigned self, unsigned edx, unsigned a);
    using this_with_two = void
        __attribute__((fastcall)) (unsigned self, unsigned edx, unsigned a, unsigned b);
    this_with_one *buy_part = nullptr;
    this_with_one *buy_package = nullptr;
    this_with_two *install_part = nullptr;
    this_with_two *install_group = nullptr;
    this_with_two *set_part_owned = nullptr;
#endif
};
constinit detour_originals g_original;

/* VANILLA: unlock_order */
__attribute__((force_align_arg_pointer)) int __cdecl avail_part_detour(unsigned mask, unsigned part,
                                                                       unsigned player) {
    if ((mask & 2u) && ap_governs_this_shop() && governed(part)) {
        mask &= ~2u;
        counters().availability_narrowed++;
    }
    return g_original.part_available(mask, part, player);
}

__attribute__((force_align_arg_pointer)) int __cdecl avail_group_detour(unsigned mask,
                                                                        unsigned category,
                                                                        unsigned level) {
    if ((mask & 2u) && category < perf_categories && ap_governs_this_shop()) {
        mask &= ~2u;
        counters().availability_narrowed++;
    }
    return g_original.group_available(mask, category, level);
}

/* The bytes each detour site must hold. Each run is whole instructions, at
 * least 5 bytes, and nothing in the function jumps into its middle. */
constexpr std::array<unsigned char, 5> want_part_available = {0x53, /* push ebx */
                                                              0x8B, 0x5C, 0x24,
                                                              0x08}; /* mov  ebx,[esp+8] */
constexpr std::array<unsigned char, 6> want_group_available = {
    0x51,                          /* push ecx */
    0xA0, 0x64, 0x84, 0x83, 0x00}; /* mov  al,[0x00838464] */

#ifdef NFSU2_AP_DIAG

/* ---- the probes: the vanilla transactions, observed and never changed ----
 * Each calls the original first and unconditionally. */
__attribute__((force_align_arg_pointer)) void __attribute__((fastcall))
probe_buy_part(unsigned self, unsigned edx, unsigned item) {
    if (in_career_shop()) {
        counters().vanilla_purchases++;
        log("perf: probe-buy at=0x{:08X} part={}", fn::buy_part,
            core::pointer_ok(item) ? core::read_u32(item) : 0xFFFFFFFFu);
    }
    g_original.buy_part(self, edx, item);
}

__attribute__((force_align_arg_pointer)) void __attribute__((fastcall))
probe_buy_package(unsigned self, unsigned edx, unsigned group) {
    if (in_career_shop()) {
        counters().vanilla_package_purchases++;
        log("perf: probe-buy-package at=0x{:08X}", fn::buy_package);
    }
    g_original.buy_package(self, edx, group);
}

__attribute__((force_align_arg_pointer)) void __attribute__((fastcall))
probe_install_one(unsigned self, unsigned edx, unsigned record, unsigned car) {
    /* car != 0 is a preview on a scratch instance, every cursor move. */
    if (!car && in_career_shop()) { counters().vanilla_installs++; }
    g_original.install_part(self, edx, record, car);
}

__attribute__((force_align_arg_pointer)) void __attribute__((fastcall))
probe_install_group(unsigned self, unsigned edx, unsigned group, unsigned car) {
    if (!car && in_career_shop()) { counters().vanilla_group_installs++; }
    g_original.install_group(self, edx, group, car);
}

/* thiscall(CarParts *, part, token), ret 8 - the game's owned-bit writer. */
__attribute__((force_align_arg_pointer)) void __attribute__((fastcall))
probe_set_owned(unsigned self, unsigned edx, unsigned part, unsigned token) {
    if (in_career_shop()) {
        counters().vanilla_owned_writes++;
        const int slot = active_slot();
        const std::optional<bool> received = part_received(part, slot);
        if (launch::seed().perf_on && received && !*received) {
            counters().vanilla_owned_violations++;
            log("perf: ! violation part={} slot={} why=owned-unsent", part, slot);
        }
    }
    g_original.set_part_owned(self, edx, part, token);
}

constexpr std::array<unsigned char, 7> want_buy_part = {0x55,                 /* push ebp */
                                                        0x8B, 0xEC,           /* mov  ebp,esp */
                                                        0x51,                 /* push ecx */
                                                        0x8B, 0x45, 0x08};    /* mov  eax,[ebp+8] */
constexpr std::array<unsigned char, 6> want_buy_package = {0x55,              /* push ebp */
                                                           0x8B, 0xEC,        /* mov  ebp,esp */
                                                           0x83, 0xEC, 0x10}; /* sub  esp,0x10 */
constexpr std::array<unsigned char, 5> want_install_part = {0x56,             /* push esi */
                                                            0x8B, 0x74, 0x24,
                                                            0x0C}; /* mov  esi,[esp+0xC] */
constexpr std::array<unsigned char, 5> want_install_group = {0x51, /* push ecx */
                                                             0x8B, 0x44, 0x24,
                                                             0x0C};  /* mov  eax,[esp+0xC] */
constexpr std::array<unsigned char, 7> want_set_owned = {0x56,       /* push esi */
                                                         0x8B, 0xF1, /* mov  esi,ecx */
                                                         0x8B, 0x4C,
                                                         0x24, 0x08}; /* mov  ecx,[esp+8] */
#endif                                                                /* NFSU2_AP_DIAG */

/* Detour sites: the two availability detours first, then the probes. */
constexpr std::size_t availability_sites = 2;
#ifdef NFSU2_AP_DIAG
constexpr std::size_t detour_sites = availability_sites + 5;
#else
constexpr std::size_t detour_sites = availability_sites;
#endif

/* A vtable slot as taken: what it held, restored on disarm (not always the
 * shipped function). */
struct taken_slot {
    bool patched = false;
    unsigned found = 0;
};

struct hook_state {
    std::array<detour, detour_sites> detours{};
    std::array<taken_slot, std::tuple_size_v<vtable_takeovers>> slots{};
    std::atomic<bool> taken{false}; /* the vtable slots are ours */
};
constinit hook_state g_hooks;

template <std::size_t Bytes, typename Function>
detour detour_at(const char *tag, unsigned va, const std::array<unsigned char, Bytes> &want,
                 Function *replacement, Function **original) {
    detour site{};
    site.tag = tag;
    site.va = va;
    site.want = want.data();
    site.length = static_cast<int>(Bytes);
    site.replacement = reinterpret_cast<void *>(replacement);
    site.original = reinterpret_cast<void **>(original);
    return site;
}

/* NFSU2Unlimiter writes its own painters into the part-row slot
 * (NFSU2_VT_PART_ROW_PAINT) and the package-member slot
 * (NFSU2_VT_PKG_MEMBER_PAINT). Its rows keep the shipped vtables
 * and layout, so our painter still governs AP rows and the rest fall through
 * to its painter instead of the shipped one. Accepted only for a pointer into
 * executable code of a loaded module whose file name contains "unlimiter";
 * any other foreign owner is refused. */
/* VANILLA: cars */
std::optional<fixed_text<64>> unlimiter_owner(unsigned held) {
    const core::code_module module = core::code_module_at(reinterpret_cast<const void *>(held));
    if (!module.handle || module.handle == GetModuleHandleA(nullptr)) { return std::nullopt; }
    const std::string_view file = core::file_name_of(module.file.view());
    if (!core::contains_ignoring_case(file, "unlimiter")) { return std::nullopt; }
    return fixed_text<64>(file);
}

bool take_slot(const vtable_takeover &slot, taken_slot &taken) {
    if (!core::readable(slot.va, 4)) {
        log("perf: ! refused vtable=\"{}\" at=0x{:08X} why=unreadable", slot.tag, slot.va);
        return false;
    }

    const unsigned held = peek_u32(slot.va);
    if (held != slot.shipped) {
        const std::optional<fixed_text<64>> owner =
            slot.allow_foreign ? unlimiter_owner(held) : std::nullopt;
        if (owner) {
            log("perf: chained vtable=\"{}\" at=0x{:08X} owner={} has=0x{:08X} shipped=0x{:08X}",
                slot.tag, slot.va, *owner, held, slot.shipped);
        }
        else {
            log("perf: ! refused vtable=\"{}\" at=0x{:08X} why=foreign has=0x{:08X} "
                "shipped=0x{:08X}",
                slot.tag, slot.va, held, slot.shipped);
            return false;
        }
    }
    taken.found = held;
    *slot.original = reinterpret_cast<void *>(held);
    const unsigned ours = core::address_of(slot.replacement);
    if (!write_u32(slot.tag, slot.va, ours, core::write_log::failures_only)) {
        log("perf: ! refused vtable=\"{}\" at=0x{:08X} why=write", slot.tag, slot.va);
        return false;
    }
    taken.patched = true;
    log("perf: taken vtable=\"{}\" at=0x{:08X} value=0x{:08X}->0x{:08X}", slot.tag, slot.va, held,
        ours);
    return true;
}

bool install_detours(std::size_t first, std::size_t end) {
    for (std::size_t i = first; i < end; i++) {
        if (core::install_detour(g_hooks.detours[i])) { continue; }
        disarm();
        return false;
    }
    return true;
}

} // namespace
} // namespace parts

bool parts::shop_taken() { return g_hooks.taken; }

void parts::disarm() {
    const vtable_takeovers slots = screen_takeovers();
    for (std::size_t i = 0; i < slots.size(); i++) {
        taken_slot &taken = g_hooks.slots[i];
        if (!taken.patched) { continue; }
        if (write_u32(slots[i].tag, slots[i].va, taken.found, core::write_log::failures_only)) {
            taken.patched = false;
        }
        else { log("perf: ! restore-failed vtable=\"{}\" at=0x{:08X}", slots[i].tag, slots[i].va); }
    }
    g_hooks.taken = false;
    for (detour &site : g_hooks.detours) {
        if (!site.patched) { continue; }
        if (!core::remove_detour(site)) {
            log("perf: ! restore-failed site={} at=0x{:08X}", site.tag, site.va);
        }
    }
}

bool parts::arm() {
    const launch::seed_settings &seed = launch::seed();
    bool takeover = true;

    if (!seed.perf_on) {
        log("perf: off sanity={}", seed.perf_sanity);
        return true;
    }
    g_hooks.detours[0] = detour_at("perf-avail-part", fn::part_available, want_part_available,
                                   avail_part_detour, &g_original.part_available);
    g_hooks.detours[1] = detour_at("perf-avail-group", fn::group_available, want_group_available,
                                   avail_group_detour, &g_original.group_available);
#ifdef NFSU2_AP_DIAG
    g_hooks.detours[2] = detour_at("perf-probe-buy-part", fn::buy_part, want_buy_part,
                                   probe_buy_part, &g_original.buy_part);
    g_hooks.detours[3] = detour_at("perf-probe-buy-package", fn::buy_package, want_buy_package,
                                   probe_buy_package, &g_original.buy_package);
    g_hooks.detours[4] = detour_at("perf-probe-install-part", fn::install_part, want_install_part,
                                   probe_install_one, &g_original.install_part);
    g_hooks.detours[5] =
        detour_at("perf-probe-install-group", fn::install_group, want_install_group,
                  probe_install_group, &g_original.install_group);
    g_hooks.detours[6] = detour_at("perf-probe-set-owned", fn::set_part_owned, want_set_owned,
                                   probe_set_owned, &g_original.set_part_owned);
    takeover = settings::ini().perf_takeover;
#endif

    if (takeover) {
        const vtable_takeovers slots = screen_takeovers();
        for (std::size_t i = 0; i < slots.size(); i++) {
            if (take_slot(slots[i], g_hooks.slots[i])) { continue; }
            disarm();
            return false;
        }
        if (!install_detours(0, availability_sites)) { return false; }
        g_hooks.taken = true;
    }
#ifdef NFSU2_AP_DIAG
    else { log("perf: ! vanilla why=perf_takeover-off"); }
    if (settings::ini().perf_probe && !install_detours(availability_sites, detour_sites)) {
        return false;
    }
    log("perf: diagnostic takeover={:d} probe={:d}", settings::ini().perf_takeover,
        settings::ini().perf_probe);
#endif
    log("perf: armed sanity={} per_car={:d} progressive={:d}", seed.perf_sanity, seed.perf_per_car,
        seed.perf_progressive);
    return true;
}
