/*
 * location_checks.cpp - when each location check, and the goal, is sent.
 *
 * check_poll_tick() runs on the game thread, so it never sees a half-built
 * race cache; a win during a load screen is sent on the first frame after
 * it. It never writes game memory. The counters and the progression log live
 * in the save, so a reload moves every check with the career and no tally of
 * ours can drift.
 */
#include "career/location_checks.h"
#include "career/pending_part_checks.h"
#include "career/race_unlocks.h"
#include "career/races.h"
#include "career/received_items.h"
#include "career/unlock_file.h"
#include "frame_hook.h"
#include "network_thread.h"
#include "lookup/archipelago_ids.h"
#include "launch/connect_window.h"
#include "launch/connection.h"
#include "core/game_memory.h"
#include "core/log.h"
#include "lookup/game_addresses.h"
#include "lookup/timing.h"

#include <windows.h>

#include <array>
#include <atomic>

namespace career {

using core::fixed_text;
using core::log;
using core::peek_u32;
namespace career_stage = game::career_stage;
namespace progression = game::progression;

namespace {

/* A race's location: location_base + the offset the .APUNLOCK names for
 * it; 0 = none of its own (a sponsor race, counted by its stage's slots). */
long long location_of(unsigned race) {
    if (race >= max_races || loaded_unlock_file().location_offset[race] == no_location) {
        return 0;
    }
    return launch::seed().location_base +
           static_cast<long long>(loaded_unlock_file().location_offset[race]);
}

constinit checks_sent g_checks;
constinit room_locations g_room;
constinit std::atomic<int> g_career_checks_queued{0};

/* The poll's own state: game thread. */
struct poll_state {
    /* Where each race's progression entry was, -1 = not located, and the
     * last status logged for it. */
    std::array<short, max_races> progression_position{};
    std::array<signed char, max_races> logged_status{};
    int last_stage = -1;
    bool stage_settled = false; /* last_stage is the career's */
    bool career_seen = false;   /* career_loaded() at the last poll */
    DWORD stage_since = 0;      /* tick of the last load or change */
    bool goal_sent = false;     /* this process reported it */
    unsigned server_marks_seen = 0;
    DWORD last_poll = 0;
    bool started = false;
};
constinit poll_state g_poll;

/* Every location one seed can have fits the client's check queue at once. */
static_assert(max_races + ids::stages * ids::sponsor_slots +
                  ids::stages * ids::win_counters * ids::wins_per_counter +
                  ids::catalogue_parts * (1 + ids::car_slots) <=
              network::check_queue_capacity);

/* Every career check is counted for the Details box; shop checks are not.
 * False when the queue is full: the caller leaves the latch unset, so the
 * next poll tries again. */
bool queue_career_check(long long location) {
    if (!network::queue_checks({&location, 1})) { return false; }
    g_career_checks_queued++;
    return true;
}

/* Why a sponsor-slot or win-count check is sent. */
enum class check_cause { won, stage_left };

/* The log's why= value: "won <count_key>=<wins>" or "stage-left". */
fixed_text<40> cause_text(check_cause cause, std::string_view count_key, unsigned wins) {
    fixed_text<40> text;
    if (cause == check_cause::won) { text.append("won {}={}", count_key, wins); }
    else { text.append("stage-left"); }
    return text;
}

/* The send helpers queue the check, then set the latch. `wins` is the count that earned a won
 * check. False when nothing was queued. */
bool send_sponsor_slot(unsigned stage, unsigned slot, check_cause cause, unsigned wins) {
    const long long location =
        launch::seed().location_base + ids::sponsor_slot_location(stage, slot);
    if (!queue_career_check(location)) { return false; }

    g_checks.mark_sponsor_slot_sent(stage, slot);
    log("check: sent sponsor_slot={} stage={} why={} location={}", slot + 1, stage,
        cause_text(cause, "sponsor_wins", wins), location);
    return true;
}

bool send_win_count(unsigned stage, unsigned counter, unsigned win, check_cause cause,
                    unsigned wins) {
    const long long location =
        launch::seed().location_base + ids::win_location(stage, counter, win);
    if (!queue_career_check(location)) { return false; }

    g_checks.mark_win_sent(stage, counter, win);
    log("check: sent win={} counter={} stage={} why={} location={}", win, counter ? "url" : "race",
        stage, cause_text(cause, "wins", wins), location);
    return true;
}

/* The non-zero hashes among `slots` dwords at `base`, as the game's
 * CountNumField8CSet counts them. */
unsigned filed_hashes(unsigned base, unsigned slots) {
    unsigned filed = 0;
    for (unsigned i = 0; i < slots; i++) {
        if (peek_u32(base + i * 4)) { filed++; }
    }
    return filed;
}

/* Sets the race's sent latch and not .won: the stage-exit sweep calls this
 * for races the player never drove. True when a check was queued; false for
 * a sponsor race, which has no location of its own, and while the queue is
 * full, which leaves the latch unset. */
bool queue_race_check(unsigned index, const char *why) {
    if (index >= max_races || g_checks.race_sent(index)) { return false; }

    const race &race = race_slots()[index];
    const std::string_view title = loaded_unlock_file().seed_name(index);
    const long long location = location_of(index);
    if (!location) {
        g_checks.mark_race_sent(index);
        log("check: none race={} name={} title=\"{}\" hash=0x{:08X} why={}", index,
            race_log_name(race.address), title, race.hash, why);
        return false;
    }
    if (!queue_career_check(location)) { return false; }
    g_checks.mark_race_sent(index);
    log("check: sent race={} name={} title=\"{}\" hash=0x{:08X} why={} location={}", index,
        race_log_name(race.address), title, race.hash, why, location);
    launch::redraw_window();
    return true;
}

/* ---- race wins ------------------------------------------------------------
 * There is no win hook. Each race's progression-log ENTRY is polled, not the
 * count: the engine appends an entry when a race is offered. The send latches
 * on the first won status, as a dismissed engage dialog writes declined over
 * the entry. */

/* A race's progression-log entry by hash; 0 if the engine has not appended
 * one. The caller has proved the whole progression log readable. */
unsigned race_progress_for(unsigned index, unsigned progression_log, unsigned count) {
    const unsigned hash = races()[index].hash;
    const int at = g_poll.progression_position[index];
    if (at >= 0 && static_cast<unsigned>(at) < count) {
        const unsigned progress = progression_log + static_cast<unsigned>(at) * progression::stride;
        if (peek_u32(progress) == hash) { return progress; }
        g_poll.progression_position[index] = -1; /* it moved; re-locate */
    }
    const unsigned progress = race_progress_by_hash(hash, count);
    if (progress) {
        g_poll.progression_position[index] =
            static_cast<short>((progress - progression_log) / progression::stride);
    }
    return progress;
}

const char *race_status_name(int status) {
    switch (static_cast<race_status>(status)) {
        case race_status::won:
            return "won";
        case race_status::pending:
            return "entered";
        case race_status::declined:
            return "declined";
        case race_status::lost:
            return "lost";
        case race_status::shop_entered:
            return "shop";
    }
    return "unknown";
}

/* Every race of ours is re-read, sent or not: .won comes only from the
 * progression log, and the server's record of a send says nothing about
 * this career. */
void poll_race_wins() {
    const unsigned progression_log = game::player_career + progression::entries;
    const unsigned count = progression_log_count();
    if (!count) { return; }

    const std::span<race> races = races_mutable();
    for (unsigned index = 0; index < races.size(); index++) {
        /* Ours = gated, or a check of its own without a gate. */
        if (!race_is_gated(index) && !location_of(index)) { continue; }
        const unsigned progress = race_progress_for(index, progression_log, count);
        if (!progress) { continue; }
        const int status = core::peek_u8(progress + progression::status);
        if (status != g_poll.logged_status[index]) {
            g_poll.logged_status[index] = static_cast<signed char>(status);
            log("progression: race={} name={} hash=0x{:08X} status={}/{}", index,
                race_log_name(races[index].address), peek_u32(progress), status,
                race_status_name(status));
        }
        if (status == static_cast<int>(race_status::won)) {
            races[index].won = true;
            queue_race_check(index, "won");
        }
    }
}

/* ---- sponsor-race slots ---------------------------------------------------
 * Which races depends on the sponsor signed, so the check is "the Nth sponsor
 * race won at this stage", from careerStage[s].sponsorWins. */
unsigned stage_field(unsigned stage, unsigned field) {
    return game::player_career + career_stage::in_career + stage * career_stage::size + field;
}

/* VANILLA: unlock_order */
unsigned sponsor_wins_at(unsigned stage) {
    if (stage >= NFSU2_N_CAREER_STAGES) { return 0; }
    return filed_hashes(stage_field(stage, career_stage::sponsor_wins),
                        career_stage::sponsor_win_slots);
}

/* Read with a career loaded, as the win counts are. Not gated on the seed
 * having created these locations: a send the room does not have is ignored. */
void poll_sponsor_slots() {
    if (!frame_hook::reached(frame_hook::ready::career_loaded)) { return; }
    for (unsigned stage = 0; stage < NFSU2_N_CAREER_STAGES; stage++) {
        unsigned won = sponsor_wins_at(stage);
        if (won > ids::sponsor_slots) { won = ids::sponsor_slots; }
        for (unsigned slot = 0; slot < won; slot++) {
            if (g_checks.sponsor_slot_sent(stage, slot)) { continue; }
            if (send_sponsor_slot(stage, slot, check_cause::won, won)) { launch::redraw_window(); }
        }
    }
}

/* ---- win counts -------------------------------------------------------------
 * The game advances a stage on how many races were won, never which
 * (IsRaceUnlockConditionMet counts the hashes CareerStage::AddRace files into
 * careerStage[tier].regularWins, hidden races included, and urlWins). "Stage
 * S Race Win n" is sent when that count reaches n. */
/* VANILLA: url_ladder */
struct win_slots {
    unsigned base = 0;
    unsigned count = 0;
};
win_slots win_slots_of(unsigned stage, unsigned counter) {
    if (stage >= NFSU2_N_CAREER_STAGES || counter >= ids::win_counters) { return {}; }
    return {stage_field(stage, counter ? career_stage::url_wins : career_stage::regular_wins),
            counter ? career_stage::url_win_slots : career_stage::regular_win_slots};
}

unsigned wins_at(unsigned stage, unsigned counter) {
    const win_slots slots = win_slots_of(stage, counter);
    return filed_hashes(slots.base, slots.count);
}

/* Gated on a loaded career: before one, the stage arrays hold zeroes or the
 * previous profile's, and a latch set from them would suppress a real send.
 * Once the room has listed its locations, only the ones it has are sent. */
void poll_win_counts() {
    if (!frame_hook::reached(frame_hook::ready::career_loaded)) { return; }
    for (unsigned stage = 0; stage < NFSU2_N_CAREER_STAGES; stage++) {
        for (unsigned counter = 0; counter < ids::win_counters; counter++) {
            unsigned won = wins_at(stage, counter);
            if (won > ids::wins_per_counter) { won = ids::wins_per_counter; }
            for (unsigned win = 1; win <= won; win++) {
                if (g_checks.win_sent(stage, counter, win)) { continue; }
                if (g_room.known() && !g_room.has_win(stage, counter, win)) { continue; }
                if (send_win_count(stage, counter, win, check_cause::won, won)) {
                    launch::redraw_window();
                }
            }
        }
    }
}

/* ---- the stage exit, and the goal -------------------------------------------
 * Only races tiered to the CURRENT stage are offered and a sponsor's budget is
 * per stage, so a left stage's undriven races and unwon slots are
 * unreachable. The rule is "tier < currentStage", from the profile load as
 * well as on an advance.
 *
 * A load (career_loaded() turning true) needs a SETTLED stage: the load init
 * zeroes currentStage before the save's value lands, and a second profile can
 * briefly show the previous one's. Nothing acts, and no Cash is paid, until
 * the stage has held timing::stage_settle_ms; then only a +1 step is an
 * advance and anything else is another load. */

/* The goal is currentStage >= required_stages (0 = none): a cleared stage sets
 * currentStage to its tier + 1 (NFSU2_FN_SET_CURRENT_STAGE). Once per process;
 * a relaunch re-derives it at the next profile load. */
void poll_goal(int stage) {
    const launch::seed_settings &seed = launch::seed();
    if (g_poll.goal_sent || !frame_hook::reached(frame_hook::ready::seed_verified)) { return; }
    if (!seed.required_stages || stage < seed.required_stages) { return; }

    g_poll.goal_sent = true;
    log("goal: sent stage={} required_stages={}", stage, seed.required_stages);
    network::queue_goal();
    launch::redraw_window();
}

/* Sends what leaving the stages below `stage` stranded. */
void send_left_stages(int stage) {
    const std::span<const race> races = career::races();
    int sent = 0;
    int sponsor_slots = 0;
    int wins = 0;
    int races_without_location = 0;

    for (unsigned index = 0; index < races.size(); index++) {
        int tier;
        /* Driven, or replayed at connect. */
        if (g_checks.race_sent(index)) { continue; }
        if (race_is_gated(index)) { tier = races[index].assigned_tier; }
        else if (location_of(index)) {
            /* VANILLA: url_ladder */
            tier = core::peek_s8(races[index].address + game::career_race::tier);
        }
        else { continue; }
        /* Still reachable - leave it. */
        if (tier >= stage) { continue; }
        if (queue_race_check(index, "stage-left")) { sent++; }
        else if (!location_of(index)) { races_without_location++; }
    }
    const unsigned below = static_cast<unsigned>(stage);
    /* The sponsor-race slots of every left stage, only those the room has
     * once it has listed its locations. */
    for (unsigned left = 0; left < below && left < NFSU2_N_CAREER_STAGES; left++) {
        for (unsigned slot = 0; slot < ids::sponsor_slots; slot++) {
            if (g_checks.sponsor_slot_sent(left, slot)) { continue; }
            if (g_room.known() && !g_room.has_sponsor_slot(left, slot)) { continue; }
            if (send_sponsor_slot(left, slot, check_cause::stage_left, 0)) { sponsor_slots++; }
        }
    }
    /* The win counts of every left stage: only what the room has listed,
     * since which counts exist is per seed. */
    if (g_room.known()) {
        for (unsigned left = 0; left < below && left < NFSU2_N_CAREER_STAGES; left++) {
            for (unsigned counter = 0; counter < ids::win_counters; counter++) {
                for (unsigned win = 1; win <= ids::wins_per_counter; win++) {
                    if (g_checks.win_sent(left, counter, win) ||
                        !g_room.has_win(left, counter, win)) {
                        continue;
                    }
                    if (send_win_count(left, counter, win, check_cause::stage_left, 0)) { wins++; }
                }
            }
        }
    }
    if (sponsor_slots || wins) { launch::redraw_window(); }
    if (sent || sponsor_slots || wins || races_without_location) {
        log("stage: left below={} races={} sponsor_slots={} wins={} no_location={}", stage, sent,
            sponsor_slots, wins, races_without_location);
    }
}

/* What a changed currentStage is: a step while settling, a +1 advance, or a jump (another load). */
enum class stage_step { settling, advance, jump };

const char *stage_step_name(stage_step step) {
    switch (step) {
        case stage_step::settling:
            return "settling";
        case stage_step::advance:
            return "advance";
        case stage_step::jump:
            return "jump";
    }
    return "?";
}

/* Follows currentStage through loads, steps and settling; true once it has settled. */
bool track_stage(int stage, DWORD now) {
    /* A load: record it, act on nothing until it settles. */
    if (frame_hook::take(frame_hook::work::stage_rebaseline) || g_poll.last_stage < 0) {
        g_poll.stage_settled = false;
        g_poll.stage_since = now;
        g_poll.last_stage = stage;
        log("stage: load stage={} settle_ms={}", stage, timing::stage_settle_ms);
        return false;
    }

    if (stage != g_poll.last_stage) {
        const stage_step step = !g_poll.stage_settled            ? stage_step::settling
                                : stage == g_poll.last_stage + 1 ? stage_step::advance
                                                                 : stage_step::jump;
        if (step != stage_step::advance) {
            g_poll.stage_settled = false;
            g_poll.stage_since = now;
        }
        log("stage: {} stage={}->{}", stage_step_name(step), g_poll.last_stage, stage);
        g_poll.last_stage = stage;
    }

    if (g_poll.stage_settled) { return true; }
    if (now - g_poll.stage_since < timing::stage_settle_ms) { return false; }

    g_poll.stage_settled = true;
    log("stage: settled stage={} auto_send={:d}", stage, launch::seed().stage_exit_auto_send);
    return true;
}

void poll_stage_exit() {
    if (!career_loaded()) {
        g_poll.career_seen = false;
        g_poll.stage_settled = false;
        return;
    }
    if (!g_poll.career_seen) {
        g_poll.career_seen = true;
        frame_hook::owe(frame_hook::work::stage_rebaseline);
    }
    const std::optional<unsigned> stage_read = current_stage();
    if (!stage_read) { return; }
    const int stage = static_cast<int>(*stage_read);
    if (!track_stage(stage, GetTickCount())) { return; }

    poll_goal(stage);
    if (launch::seed().stage_exit_auto_send &&
        frame_hook::reached(frame_hook::ready::seed_verified)) {
        send_left_stages(stage);
    }
}

/* Game thread: the server's checked race locations, mapped through the
 * loaded .APUNLOCK. */
void latch_races_checked_on_server() {
    const unsigned marks = g_checks.server_marks();
    if (marks == g_poll.server_marks_seen) { return; }

    g_poll.server_marks_seen = marks;
    const unlock_file &file = loaded_unlock_file();
    int latched = 0;
    for (unsigned race = 0; race < max_races; race++) {
        if (g_checks.race_sent(race) || !g_checks.checked_on_server(file.location_offset[race])) {
            continue;
        }
        g_checks.mark_race_sent(race);
        latched++;
    }

    log("checked: races-latched count={}", latched);
}

} // namespace
} // namespace career

