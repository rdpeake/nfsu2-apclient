/*
 * pin_chooser.cpp - the shared-pin chooser, and the banner shown on a map pin.
 *
 * ---- the chooser -------------------------------------------------------
 * PgUp/PgDn pick which race a shared map pin starts. FindValidRaceForMarker
 * takes the LOWEST-INDEX offered race on a marker, so without a chooser the
 * other races on a pin are unreachable.
 *
 * Career+0x8708 (committed) is what accept reads; Career+0x871C (staging) is
 * copied to it once, when the engage prompt opens. So staging is always
 * written, and committed only when it is already non-zero - after the game's
 * own publish has run, never fabricating an active race. Everything staged
 * comes out of offered[], never a synthesised pointer: the accept path only
 * checks that the race's name is non-empty.
 *
 * ---- the pin banners ------------------------------------------------------
 * On the marker-enter edge (C+0x9AC, career free roam only) and every
 * PgUp/PgDn, one banner for the race the pin will START (the chooser's pick):
 * the stage finale's open checks when it is the CURRENT stage's goalRace,
 * since winning it strands or sends them; otherwise the seed's name for it.
 * Keyed on the pick, not the marker: a pin can hold the goal and another
 * race. The text must be drawable (core::drawable_char()).
 */
#include "hud/hud.h"
#include "hud/notice_queue.h"
#include "settings.h"
#include "frame_hook.h"
#include "career/location_checks.h"
#include "career/race_unlocks.h"
#include "career/races.h"
#include "career/unlock_file.h"
#include "launch/connection.h"
#include "core/fixed_text.h"
#include "core/game_memory.h"
#include "core/log.h"
#include "lookup/game_addresses.h"
#include "lookup/timing.h"

#include <array>
#include <optional>

