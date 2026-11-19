/*
 * perf_shop.cpp - the performance shop's Archipelago state.
 *
 * The shop sells with the game's own availability, and a purchase is a
 * check that grants nothing (perf_shop_screens.cpp). The part's item is the
 * part: grant_tick, the only writer of part state, owns and fits it once per
 * car (perf_part_grant.h). The garage (currentCarCustomizeMode == 1, same
 * screen) is vanilla.
 *
 * Nothing here is a table of ours: which catalogue index belongs to which
 * (category, level) is read out of bin34A15, the table the engine parsed.
 */
#include "parts/perf_shop.h"
#include "parts/perf_part_grant.h"
#include "career/pending_part_checks.h"
#include "parts/perf_shop_hooks.h"
#include "career/location_checks.h"
#include "career/received_items.h"
#include "frame_hook.h"
#include "network_thread.h"
#include "lookup/archipelago_ids.h"
#include "launch/connection.h"
#include "core/game_memory.h"
#include "core/log.h"
#include "lookup/game_addresses.h"

#include <array>
#include <optional>

namespace parts {

using core::log;
using core::peek_u32;
using core::peek_u8;
using core::pointer_ok;
using core::poke_u8;
using core::read_u32;
using core::readable;
using core::unreadable_u32;
namespace car = game::car;
namespace frontend = game::frontend;
namespace part_group = game::part_group;
namespace part_record = game::part_record;

namespace {

static_assert(sizeof(part_mask) * 8 == car::owned_bits);

constexpr unsigned car_slots = NFSU2_N_CAREER_CAR_SLOTS;
/* Scope 0 is the every-car items, scope s + 1 garage slot s. */
constexpr unsigned grant_scopes = car_slots + 1;
constexpr unsigned char no_category = 0xFF;

/* Game thread, except the granted count the window reads. */
struct perf_state {
    /* bin34A15_C index -> (category, level); no_category = no group claims it. rank
     * is the part's 1-based rank within its category in ascending catalogue
     * order: the copy of the progressive item that grants it. */
    std::array<unsigned char, ids::catalogue_parts> category{};
    std::array<unsigned char, ids::catalogue_parts> level{};
    std::array<unsigned char, ids::catalogue_parts> rank{};
    bool map_ok = false;
    int governed_count = 0; /* parts in categories 0..8 */
    /* The granted catalogue ids per garage slot, rebuilt when the room's
     * item list moves. Comparing them with each car's owned mask every frame
     * covers a new grant, a fresh slot, a trade-in that wiped the record and
     * a save load alike. owned_all is what the every-car items alone grant:
     * the answer for a slot that is not known. */
    std::array<part_mask, car_slots> owned{};
    part_mask owned_all{};
    std::atomic<int> granted_parts{0};
};
constinit perf_state g_perf;
constinit shop_counters g_counters;

/* ---- the map, off the engine's own parse ------------------------------- */
struct part_group_table {
    unsigned base = 0;
    unsigned count = 0;
};

/* The engine's part groups, when it has published a readable table of 1..256. */
std::optional<part_group_table> readable_part_groups() {
    const unsigned base = read_u32(game::part_groups);
    const unsigned count = read_u32(game::part_group_count);
    const bool bound = pointer_ok(base) && count != unreadable_u32 && count && count <= 256;
    if (!bound || !readable(base, count * part_group::stride)) { return std::nullopt; }
    return part_group_table{base, count};
}

void build_map() {
    if (g_perf.map_ok) { return; }
    const std::optional<part_group_table> table = readable_part_groups();
    if (!table) { return; }

    const unsigned base = table->base;
    const unsigned count = table->count;

    unsigned seen = 0;
    unsigned highest_category = 0;
    g_perf.category.fill(no_category);
    g_perf.level.fill(0);
    g_perf.rank.fill(0);
    for (unsigned g = 0; g < count; g++) {
        const unsigned group = base + g * part_group::stride;
        const unsigned category = read_u32(group + part_group::category);
        const unsigned level = read_u32(group + part_group::level);
        unsigned members = read_u32(group + part_group::member_count);
        if (category == unreadable_u32 || level == unreadable_u32 || members == unreadable_u32) {
            continue;
        }
        if (category > highest_category) { highest_category = category; }
        if (members > part_group::max_members) { members = part_group::max_members; }
        for (unsigned j = 0; j < members; j++) {
            const unsigned part =
                read_u32(game::part_group_member(group, j) + part_record::catalogue_id);
            if (part >= ids::catalogue_parts) { continue; }
            g_perf.category[part] = static_cast<unsigned char>(category);
            g_perf.level[part] = static_cast<unsigned char>(level);
            seen++;
        }
    }
    /* A walk that mapped nothing is not latched: on a bundle reload the
     * engine publishes the new pointer before the new count, and latching an
     * empty map would leave every part ungoverned for good. */
    if (!seen) { return; }
    /* VANILLA: unlock_order */
    std::array<unsigned char, perf_categories> rank{};
    g_perf.governed_count = 0;
    for (unsigned part = 0; part < ids::catalogue_parts; part++) {
        const unsigned category = g_perf.category[part];
        if (category >= perf_categories) { continue; }
        g_perf.rank[part] = ++rank[category];
        g_perf.governed_count++;
    }
    g_perf.map_ok = true;

    log("perf: mapped groups={} parts={} max_category={} governed={} governed_categories=0..{}",
        count, seen, highest_category, g_perf.governed_count, perf_categories - 1);
}

/* One pass over the room's ordered item list. A discrete item grants its
 * part; the k-th copy of a progressive item grants its category's k-th part
 * (rank). */
void rebuild_owned() {
    const launch::seed_settings &seed = launch::seed();
    g_perf.owned = {};
    g_perf.owned_all = {};
    g_perf.granted_parts = 0;
    if (!g_perf.map_ok || seed.item_base <= 0) { return; }

    std::array<part_mask, grant_scopes> discrete{};
    std::array<std::array<unsigned short, perf_categories>, grant_scopes> progressive{};
    std::array<part_mask, grant_scopes> scope_mask{};
    const career::received_item_list &items = career::items();
    const std::size_t count = items.size();
    for (std::size_t i = 0; i < count; i++) {
        const ids::item_key key = ids::classify_item(items.at(i) - seed.item_base);
        const std::size_t scope = key.slot ? *key.slot + 1 : 0;
        if (key.kind == ids::item_kind::part) { add_part(discrete[scope], key.part); }
        else if (key.kind == ids::item_kind::progressive && key.category < perf_categories) {
            unsigned short &copies = progressive[scope][key.category];
            if (copies < 0xFFFF) { copies++; }
        }
    }
    int grants = 0;
    for (std::size_t scope = 0; scope < grant_scopes; scope++) {
        for (unsigned part = 0; part < ids::catalogue_parts; part++) {
            if (!governed(part)) { continue; }
            const bool granted =
                seed.perf_progressive
                    ? progressive[scope][g_perf.category[part]] >= g_perf.rank[part]
                    : has_part(discrete[scope], part);
            if (granted) {
                add_part(scope_mask[scope], part);
                grants++;
            }
        }
    }
    for (std::size_t k = 0; k < 4; k++) {
        g_perf.owned_all[k] = scope_mask[0][k];
        for (std::size_t slot = 0; slot < car_slots; slot++) {
            g_perf.owned[slot][k] = scope_mask[0][k] | scope_mask[slot + 1][k];
        }
    }
    g_perf.granted_parts = grants;
}

unsigned car_record(unsigned slot) {
    return game::car_collection + car::records + slot * car::stride;
}

/* The car collection is one static object with the five records inline:
 * free once the image is proved. */
bool cars_readable() {
    return readable(car_record(0), car_slots * car::stride) &&
           readable(game::car_collection + car::count, 4);
}

unsigned cars_in_collection() {
    const unsigned count = peek_u32(game::car_collection + car::count);
    return count > car_slots ? car_slots : count;
}

/* ---- fitting what arrived, the way the engine would ------------------------
 * The engine's install (NFSU2_FN_PART_INSTALL_BY_REC) clears each entry of the part's conflict
 * list (Bin34A15_C+0x40, s32[5], -1 terminated) and sets the part's own byte.
 * This reproduces it rather than calling a menu routine mid-frame.
 *
 * Only the ids the grant step newly set (perf_part_grant.h), so a part the
 * player took off stays off; parts::fit_ok keeps the best grade owned fitted.
 *
 * level[] (+0x2CC) and flag[] (+0x2F4) are not written: level[] is rebuilt by
 * the recompute, and flag[] is persisted state nothing derives from
 * installed[]. */
void install_at(unsigned installed, const part_mask &added, const part_mask &owned) {
    int fitted = 0;
    int displaced = 0;
    int kept_off = 0;

    if (!readable(installed, NFSU2_N_CARECAR_INSTALLED)) { return; }
    for (unsigned part = 0; part < ids::catalogue_parts; part++) {
        if (!has_part(added, part)) { continue; }
        if (part >= NFSU2_N_CARECAR_INSTALLED) { continue; }
        const unsigned record = read_u32(game::part_records + part * 4);
        if (!pointer_ok(record)) { continue; }
        std::array<int, part_record::conflict_count> conflicts{};
        for (unsigned j = 0; j < conflicts.size(); j++) {
            const unsigned raw = read_u32(record + part_record::conflicts + j * 4);
            conflicts[j] = (raw == unreadable_u32) ? -1 : static_cast<int>(raw);
        }
        if (!fit_ok(part, owned, conflicts)) {
            kept_off++;
            continue;
        }
        for (const int conflict : conflicts) {
            /* -1 terminates. */
            if (conflict < 0) { break; }
            if (static_cast<unsigned>(conflict) >= NFSU2_N_CARECAR_INSTALLED) { continue; }
            const unsigned byte = installed + static_cast<unsigned>(conflict);
            if (peek_u8(byte)) { displaced++; }
            poke_u8(byte, 0);
        }
        poke_u8(installed + part, 1);
        fitted++;
    }
    if (fitted || kept_off) {
        log("perf: fitted count={} at=0x{:08X} displaced={} kept_off={}", fitted, installed,
            displaced, kept_off);
    }
}

/* The live half. installed[] alone changes nothing the handling reads: the
 * tuned spec (MenuCarInstance_10 + 0x30) is written only by the recompute
 * reached through game::fn::vehicle_refresh. There are three copies of the
 * parts block - the save copy in the career car record (the master), the
 * frontend instance, and the driven car's - so the grant writes the save copy
 * for persistence, fits the same new parts on the frontend copy when it holds
 * the car that gained them, and runs the refresh. Only the parts in `added`
 * are fitted; the rest of the frontend copy is left as the player set it.
 *
 * Arguments (1, 1, 1) are what both shipped call sites pass; b = 0 would
 * derive installed[] from level[] instead. The refresh's call tree is pure
 * float math over shipped tables (no allocation, D3D, I/O or indirect calls),
 * which is what makes it safe from the frame hook. */
using vehicle_refresh = void
    __attribute__((fastcall)) (unsigned self, unsigned edx, int a, int b, int c);

void refresh_frontend_car(const part_mask &added, const part_mask &owned) {
    const unsigned instance = game::frontend_car + frontend::instance;
    const unsigned car_parts = game::frontend_car + frontend::parts;

    if (!readable(game::frontend_car, frontend::parts + frontend::parts_size)) { return; }
    /* carTypeIndex == -1: the instance holds no car, and every shipped
     * refresh early-outs on it too. */
    if (static_cast<int>(peek_u32(instance)) == -1) { return; }

    install_at(car_parts + frontend::installed_in_parts, added, owned);
    core::game_function<vehicle_refresh>(game::fn::vehicle_refresh)(instance, 0, 1, 1, 1);

    log("perf: recomputed at=0x{:08X}", game::fn::vehicle_refresh);
}

void log_mask(std::string_view what, unsigned slot, const part_mask &mask) {
    log("perf: {} slot={} owned={:08X}{:08X}{:08X}{:08X}", what, slot, mask[3], mask[2], mask[1],
        mask[0]);
}

/* The step is parts::grant_step (perf_part_grant.h); an empty slot's granted
 * bits are withdrawn. The buy path rebuilds installed[] without clearing the
 * owned mask, so hasCar decides which records count. */
void grant_tick() {
    if (!launch::seed().perf_on || !g_perf.map_ok) { return; }

    if (frame_hook::take(frame_hook::work::part_grants)) {
        const int before = g_perf.granted_parts;
        rebuild_owned();
        if (g_perf.granted_parts != before) {
            log("perf: granted count={} total={}", g_perf.granted_parts.load(), grant_total());
            for (unsigned slot = 0; slot < car_slots; slot++) {
                log_mask("granted", slot, g_perf.owned[slot]);
            }
        }
    }
    bool any = false;
    for (const part_mask &owned : g_perf.owned) { any = any || any_part(owned); }
    if (!any) { return; }
    if (!cars_readable()) { return; }
    const unsigned count = cars_in_collection();
    if (!count) { return; }

    std::array<part_mask, car_slots> car{};
    std::array<part_mask, car_slots> added{};
    std::array<unsigned char, car_slots> occupied{};
    for (unsigned slot = 0; slot < count; slot++) {
        const unsigned record = car_record(slot);
        occupied[slot] = peek_u8(record + car::has_car) ? 1 : 0;
        for (unsigned k = 0; k < 4; k++) { car[slot][k] = peek_u32(record + car::owned + k * 4); }
    }
    const int active = active_slot();
    const part_mask frontend =
        grant_step(std::span(g_perf.owned).first(count), std::span(car).first(count),
                   std::span(occupied).first(count), active, std::span(added).first(count))
            .frontend;
    for (unsigned slot = 0; slot < count; slot++) {
        const unsigned record = car_record(slot);
        for (unsigned k = 0; k < 4; k++) {
            const unsigned word = record + car::owned + k * 4;
            if (peek_u32(word) != car[slot][k]) { core::poke_u32(word, car[slot][k]); }
        }
        if (any_part(added[slot])) {
            log_mask("gained", slot, added[slot]);
            install_at(record + car::installed, added[slot], car[slot]);
        }
    }
    /* Once after the loop: the recompute is per instance, not per record.
     * The frontend mirrors the active car, so it keeps that car's best
     * grades; with the active slot unknown, `frontend` holds only parts new
     * on every car, judged against themselves. */
    if (any_part(frontend)) {
        const bool active_known = active >= 0 && static_cast<unsigned>(active) < count;
        refresh_frontend_car(frontend,
                             active_known ? car[static_cast<std::size_t>(active)] : frontend);
    }
}

/* The check's latch, or a check still pending from an earlier process: not
 * ours is never a check. */
bool part_sent(unsigned part, int slot) {
    if (!governed(part)) { return true; }
    const bool per_car = launch::seed().perf_per_car;
    const bool slot_known = slot >= 0 && slot < static_cast<int>(car_slots);
    if (per_car && !slot_known) { return true; }

    const bool latched = per_car ? career::checks().perf_car_sent(static_cast<unsigned>(slot), part)
                                 : career::checks().perf_sent(part);
    const std::optional<long long> offset = check_offset(part, slot);
    return latched ||
           (offset && career::pending_checks().contains(launch::seed().location_base + *offset));
}

} // namespace
} // namespace parts