career::checks_sent &career::checks() { return g_checks; }

const career::room_locations &career::room() { return g_room; }

int career::checks_queued() { return g_career_checks_queued; }

void career::forget_connection() {
    forget_items();
    g_checks.forget();
    g_room.forget();
}

void career::forget_progression() {
    g_poll.progression_position.fill(-1);
    g_poll.logged_status.fill(-1);
}

bool career::win_filed(unsigned stage, unsigned counter, unsigned hash) {
    const win_slots slots = win_slots_of(stage, counter);
    if (!hash || !frame_hook::reached(frame_hook::ready::career_loaded)) { return false; }

    for (unsigned i = 0; i < slots.count; i++) {
        if (peek_u32(slots.base + i * 4) == hash) { return true; }
    }
    return false;
}

career::checks_left career::checks_left_at_stage(unsigned stage, unsigned excluded) {
    checks_left left;
    const std::span<const race> table = races();
    for (unsigned i = 0; i < table.size(); i++) {
        if (i == excluded || !race_is_gated(i)) { continue; }
        if (table[i].assigned_tier != static_cast<int>(stage) || g_checks.race_sent(i) ||
            !location_of(i)) {
            continue;
        }
        left.races++;
        if (table[i].item && !items().received(table[i].item)) { left.locked++; }
    }
    if (g_room.known()) {
        for (unsigned slot = 0; slot < ids::sponsor_slots; slot++) {
            if (g_room.has_sponsor_slot(stage, slot) && !g_checks.sponsor_slot_sent(stage, slot)) {
                left.sponsor_slots++;
            }
        }
        for (unsigned counter = 0; counter < ids::win_counters; counter++) {
            for (unsigned win = 1; win <= ids::wins_per_counter; win++) {
                if (g_room.has_win(stage, counter, win) &&
                    !g_checks.win_sent(stage, counter, win)) {
                    left.wins++;
                }
            }
        }
    }
    return left;
}

