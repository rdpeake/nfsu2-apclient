/*
 * race_unlocks.cpp - how a seed gates races, and applying race items.
 *
 * A race's tier (CareerRace.stageIndex) is the stage that offers it:
 *   1. The patch writes each gated race's assigned tier on disk.
 *   2. When the engine binds the tables (once per process, not per profile
 *      load) this module learns each assigned tier and writes park_tier (6)
 *      over it, a stage the player never reaches.
 *   3. A race item writes the assigned tier back; the engine offers the race
 *      when the career reaches that stage.
 *
 * The tier is the only CareerRace byte written. It lives only in this
 * process's copy of the bundle, so the layout pass runs at bind and on every
 * slot-data accept (a reconnect), and the second run must leave every granted
 * race at its item's tier. Applying a tier twice is a no-op.
 */
#include "career/race_unlocks.h"
#include "career/location_checks.h"
#include "career/race_layout.h"
#include "career/races.h"
#include "career/received_items.h"
#include "career/unlock_file.h"
#include "frame_hook.h"
#include "launch/connection.h"
#include "core/game_memory.h"
#include "core/log.h"
#include "lookup/game_addresses.h"
#include "lookup/timing.h"

#include <array>
#include <atomic>
#include <optional>

namespace career {

using core::fixed_text;
using core::game_function;
using core::log;
using core::peek_s8;
using core::peek_u8;
using core::read_u32;
using core::read_u8;
using core::write_u8;
namespace career_race = game::career_race;
namespace dday = game::dday;
namespace hash = game::hash;

namespace {

/* The layout pass and the item batches: game thread, except the applied
 * count the window reads. */
struct unlock_state {
    unsigned layout_race_count = 0;    /* races the layout pass covered, at most max_races */
    std::atomic<int> races_applied{0}; /* since the tables were bound */
    int apply_failures = 0;
    /* the race array pointer last seen; a change is the tables bound or moved */
    unsigned table_base = 0;
    unsigned rewrite_cursor = 0; /* the reload detector's round-robin */
    std::atomic<unsigned> refreshes{0};
    const char *last_blocked = nullptr; /* the refresh's last deferral, logged once */
};
constinit unlock_state g_unlocks;

/* The item that opens the k-th gated race of the .APUNLOCK, known before any profile load (a
 * race's .item is filled by the layout pass). Any thread. */
long long gated_race_item(int k) {
    return launch::seed().item_base +
           static_cast<long long>(
               loaded_unlock_file().gated[static_cast<std::size_t>(k)].item_offset);
}

int granted_count() {
    int granted = 0;
    for (unsigned i = 0; i < races().size(); i++) {
        if (race_granted(i)) { granted++; }
    }
    return granted;
}

/* ---- reading the layout off the disk, and parking it --------------------
 * Game thread, right after the cache is built and before any item applies;
 * only once the slot data is accepted, which the CRC compare relies on.
 * Read first, park second: parking first would learn tier 6 for every race.
 * Per race: career::layout_decide() (race_layout.h). */

/* What one layout pass did to the gated races. */
struct layout_counts {
    int written = 0; /* parked now */
    int kept = 0;    /* already parked */
    int granted = 0; /* applied and at their item's tier */
    int reapply = 0; /* applied, but the tier was lost */
    int failed = 0;  /* a park write refused */
    int ungated = 0; /* neither a tier nor park */
    int stale = 0;   /* parked with no tier ever learned */
    int moved = 0;   /* learned a different tier than last pass */