parts::shop_counters &parts::counters() { return g_counters; }

bool parts::governed(unsigned part) {
    return g_perf.map_ok && part < ids::catalogue_parts && g_perf.category[part] < perf_categories;
}

std::optional<long long> parts::check_offset(unsigned part, int slot) {
    if (!launch::seed().perf_per_car) { return ids::perf_part_location(part); }
    if (slot < 0 || slot >= static_cast<int>(car_slots)) { return std::nullopt; }
    return ids::perf_part_car_location(static_cast<unsigned>(slot), part);
}

/* Answered from the masks, so it lags a new item by at most one frame. */
std::optional<bool> parts::part_received(unsigned part, int slot) {
    if (!launch::seed().perf_on || launch::seed().item_base <= 0 || !governed(part)) {
        return std::nullopt;
    }
    const part_mask &mask = (slot >= 0 && slot < static_cast<int>(car_slots))
                                ? g_perf.owned[static_cast<std::size_t>(slot)]
                                : g_perf.owned_all;
    return has_part(mask, part);
}

int parts::granted_parts() { return g_perf.granted_parts; }

/* One per governed part, or one per governed part per garage slot under
 * `per_car`. */
int parts::grant_total() {
    return launch::seed().perf_per_car ? g_perf.governed_count * static_cast<int>(car_slots)
                                       : g_perf.governed_count;
}