namespace hud {

using core::fixed_text;
using core::log;
using core::peek_u8;
using core::pointer_ok;
using core::poke_u32;
using core::read_u32;
using core::readable;
using core::unreadable_u32;
namespace career_race = game::career_race;
namespace marker_processor = game::marker_processor;

namespace {

/* The pin banner's text: a race name of at most 40 characters and its
 * suffixes, so it never comes near the cut. */
using pin_text = fixed_text<192>;

/* The races on the pin the player is on, and the one picked. */
struct pinned_races {
    std::array<unsigned, 16> races{}; /* CareerRace addresses, from offered[] */
    unsigned count = 0;
    unsigned pick = 0;
    unsigned marker = 0; /* the pin's marker hash */
    bool page_up_held = false;
    bool page_down_held = false;
    int retry_frames = 0; /* frames left to retry a declined banner */
    pin_text banner;      /* the banner being retried */
};
constinit pinned_races g_pin;

/* The race that is stage `stage`'s goal as the game holds it; none for no
 * settings, goalRace 0 ("win every race"), or a hash no race carries. */
std::optional<unsigned> stage_goal_race(unsigned stage) {
    const unsigned settings = career::stage_settings(stage);
    const unsigned hash = settings ? read_u32(settings + game::settings_goal_race) : 0;
    if (!hash || hash == unreadable_u32) { return std::nullopt; }

    const std::span<const career::race> races = career::races();
    for (unsigned i = 0; i < races.size(); i++) {
        if (races[i].hash == hash) { return i; }
    }
    return std::nullopt;
}

/* The finale banner when CareerRace `address` is the current stage's goal.
 * Open: gated races at the current tier with a location, unsent, the goal
 * excluded; plus the room's unsent sponsor slots and win counts there. The
 * breakdown goes to the log only: the text is also the menu dialog's "Last:"
 * line. */
struct pinned_finale {
    unsigned stage = 0;
    unsigned goal = 0; /* the goal's race index */
};

/* The current stage and its goal race, when the finale banner is on, the seed verified, and
 * CareerRace `address` is that goal and not yet won. */
std::optional<pinned_finale> unwon_finale_at(unsigned address) {
    if (!settings::ini().stage_finale_banner ||
        !frame_hook::reached(frame_hook::ready::seed_verified)) {
        return std::nullopt;
    }
    const std::optional<unsigned> stage = career::current_stage();
    const std::optional<unsigned> goal = stage ? stage_goal_race(*stage) : std::nullopt;
    const bool pinned = goal && career::race_at_address(address) == static_cast<int>(*goal);
    if (!pinned || career::races()[*goal].won) { return std::nullopt; }
    return pinned_finale{*stage, *goal};
}

std::optional<pin_text> finale_text(unsigned address, unsigned shared) {
    const std::optional<pinned_finale> finale = unwon_finale_at(address);
    if (!finale) { return std::nullopt; }

    const unsigned stage = finale->stage;
    const unsigned goal = finale->goal;
    const career::race &goal_race = career::races()[goal];
    const career::checks_left left = career::checks_left_at_stage(stage, goal);
    const int open = left.races + left.sponsor_slots + left.wins;

    pin_text out;
    const std::string_view finale_name = career::loaded_unlock_file().seed_name(goal);
    if (!finale_name.empty()) { out.append("{}", finale_name); }
    else { out.append("Stage {} Finale", stage); }
    if (!open) { out.append(": nothing left"); }
    else { out.append(": {} check{} left", open, open == 1 ? "" : "s"); }
    if (shared > 1) { out.append(" ({} races, PgUp/PgDn)", shared); }
    log("finale: pick stage={} goal={} name={} marker=0x{:08X} left={} races={} sponsor_slots={} "
        "wins={} room={:d} "
        "locked={} auto_send={:d} shared={} banner=\"{}\"",
        stage, goal, career::race_log_name(goal_race.address), goal_race.marker, open, left.races,
        left.sponsor_slots, left.wins, career::room().known(), left.locked,
        launch::seed().stage_exit_auto_send, shared, out.view());
    return out;
}

/* What the win counter of race `race`'s tier has left (win_counter_line), else "Not an
 * Archipelago check". A race without a seed name is not gated, so it holds its own tier. */
fixed_text<96> win_counter_name(unsigned address, int race) {
    const fixed_text<96> no_check("Not an Archipelago check");
    if (!readable(address, career_race::tier + 1)) { return no_check; }
    const unsigned char reward = peek_u8(address + career_race::reward_type);
    const unsigned char suv = peek_u8(address + career_race::is_suv);
    const int tier = career::race_is_gated(static_cast<unsigned>(race))
                         ? career::races()[static_cast<std::size_t>(race)].assigned_tier
                         : core::peek_s8(address + career_race::tier);
    const std::optional<career::win_counter> counter = career::race_win_counter(reward, suv == 1);
    if (!counter || tier < 0 || tier >= NFSU2_N_CAREER_STAGES) {
        log("pin: no-counter race={} name={} reward={} suv={} tier={}", race,
            career::race_log_name(address), reward, suv, tier);
        return no_check;
    }

    const unsigned counter_index = static_cast<unsigned>(*counter);
    const int filed = career::win_filed(static_cast<unsigned>(tier), counter_index,
                                        read_u32(address + career_race::hash));
    const std::optional<fixed_text<96>> counts = win_counter_line(
        tier, *counter, career::room().wins(static_cast<unsigned>(tier), counter_index),
        career::checks().wins_sent(static_cast<unsigned>(tier), counter_index),
        career::room().known(), filed);
    log("pin: counter race={} name={} reward={} suv={} stage={} counter={} filed={} room={:d} "
        "counts={:d}",
        race, career::race_log_name(address), reward, suv, tier,
        *counter == career::win_counter::url ? "url" : "race", filed, career::room().known(),
        counts.has_value());
    return counts ? *counts : no_check;
}

/* What the pin banner calls the race at CareerRace `address`: the seed's name, else its win
 * counter's name. None for anything not a career race. */
std::optional<fixed_text<96>> pin_race_name(unsigned address, int race) {
    if (race < 0) { return std::nullopt; }
    const std::string_view seed_name =
        career::loaded_unlock_file().seed_name(static_cast<unsigned>(race));
    return seed_name.empty() ? win_counter_name(address, race) : fixed_text<96>(seed_name);
}

/* "<name>[ (checked)][ (i/n) PgUp/PgDn]" for the chooser's current pick. */
std::optional<pin_text> race_name_text() {
    if (g_pin.count < 1) { return std::nullopt; }
    const int race = career::race_at_address(g_pin.races[g_pin.pick]);
    const std::optional<fixed_text<96>> name = pin_race_name(g_pin.races[g_pin.pick], race);
    if (!name) { return std::nullopt; }

    pin_text out(name->view());
    if (race >= 0 && !career::loaded_unlock_file().seed_name(static_cast<unsigned>(race)).empty() &&
        career::checks().race_sent(static_cast<unsigned>(race))) {
        out.append(" (checked)");
    }
    if (g_pin.count > 1) { out.append(" ({}/{}) PgUp/PgDn", g_pin.pick + 1, g_pin.count); }
    return out;
}

/* The banner for the chooser's pick: the finale's, else the race's name. */
std::optional<pin_text> pin_banner_text() {
    std::optional<pin_text> finale = finale_text(g_pin.races[g_pin.pick], g_pin.count);
    if (finale) { return finale; }
    const bool names_shown =
        settings::ini().race_name_banner && career::loaded_unlock_file().named_count;
    return names_shown ? race_name_text() : std::nullopt;
}

bool key_pressed(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }

/* The pin the player just drove onto: its races, the pick, and a banner. */
void enter_pin(unsigned marker_hash) {
    const unsigned staged = read_u32(game::staged_race);
    g_pin.marker = marker_hash;
    g_pin.count = 0;
    g_pin.pick = 0;
    g_pin.retry_frames = 0;
    for (unsigned i = 0; i < game::offered_race_count && g_pin.count < g_pin.races.size(); i++) {
        const unsigned address = read_u32(game::offered_races + i * 4);
        if (!pointer_ok(address) || !readable(address, career_race::marker_hash + 4)) { continue; }
        if (read_u32(address + career_race::marker_hash) != marker_hash) { continue; }
        if (address == staged) { g_pin.pick = g_pin.count; }
        g_pin.races[g_pin.count] = address;
        g_pin.count++;
    }
    const std::optional<pin_text> banner = g_pin.count > 0 ? pin_banner_text() : std::nullopt;
    if (banner) {
        g_pin.banner = *banner;
        const unsigned picked = g_pin.races[g_pin.pick];
        if (!show_banner(g_pin.banner.view())) { g_pin.retry_frames = timing::pin_retry_frames; }
        log("pin: marker hash=0x{:08X} pick={}/{} race={} name={} banner=\"{}\"", marker_hash,
            g_pin.pick + 1, g_pin.count, career::race_at_address(picked),
            career::race_log_name(picked), g_pin.banner.view());
    }
    else if (g_pin.count > 1) {
        /* Without this a shared pin looks like a single one. */
        fixed_text<48> races_here;
        races_here.append("{} RACES HERE (PgUp/PgDn)", g_pin.count);
        show_banner(races_here.view());
    }
}

/* PgUp/PgDn moved the pick: stage it, and say which race it is. */
void stage_pick() {
    const unsigned picked = g_pin.races[g_pin.pick];
    poke_u32(game::staged_race, picked);
    if (read_u32(game::committed_race)) { poke_u32(game::committed_race, picked); }
    g_pin.retry_frames = 0;
    /* The pick changed, so finale or name is decided again. */
    const std::optional<pin_text> banner = pin_banner_text();
    if (banner) {
        show_banner(banner->view());
        log("pin: picked pick={}/{} race={} name={} banner=\"{}\"", g_pin.pick + 1, g_pin.count,
            career::race_at_address(picked), career::race_log_name(picked), banner->view());
        return;
    }
    /* No banner for the pick: the game's own race name. */
    const std::string_view name =
        readable(picked, 4) ? career::race_name(picked) : std::string_view();
    fixed_text<128> named;
    named.append("{} ({}/{})", name.empty() ? "?" : name, g_pin.pick + 1, g_pin.count);
    show_banner(named.view());
}

} // namespace
} // namespace hud