/* A pending rebaseline is a load the poll has not read yet. */
bool career::stage_settled() {
    return g_poll.stage_settled && !frame_hook::owes(frame_hook::work::stage_rebaseline) &&
           career_loaded();
}

bool career::check_poll_tick() {
    const DWORD now = GetTickCount();
    if (g_poll.started && now - g_poll.last_poll < timing::check_poll_ms) { return false; }

    if (!g_poll.started) {
        g_poll.started = true;
        log("poll: started thread={} ms={}", static_cast<unsigned>(GetCurrentThreadId()),
            timing::check_poll_ms);
    }
    g_poll.last_poll = now;
    latch_races_checked_on_server();
    poll_race_wins();
    poll_sponsor_slots();
    poll_win_counts();
    poll_stage_exit();
    return true;
}

/* ---- the server's side of the latches ---------------------------------- */
/* Which sponsor-slot and win-count locations the room has. Race locations
 * come off the .APUNLOCK, and the perf blocks are chosen by perf_sanity. */
void career::on_room_locations(std::span<const long long> location_ids) noexcept {
    const std::size_t count = location_ids.size();
    if (!launch::seed_reached(launch::seed_level::accepted)) {
        log("room: ! ignored why=seed-unusable count={}", count);
        return;
    }

    const room_locations::listing listed =
        g_room.replace(location_ids, launch::seed().location_base);
    log("room: locations count={} sponsor_slots={} wins={} unchanged={:d}", count,
        listed.sponsor_slots, listed.wins, listed.unchanged);
}