/* The career's active slot hash matched against each record's, as
 * NFSU2_FN_GET_CAREER_CAR does. Called per row per frame, on static data. */
/* VANILLA: cars */
int parts::active_slot() {
    if (!cars_readable() || !readable(game::active_car_slot, 4)) { return -1; }
    const unsigned want = peek_u32(game::active_car_slot);
    if (!want) { return -1; }

    const unsigned count = cars_in_collection();
    for (unsigned slot = 0; slot < count; slot++) {
        if (peek_u32(car_record(slot) + car::slot_hash) == want) { return static_cast<int>(slot); }
    }
    return -1;
}

parts::purchase_checks parts::queue_purchase_checks(std::span<const unsigned> bought_parts,
                                                    int slot, int charged) {
    const launch::seed_settings &seed = launch::seed();
    std::array<unsigned, part_group::max_members> parts_to_send{};
    std::array<long long, part_group::max_members> locations{};
    std::size_t count = 0;

    if (!seed.perf_on || seed.location_base <= 0) { return purchase_checks::queued; }
    if (seed.perf_per_car && (slot < 0 || slot >= static_cast<int>(car_slots))) {
        return purchase_checks::queued;
    }
    if (!seed.perf_per_car) { slot = -1; }
    for (const unsigned part : bought_parts) {
        if (count >= locations.size() || !governed(part) || part_sent(part, slot)) { continue; }
        parts_to_send[count] = part;
        locations[count] = seed.location_base + check_offset(part, slot).value_or(0);
        count++;
    }
    if (!count) { return purchase_checks::queued; }
    /* Held while offline, a check would be lost with the process, and the
     * shop would sell the part again after a relaunch. */
    if (!launch::seed_reached(launch::seed_level::sending)) { return purchase_checks::offline; }
    if (!network::queue_checks(std::span(locations).first(count))) {
        return purchase_checks::queue_full;
    }
    career::pending_checks().add(std::span(locations).first(count));
    for (std::size_t i = 0; i < count; i++) {
        const unsigned part = parts_to_send[i];
        if (seed.perf_per_car) {
            career::checks().mark_perf_car_sent(static_cast<unsigned>(slot), part);
        }
        else { career::checks().mark_perf_sent(part); }
        log("perf: check part={} category={} level={} slot={} location={} price={} charged={} "
            "parts={}",
            part, g_perf.category[part], g_perf.level[part], slot, locations[i], price(part),
            charged, bought_parts.size());
    }
    return purchase_checks::queued;
}