    fixed_text<160> text() const {
        fixed_text<160> out;
        out.append("parked_now={} parked={} granted={} reapply={} refused={} ungated={} moved={}",
                   written, kept, granted, reapply, failed, ungated, moved);
        return out;
    }
};

/* A gated race's tier is kept between passes: the only memory that it was
 * seen unparked ("we parked it" vs "it arrived parked"). Every other race's
 * is forgotten. The merge relies on the .APUNLOCK's races being ascending,
 * which the parser proved. */
void forget_ungated_tiers(const unlock_file &file, std::size_t count) {
    const std::span<race> all = race_slots();
    if (!g_unlocks.layout_race_count) {
        for (race &race : all) { race.assigned_tier = -1; }
    }
    int gated = 0;
    for (unsigned i = 0; i < max_races; i++) {
        all[i].parked = false;
        all[i].item = 0;
        while (gated < file.gated_count && file.gated[static_cast<std::size_t>(gated)].race < i) {
            gated++;
        }
        if (gated < file.gated_count && file.gated[static_cast<std::size_t>(gated)].race == i) {
            continue;
        }
        all[i].assigned_tier = -1;
    }
    g_unlocks.layout_race_count = count;
}

/* Gated race `index`: learn its tier, park it, or keep it granted. */
void lay_out_race(race &race, unsigned index, long long item, layout_counts &counts) {
    const launch::seed_settings &seed = launch::seed();
    const int disk = peek_s8(race.address + career_race::tier);
    const int tier = race.assigned_tier;
    race.item = item;
    switch (layout_decide(disk, tier, race.applied, seed.park_tier)) {
        case layout_action::park:
            if (race.assigned_tier >= 0 && race.assigned_tier != disk) { counts.moved++; }
            race.assigned_tier = static_cast<signed char>(disk);
            if (write_u8("park", race.address + career_race::tier,
                         static_cast<unsigned char>(seed.park_tier),
                         core::write_log::failures_only)) {
                race.parked = true;
                counts.written++;
            }
            else { counts.failed++; }
            break;
        case layout_action::parked:
            race.parked = true;
            counts.kept++;
            break;
        case layout_action::granted:
            race.parked = true;
            counts.granted++;
            break;
        case layout_action::reapply:
            /* The reload detector spot-checks parked, unapplied races;
             * one at a foreign tier is not parked. */
            race.parked = disk == seed.park_tier;
            race.applied = false;
            race.attempts = 0;
            log("layout: reapply race={} name={} tier={} disk={}", index,
                race_log_name(race.address), tier, disk);
            counts.reapply++;
            break;
        case layout_action::stale:
            race.item = 0;
            counts.stale++;
            break;
        case layout_action::odd:
            log("layout: ! ungated race={} name={} disk={} park_tier={}", index,
                race_log_name(race.address), disk, seed.park_tier);
            race.assigned_tier = -1;
            race.item = 0;
            counts.ungated++;
            break;
    }
}

/* Every gated race laid out; none when the table names a race past the engine's, which is
 * refused. */
std::optional<layout_counts> lay_out_gated_races(const unlock_file &file) {
    const std::span<race> races = races_mutable();
    layout_counts counts;
    for (int k = 0; k < file.gated_count; k++) {
        const unsigned index = file.gated[static_cast<std::size_t>(k)].race;
        if (index >= races.size()) {
            /* The table describes a bundle with more races than the engine
             * parsed, so every other race's meaning is in doubt too. */
            log("layout: ! refused why=bundle-race-count race={} parsed={}", index, races.size());
            launch::seed_layout_verdict(
                launch::seed_acceptance::refused,
                "The seed's bundle on disk does not match its .APUNLOCK, re-apply the patch.");
            return std::nullopt;
        }
        lay_out_race(races[index], index, gated_race_item(k), counts);
    }
    return counts;
}

/* ---- the content CRC: the room's seed against the files on disk -----
 * The only thing that catches a bundle from another seed. Four bytes per
 * gated race: tier (the LEARNED one, as parked races read park_tier),
 * reward type, SUV flag, hidden flag. The tier alone would not do: a
 * `race_order: vanilla` seed's tiers are the shipped ones, and the
 * reward type and SUV flag tell it from an unpatched bundle. Not
 * covered: the URL unlock thresholds. Refused when it differs. */
bool content_crc_matches(const unlock_file &file) {
    const std::span<const race> races = career::races();
    unsigned crc = file.table_crc;
    for (int k = 0; k < file.gated_count; k++) {
        const race &race = races[file.gated[static_cast<std::size_t>(k)].race];
        const std::array<unsigned char, 4> bytes = {
            static_cast<unsigned char>(race.assigned_tier),
            peek_u8(race.address + career_race::reward_type),
            peek_u8(race.address + career_race::is_suv),
            peek_u8(race.address + career_race::is_hidden),
        };
        crc = crc32_add(crc, bytes);
    }
    if (crc == launch::seed().content_crc) { return true; }

    log("layout: ! refused why=content-crc disk=0x{:08X} seed=0x{:08X}", crc,
        launch::seed().content_crc);
    launch::seed_layout_verdict(
        launch::seed_acceptance::refused,
        "The seed's files on disk are not this room's seed, re-apply the patch.");
    return false;
}

/* A stale park (parked, never seen unparked) means the bundle has no layout: refused. */
bool tiers_learned(const layout_counts &counts) {
    if (!counts.stale) { return true; }

    log("layout: ! refused why=stale-park stale={} park_tier={}", counts.stale,
        launch::seed().park_tier);
    launch::seed_layout_verdict(launch::seed_acceptance::refused,
                                "The seed's bundle has no tier layout, re-apply the patch.");
    return false;
}

void layout_pass() {
    const unlock_file &file = loaded_unlock_file();
    frame_hook::take(frame_hook::work::layout);
    forget_ungated_tiers(file, races().size());
    const std::optional<layout_counts> counts = lay_out_gated_races(file);
    if (!counts || !tiers_learned(*counts) || !content_crc_matches(file)) { return; }

    launch::seed_layout_verdict(launch::seed_acceptance::verified, "");
    log("layout: verified gated={} park_tier={} {}", file.gated_count, launch::seed().park_tier,
        counts->text());
    if (counts->failed) { log("layout: ! unparked count={}", counts->failed); }
    if (counts->reapply) { frame_hook::owe(frame_hook::work::race_items); }
}

/* A table just bound, moved or rewritten under us receives everything the
 * slot has ever been sent: the received set is per session, the applied
 * state is per table. */
void reload(unsigned base, const char *why) {
    g_unlocks.table_base = base;
    build_race_table();
    for (race &race : race_slots()) {
        race.applied = false;
        race.won = false;
        race.attempts = 0;
    }
    /* Before anything else touches the table: the races hold the layout as
     * the engine parsed it, and they are the only place it exists. */
    if (launch::seed_reached(launch::seed_level::named)) { layout_pass(); }
    g_unlocks.races_applied = 0;
    g_unlocks.apply_failures = 0;
    forget_progression();
    /* The stage-exit sweep starts again from whatever stage it reads next,
     * rather than reading a jump as advancing through every stage below it. */
    frame_hook::owe(frame_hook::work::stage_rebaseline);
    frame_hook::owe(frame_hook::work::stage_goals);
    frame_hook::owe(frame_hook::work::race_items);

    log("career: reload why={} array=0x{:08X} count={}", why, base, races().size());
}

/* ---- apply one race item: park_tier -> the assigned tier ---------------- */
bool apply_race(unsigned index) {
    const std::span<const race> races = career::races();
    if (index >= races.size()) {
        log("items: ! refused race={} why=out-of-range count={}", index, races.size());
        return false;
    }
    const race &race = races[index];
    /* Completing a D-Day race by hand crashes: a second line of defence. */
    /* VANILLA: start_order */
    if (race.hash == hash::dday_event_a || race.hash == hash::dday_event_b) {
        log("items: ! refused race={} why=dday hash=0x{:08X}", index, race.hash);
        return false;
    }
    if (!race_is_gated(index)) {
        log("items: ! refused race={} name={} why=ungated", index, race_log_name(race.address));
        return false;
    }
    const int tier = race.assigned_tier;
    const int was = peek_s8(race.address + career_race::tier);
    if (!write_u8("tier", race.address + career_race::tier, static_cast<unsigned char>(tier),
                  core::write_log::failures_only)) {
        return false;
    }

    log("items: applied race={} name={} tier={}->{} parked={:d}", index,
        race_log_name(race.address), was, tier, was == launch::seed().park_tier);
    return true;
}

} // namespace
} // namespace career