/* The latch saves log noise and re-sends, nothing more, so anything that
 * does not map cleanly is left unlatched. Race locations are only marked:
 * latch_races_checked_on_server() maps them through the .APUNLOCK. The log
 * counts the listed sponsor-slot, win and part locations (latches) and those
 * this listing set (newly_set): one this client sent is latched already. */
void career::on_checked_locations(std::span<const long long> location_ids) noexcept {
    const std::size_t count = location_ids.size();
    int latches = 0;
    int newly_set = 0;
    int races = 0;
    int skipped = 0;
    if (!launch::seed_reached(launch::seed_level::accepted)) {
        log("checked: ! ignored why=seed-unusable count={}", count);
        return;
    }
    for (const long long location : location_ids) {
        const long long offset = location - launch::seed().location_base;
        const ids::location_key key = ids::classify_location(offset);
        switch (key.kind) {
            case ids::location_kind::sponsor:
                latches++;
                if (g_checks.mark_sponsor_slot_sent(key.stage, key.ordinal)) { newly_set++; }
                continue;
            case ids::location_kind::win:
                latches++;
                if (g_checks.mark_win_sent(key.stage, key.counter, key.win)) { newly_set++; }
                continue;
            case ids::location_kind::perf:
                latches++;
                if (g_checks.mark_perf_sent(key.part)) { newly_set++; }
                continue;
            case ids::location_kind::perf_car:
                latches++;
                if (g_checks.mark_perf_car_sent(key.slot, key.part)) { newly_set++; }
                continue;
            case ids::location_kind::bad:
                skipped++;
                continue;
            case ids::location_kind::none:
                if (offset < 0 || offset >= no_location) {
                    skipped++;
                    continue;
                }
                g_checks.mark_checked_on_server(static_cast<unsigned>(offset));
                races++;
                continue;
        }
    }

    log("checked: server count={} races={} latches={} newly_set={} foreign={}", count, races,
        latches, newly_set, skipped);
    pending_checks().confirm(location_ids);
}

void career::resume_pending_part_checks(std::string_view seed_folder) {
    std::array<long long, pending_part_checks::capacity> held{};
    pending_checks().load(seed_folder);

    /* Before release the shop cannot have sent one: a latch set now is the
     * server's checked list. */
    const std::size_t count = pending_checks().copy(held);
    std::array<long long, pending_part_checks::capacity> confirmed{};
    std::size_t confirmed_count = 0;
    for (const long long location : std::span(held).first(count)) {
        const ids::location_key key =
            ids::classify_location(location - launch::seed().location_base);
        const bool listed =
            (key.kind == ids::location_kind::perf && g_checks.perf_sent(key.part)) ||
            (key.kind == ids::location_kind::perf_car &&
             g_checks.perf_car_sent(key.slot, key.part));
        if (listed) { confirmed[confirmed_count++] = location; }
    }
    pending_checks().confirm(std::span(confirmed).first(confirmed_count));

    const std::size_t left = pending_checks().copy(held);
    const bool queued = network::queue_checks(std::span(held).first(left));
    log("pending: resumed count={} queued={:d}", left, queued);
}