bool parts::in_career_shop() {
    return peek_u32(game::game_mode_bits) == 1 && peek_u32(game::customize_car_mode) == 0;
}

bool parts::ap_governs_this_shop() {
    return launch::seed().perf_on && shop_taken() && g_perf.map_ok && in_career_shop();
}

parts::part_in_shop parts::shop_view(unsigned part) {
    part_in_shop in_shop;
    if (!governed(part)) { return in_shop; }
    if (launch::seed().perf_per_car) {
        const int slot = active_slot();
        if (slot < 0) {
            in_shop.view = part_view::unkeyed;
            return in_shop;
        }
        in_shop.slot = slot;
    }
    in_shop.view = part_sent(part, in_shop.slot) ? part_view::bought : part_view::for_sale;
    return in_shop;
}

unsigned parts::price(unsigned part) {
    if (part >= ids::catalogue_parts) { return 0; }
    const unsigned record = read_u32(game::part_records + part * 4);
    if (!pointer_ok(record)) { return 0; }

    const unsigned shipped_price = read_u32(record + part_record::price);
    return shipped_price == unreadable_u32 ? 0 : shipped_price;
}

/* The map is built once the engine has parsed bin34A15; the grant is an OR
 * of a cached mask. */
void parts::tick() {
    if (!launch::seed().perf_on) { return; }
    if (!g_perf.map_ok) {
        build_map();
        /* The mask is built from the map, so rebuild it once the map exists. */
        if (g_perf.map_ok) { frame_hook::owe(frame_hook::work::part_grants); }
    }
    grant_tick();
}