bool career::is_race_item(long long item) {
    for (int k = 0; k < loaded_unlock_file().gated_count; k++) {
        if (gated_race_item(k) == item) { return true; }
    }
    return false;
}

int career::races_unlocked() {
    int unlocked = 0;
    for (int k = 0; k < loaded_unlock_file().gated_count; k++) {
        if (items().received(gated_race_item(k))) { unlocked++; }
    }
    return unlocked;
}

bool career::race_is_gated(unsigned race) {
    return race < g_unlocks.layout_race_count && race_slots()[race].assigned_tier >= 0;
}

bool career::race_granted(unsigned race) {
    const std::span<const career::race> table = races();
    return race < table.size() && race_is_gated(race) && table[race].applied && !table[race].won;
}

int career::races_applied() { return g_unlocks.races_applied; }

/* The offer rebuild (NFSU2_FN_REBUILD_OFFERED, which the refresh calls
 * first) zeroes offered[64] BEFORE these early-outs, so refreshing while one
 * holds empties the list and refills nothing. Pure reads, any thread. */
/* VANILLA: start_order */
const char *career::rebuild_blocked() {
    const unsigned player = game::player_career;
    const bool prologue = current_stage() == 0u;
    if (prologue && read_u8(player + dday::gate1) == 0) { return "dday-gate1-unset"; }
    if (read_u32(player + dday::pending) != 0) { return "dday-step-active"; }

    if (prologue) {
        const unsigned race = read_u32(player + dday::race);
        if (race && core::readable(race + career_race::hash, 4) &&
            read_u32(race + career_race::hash) == hash::dday_event_b) {
            return "dday-race-b-current";
        }
        if (read_u8(player + dday::gate2) != 0) { return "dday-gate2-set"; }
    }
    return nullptr;
}