void hud::pin_chooser_tick() {
    const unsigned owner = read_u32(game::marker_processors);
    if (!pointer_ok(owner) || !readable(owner, marker_processor::last_marker + 4)) { return; }

    const unsigned marker = read_u32(owner + marker_processor::last_marker);
    if (!marker || !readable(marker, marker_processor::marker_hash + 4)) {
        g_pin.marker = 0;
        g_pin.count = 0;
        g_pin.retry_frames = 0;
        return;
    }
    const unsigned marker_hash = read_u32(marker + marker_processor::marker_hash);

    /* A pin banner the HUD declined is retried while the player stays on the
     * pin - never carried to another one. */
    if (g_pin.retry_frames && marker_hash == g_pin.marker) {
        if (show_banner(g_pin.banner.view()) || --g_pin.retry_frames == 0) {
            g_pin.retry_frames = 0;
        }
    }
    if (marker_hash != g_pin.marker) { enter_pin(marker_hash); }
    if (g_pin.count < 2) { return; }

    const bool page_up = key_pressed(VK_PRIOR);
    const bool page_down = key_pressed(VK_NEXT);
    const bool up = page_up && !g_pin.page_up_held;
    const bool down = page_down && !g_pin.page_down_held;
    g_pin.page_up_held = page_up;
    g_pin.page_down_held = page_down;
    if (!up && !down) { return; }

    /* PgUp steps back one: count - 1 forward, modulo count. */
    const unsigned step = (up ? g_pin.count - 1 : 0) + (down ? 1 : 0);
    g_pin.pick = (g_pin.pick + step) % g_pin.count;
    stage_pick();
}