void career::race_table_tick() {
    const unsigned base = read_u32(game::career_race_table);

    if (base != g_unlocks.table_base) {
        if (!core::pointer_ok(base)) {
            g_unlocks.table_base = base;
            clear_race_table();
            return;
        }
        if (!build_race_table()) { return; }
        reload(base, "table-bound");
        return;
    }
    if (!base || !launch::seed_reached(launch::seed_level::named) || races().empty()) { return; }

    /* Slot data after the bind (a reconnect): the pass leaves granted races
     * alone, so nothing else is reset. */
    if (frame_hook::owes(frame_hook::work::layout)) {
        layout_pass();
        return;
    }

    /* A parked, unapplied race reads park_tier unless something else wrote
     * the table. One is spot-checked per tick, round-robin; a foreign value
     * reloads the career. Blind spot: once every gated race is applied, a
     * rewrite goes unnoticed. */
    const std::span<const race> table = races();
    const std::size_t count = table.size();
    for (unsigned i = 0; i < count; i++) {
        const unsigned index = (g_unlocks.rewrite_cursor + i) % count;
        if (!table[index].parked || table[index].applied) { continue; }
        g_unlocks.rewrite_cursor = index + 1;
        if (peek_s8(table[index].address + career_race::tier) == launch::seed().park_tier) {
            return; /* still ours - nothing to do */
        }
        reload(base, "table-rewritten");
        return;
    }
}

/* timing::race_items_per_frame at a time, the owed flag raised again until
 * done, so a !collect spreads over frames; one career refresh per batch. A
 * refused seed applies none. */
void career::apply_item_batch() {
    if (!frame_hook::reached(frame_hook::ready::seed_verified) ||
        !frame_hook::take(frame_hook::work::race_items)) {
        return;
    }

    const std::span<race> table = races_mutable();
    int applied = 0;
    int failed = 0;
    bool any = false;
    bool remaining = false;
    int budget = timing::race_items_per_frame;

    for (unsigned i = 0; i < table.size(); i++) {
        race &race = table[i];
        if (race.applied || !race.item || !items().received(race.item)) { continue; }
        if (budget <= 0) {
            remaining = true;
            break;
        }
        any = true;
        budget--;
        if (apply_race(i)) {
            race.applied = true;
            applied++;
        }
        else {
            failed++;
            /* A failure that will never succeed must not retry every frame. */
            if (++race.attempts >= timing::race_apply_attempts) {
                race.applied = true;
                log("items: ! refused race={} why=attempts count={}", i,
                    timing::race_apply_attempts);
            }
            else { remaining = true; }
        }
    }
    g_unlocks.races_applied += applied;
    g_unlocks.apply_failures += failed;
    if (remaining) {
        frame_hook::owe(frame_hook::work::race_items);
        return;
    }
    if (any) {
        frame_hook::owe(frame_hook::work::career_refresh);
        log("items: batch applied={} failed={}", g_unlocks.races_applied.load(),
            g_unlocks.apply_failures);
    }
}

/* A career refresh owed is retried every tick until rebuild_blocked()
 * clears: dropping it would leave a granted race with no map pin. The
 * engine's own rebuild (the path entering and leaving a race takes)
 * re-offers the races at the current tier, then the cached map-icon list is
 * dropped so the pins redraw. */
void career::career_refresh_tick() {
    if (!frame_hook::reached(frame_hook::ready::races_bound) ||
        !frame_hook::owes(frame_hook::work::career_refresh)) {
        return;
    }

    const char *blocked = rebuild_blocked();
    if (blocked) {
        if (blocked != g_unlocks.last_blocked) { log("refresh: deferred why={}", blocked); }
        g_unlocks.last_blocked = blocked;
        return;
    }
    frame_hook::take(frame_hook::work::career_refresh);
    game_function<void __attribute__((fastcall)) (unsigned)>(game::fn::career_refresh)(
        game::player_career);
    game_function<void __cdecl()>(game::fn::drop_icon_cache)();
    g_unlocks.refreshes++;

    log("refresh: ran count={} granted={}", g_unlocks.refreshes.load(), granted_count());
}
