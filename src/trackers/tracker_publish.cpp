/*
 * tracker_publish.cpp - reads the career state the trackers are sent, on the
 * game thread from the check poll, and hands what changed to the network
 * thread through the mailbox: one latest value per stored key, versioned,
 * and the bounces waiting. The JSON and the timing are tracker_state.cpp's.
 */
#include "trackers/trackers.h"
#include "trackers/tracker_mailbox.h"
#include "trackers/tracker_state.h"
#include "frame_hook.h"
#include "network_thread.h"
#include "parts/perf_shop.h"
#include "career/location_checks.h"
#include "career/race_unlocks.h"
#include "career/races.h"
#include "launch/connection.h"
#include "lookup/game_addresses.h"
#include "lookup/timing.h"
#include "core/log.h"
#include "core/game_memory.h"

#include <windows.h>

#include <array>
#include <span>
#include <string_view>

namespace trackers {

using core::game_function;
using core::log;
using core::peek_f32;
using core::peek_s8;
using core::peek_u16;
using core::peek_u32;
using core::peek_u8;
using core::pointer_ok;
using core::read_field_u32;
using core::read_u32;
using core::readable;
namespace car = game::car;
namespace car_type = game::car_type;
namespace career_stage = game::career_stage;
namespace marker_processor = game::marker_processor;
namespace racer_status = game::racer_status;
namespace world = game::world;

namespace {

/* For the summary line: every path counted, so one that never ran shows 0. */
struct publish_counts {
    unsigned held = 0; /* polls with nothing publishable */
    std::array<unsigned, stored_key_count> set{};
    std::array<unsigned, bounce_kind_count> bounced{};
    unsigned bounces_dropped = 0; /* the mailbox's queue was full */

    unsigned &sets(stored_key key) { return set[std::to_underlying(key)]; }
    unsigned &bounces(bounce_kind kind) { return bounced[std::to_underlying(kind)]; }
};

/* The game thread's side: what the steps remember, the last poll's reading
 * (a field a poll does not read keeps its value), and the log's pace. */
struct publisher {
    publish_state state;
    poll_reading reading;
    step_output output;
    publish_counts counts;
    unsigned summary_tick = 0;
    unsigned summary_said = 0;
    unsigned position_logged_tick = 0;
    std::array<bool, career::max_races> on_offer{};
    /* The car's rating as last read in free roam or a career menu, held through races and
     * loading. */
    std::optional<int> star_hundredths;
};
constinit publisher g_publisher;

/* Shared with the network thread. */
constinit mailbox g_mailbox;

constexpr std::array<std::string_view, bounce_kind_count> bounce_kind_name = {
    "position", "race-start", "race-split", "race-finish", "race-ended"};

/* The stage, each stage's signed sponsor, and its DVDs and magazine covers,
 * counted as AreRequiredShowcasesFinished (0x00513490) counts them: a showcase
 * belongs to the stage whose settings carry its stageIndex. */
void read_career(career_snapshot &career, unsigned log_count) {
    const unsigned stages = game::player_career + career_stage::in_career;
    const unsigned showcases = read_u32(game::showcases);
    const unsigned showcase_count = read_u32(game::showcase_count);
    std::array<int, NFSU2_N_CAREER_STAGES> settings_stage_index{};

    career = {};
    career.stage = static_cast<int>(peek_u32(game::current_stage));
    for (unsigned stage = 0; stage < NFSU2_N_CAREER_STAGES; stage++) {
        const unsigned sponsor =
            peek_u32(stages + stage * career_stage::size + career_stage::signed_sponsor);
        const unsigned settings = career::stage_settings(stage);
        settings_stage_index[stage] = settings ? peek_s8(settings) : -1;
        career.signed_sponsor[stage] = read_field_u32(sponsor, world::sponsor_hash);
    }
    if (!pointer_ok(showcases) || showcase_count == 0 || showcase_count > 64 ||
        !readable(showcases, showcase_count * world::showcase_stride)) {
        return;
    }
    for (unsigned showcase = showcases;
         showcase < showcases + showcase_count * world::showcase_stride;
         showcase += world::showcase_stride) {
        const int showcase_stage = peek_s8(showcase + world::showcase_stage);
        const bool required = peek_u8(showcase + world::showcase_required) != 0;
        const bool cover = peek_u8(showcase + world::showcase_kind) == world::showcase_cover;
        if (!required && !cover) { continue; }
        const unsigned progress =
            career::race_progress_by_hash(peek_u32(showcase + world::showcase_hash), log_count);
        const bool finished = progress && peek_u8(progress + game::progression::status) ==
                                              static_cast<unsigned char>(career::race_status::won);
        for (unsigned stage = 0; stage < NFSU2_N_CAREER_STAGES; stage++) {
            if (settings_stage_index[stage] != showcase_stage) { continue; }
            if (required) {
                career.dvds_required[stage]++;
                career.dvds_done[stage] =
                    static_cast<unsigned char>(career.dvds_done[stage] + finished);
            }
            if (cover) {
                career.covers_total[stage]++;
                career.covers_done[stage] =
                    static_cast<unsigned char>(career.covers_done[stage] + finished);
            }
        }
    }
}

/* offered[] as races, the current stage's received races the rebuild's
 * per-stage quota left out, and what blocks the rebuild. */
void read_offers(offers_snapshot &offers, int stage) {
    std::array<bool, career::max_races> &on_offer = g_publisher.on_offer;
    const std::span<const career::race> table = career::races();
    const std::size_t races = table.size();

    on_offer = {};
    offers.offered_count = 0;
    for (unsigned i = 0; i < game::offered_race_count; i++) {
        const int race = career::race_at_address(peek_u32(game::offered_races + i * 4));
        if (race < 0 || offers.offered_count >= offered_max) { continue; }
        offers.offered[static_cast<std::size_t>(offers.offered_count++)] = static_cast<short>(race);
        on_offer[static_cast<std::size_t>(race)] = true;
    }
    offers.unoffered_count = 0;
    for (unsigned i = 0; i < races && offers.unoffered_count < unoffered_max; i++) {
        if (!career::race_granted(i) || table[i].assigned_tier != stage || on_offer[i]) {
            continue;
        }
        offers.unoffered[static_cast<std::size_t>(offers.unoffered_count++)] =
            static_cast<short>(i);
    }
    offers.blocked = career::rebuild_blocked();
}

int ticks_to_ms(unsigned address) { return static_cast<int>(peek_u32(address)) / 4; }

/* The out reasons by racer finish status: the game's names, lower case, for
 * the statuses NFSU2 writes. Any other status is "unknown". */
const char *out_reason_name(unsigned status) {
    switch (status) {
        case racer_status::knocked_out:
            return "knocked_out";
        case racer_status::drag_blown_engine:
            return "drag_blown_engine";
        case racer_status::drag_totalled:
            return "drag_totalled";
        case racer_status::timeup:
            return "timeup";
        case racer_status::online_disconnect:
            return "online_disconnect";
    }
    return "unknown";
}

/* The player's racer, in a race session or while a race awaits its end (an
 * outrun ends its session before it is decided): the result and the finish,
 * a drift's points, and its place by points once decided (one more than the
 * standings with more points); the rest while the race runs. */
void read_racer(race_reading &r, unsigned car, unsigned session, int current_race,
                bool awaiting_end) {
    const unsigned race = read_u32(game::race_object);
    const unsigned racer = read_u32(car + world::car_racer);
    const unsigned leg = peek_u32(game::current_leg);
    const int legs = static_cast<int>(peek_u32(game::leg_count));
    float points = 0.0f;

    if ((!session && !awaiting_end) || !pointer_ok(racer) ||
        !readable(racer, world::racer_finish_time + 4)) {
        return;
    }
    const unsigned status = peek_u16(racer + world::racer_finish_status);
    if (status == racer_status::normal_completion) { r.result = racer_result::finished; }
    else if (status == racer_status::get_away_won) { r.result = racer_result::got_away; }
    else if (status == racer_status::get_away_lost) { r.result = racer_result::caught; }
    else if (status != racer_status::not_finished) {
        r.result = racer_result::out;
        r.out_reason = out_reason_name(status);
    }
    r.finishing_place = peek_s8(racer + world::racer_finish_place);
    r.finish_ms = ticks_to_ms(racer + world::racer_finish_time);
    r.is_drift = peek_u8(game::drift_race) != 0;
    if (r.is_drift) {
        const unsigned score = read_u32(racer + world::racer_drift);
        const unsigned total = pointer_ok(score) ? read_u32(score) : 0;
        if (pointer_ok(total) && readable(total + world::drift_points, 4)) {
            points = peek_f32(total + world::drift_points);
        }
        r.drift_points = static_cast<int>(points);
    }
    if (r.is_drift && r.result != racer_result::racing) {
        unsigned standing = peek_u32(game::drift_standings);
        r.drift_place = 1;
        for (int seen = 0; seen < game::drift_standings_max; seen++) {
            if (!pointer_ok(standing) || standing == game::drift_standings ||
                !readable(standing, world::standing_points + 4)) {
                break;
            }
            if (peek_f32(standing + world::standing_points) > points) { r.drift_place++; }
            standing = peek_u32(standing + world::standing_next);
        }
    }

    if (!session || !pointer_ok(race) || !readable(race, world::race_lap_line + 1) ||
        peek_u32(race + world::race_state) != world::race_running) {
        return;
    }
    r.running = true;
    r.kind = race_kind::split_lines;
    if (session == game::session_outrun) { r.kind = race_kind::outrun; }
    if (session == game::session_dyno) { r.kind = race_kind::dyno_run; }
    r.race = current_race;
    r.leg = 1;
    r.legs = 1;
    if (current_race >= 0 && legs >= 1 && legs <= game::race_legs_max && leg >= game::race_legs &&
        leg < game::race_legs + static_cast<unsigned>(legs) * world::leg_stride &&
        (leg - game::race_legs) % world::leg_stride == 0) {
        r.leg = static_cast<int>((leg - game::race_legs) / world::leg_stride) + 1;
        r.legs = legs;
    }
    r.laps = static_cast<int>(peek_u32(race + world::race_laps));
    r.highest_split = core::peek_s16(racer + world::racer_highest_split);
    r.place = peek_s8(racer + world::racer_place);
    r.racers = static_cast<int>(peek_u32(race + world::race_racers));
    const int lap = split_lap(r.highest_split);
    const int line = r.highest_split - 5 * lap;
    r.split_ms = ticks_to_ms(racer + world::racer_split_times + static_cast<unsigned>(line) * 4);
    r.lap_ms = -1;
    if (line == peek_s8(race + world::race_lap_line) && lap >= 0 && lap <= 20) {
        r.lap_ms = ticks_to_ms(racer + world::racer_lap_times + static_cast<unsigned>(lap) * 4);
    }
}

/* The active career car's visual star rating in hundredths, as the game computes it; none
 * outside 0..10. Game thread only. */
std::optional<int> read_star_hundredths() {
    using visual_rating = float __attribute__((fastcall)) (unsigned);
    const float stars = game_function<visual_rating>(game::fn::visual_rating)(game::player_career);
    if (!(stars >= 0.0f && stars <= 10.0f)) { return std::nullopt; }
    return static_cast<int>(stars * 100.0f + 0.5f);
}

/* Whether the car type named `name_hash` is an SUV; none when no car type has that name. */
std::optional<bool> car_is_suv(unsigned name_hash) {
    const unsigned types = read_u32(car_type::table);
    if (!pointer_ok(types) || !readable(types, car_type::count * car_type::stride)) {
        return std::nullopt;
    }
    for (unsigned index = 0; index < car_type::count; index++) {
        const unsigned type = types + index * car_type::stride;
        if (peek_u32(type + car_type::name_hash) == name_hash) {
            return peek_u8(type + car_type::is_suv) != 0;
        }
    }
    return std::nullopt;
}

/* The player: what they are doing, where, in which car and with what cash
 * (when the stored values are read), the car's position, and their racer.
 * The neighbourhood is updated only in career free roam; a polygon whose hash
 * is 0 names no neighbourhood (the game shows no banner for it). */
void read_player(poll_reading &reading, bool awaiting_end) {
    live_snapshot &live = reading.live;
    const unsigned gameflow = read_u32(game::gameflow_state);
    const unsigned session = read_u32(game::session_kind);
    const unsigned markers = read_u32(game::marker_processors);
    const unsigned car = pointer_ok(markers) ? read_u32(markers + marker_processor::car) : 0;
    const int current_race = session ? career::race_at_address(read_u32(game::current_race)) : -1;

    if (reading.stored_read) {
        const int slot = parts::active_slot();
        live = {};
        live.race = current_race;
        if (read_u32(game::game_mode_bits) != game::game_mode_career) {
            live.activity = player_activity::menu;
        }
        else if (gameflow == game::gameflow_front_end) {
            live.activity = player_activity::front_end;
        }
        else if (gameflow == game::gameflow_world) {
            live.activity = session ? player_activity::race : player_activity::free_roam;
        }
        else { live.activity = player_activity::loading; }
        if (live.activity == player_activity::free_roam) {
            live.neighbourhood =
                read_field_u32(read_field_u32(markers, marker_processor::neighbourhood),
                               marker_processor::marker_hash);
        }
        const unsigned record = slot >= 0 ? game::car_collection + car::records +
                                                static_cast<unsigned>(slot) * car::stride
                                          : 0;
        const bool occupied = record && peek_u8(record + car::has_car) == 1;
        if (!occupied || live.activity == player_activity::menu) {
            g_publisher.star_hundredths = {};
        }
        else if (live.activity == player_activity::free_roam ||
                 live.activity == player_activity::front_end) {
            g_publisher.star_hundredths = read_star_hundredths();
        }
        if (record) {
            live.has_car = true;
            live.car = peek_u32(record + car::name);
            live.star_hundredths = g_publisher.star_hundredths;
            live.suv = car_is_suv(live.car);
        }
        live.cash = static_cast<int>(peek_u32(game::player_cash));
    }

    reading.in_world = false;
    reading.race.running = false;
    reading.race.result = racer_result::racing;
    if (gameflow != game::gameflow_world || !pointer_ok(car) ||
        !readable(car, world::car_speed + 4)) {
        return;
    }
    reading.in_world = true;
    reading.position.x = static_cast<int>(peek_f32(car + world::car_position));
    reading.position.y = static_cast<int>(peek_f32(car + world::car_position + 4));
    reading.position.z = static_cast<int>(peek_f32(car + world::car_position + 8));
    reading.position.heading = peek_u16(car + world::car_heading);
    reading.position.speed_tenths = static_cast<int>(peek_f32(car + world::car_speed) * 10.0f);
    read_racer(reading.race, car, session, current_race, awaiting_end);
}

/* The changed stored values into the mailbox, each with a log line, the
 * bounces after them, and the counters every timing::tracker_summary_ms. */
void hand_over() {
    publisher &p = g_publisher;
    const poll_reading &reading = p.reading;
    const step_output &output = p.output;

    for (const stored_key key : stored_keys) {
        if (!output.changed(key)) { continue; }
        p.counts.sets(key)++;
        g_mailbox.post_stored(key, p.state.value(key));
    }
    if (output.changed(stored_key::career)) {
        log("publish: career stage={} value={}", reading.career.stage,
            p.state.value(stored_key::career).text);
    }
    if (output.changed(stored_key::offers)) {
        log("publish: offers offered={} unoffered={} blocked={}", reading.offers.offered_count,
            reading.offers.unoffered_count,
            reading.offers.blocked ? reading.offers.blocked : "none");
    }
    if (output.changed(stored_key::live)) {
        log("publish: live value={}", p.state.value(stored_key::live).text);
    }

    for (int i = 0; i < output.bounce_count; i++) {
        const bounce &sent = output.bounces[static_cast<std::size_t>(i)];
        if (g_mailbox.post_bounce(sent.text.view())) { p.counts.bounces_dropped++; }
        p.counts.bounces(sent.kind)++;
        /* Every race bounce; positions at most every timing::bounce_log_ms. */
        if (sent.kind == bounce_kind::position && p.position_logged_tick &&
            reading.now - p.position_logged_tick < timing::bounce_log_ms) {
            continue;
        }
        if (sent.kind == bounce_kind::position) { p.position_logged_tick = reading.now; }
        log("bounce: {} count={} value={}", bounce_kind_name[std::to_underlying(sent.kind)],
            p.counts.bounces(sent.kind), sent.text);
    }

    unsigned said = p.counts.held;
    for (const unsigned sets : p.counts.set) { said += sets; }
    for (const unsigned bounces : p.counts.bounced) { said += bounces; }
    if (p.summary_tick &&
        (said == p.summary_said || reading.now - p.summary_tick < timing::tracker_summary_ms)) {
        return;
    }
    p.summary_tick = reading.now;
    p.summary_said = said;
    const network::publish_counts network_counts = network::tracker_publish_counts();

    log("publish: counts held={} career={} offers={} live={} position={} race_start={} split={} "
        "finish={} "
        "ended={} dropped={} sets={} acknowledged={} bounces={}",
        p.counts.held, p.counts.sets(stored_key::career), p.counts.sets(stored_key::offers),
        p.counts.sets(stored_key::live), p.counts.bounces(bounce_kind::position),
        p.counts.bounces(bounce_kind::race_start), p.counts.bounces(bounce_kind::race_split),
        p.counts.bounces(bounce_kind::race_finish), p.counts.bounces(bounce_kind::race_ended),
        p.counts.bounces_dropped, network_counts.sets, network_counts.acknowledged,
        network_counts.bounces);
}

/* `text` into the network thread's buffer, cut to fit and NUL-terminated. */
void copy_out(std::string_view text, std::span<char> out) {
    if (out.empty()) { return; }
    const std::size_t length = text.copy(out.data(), out.size() - 1);
    out[length] = 0;
}

} // namespace
} // namespace trackers

void trackers::poll() {
    publisher &p = g_publisher;
    poll_reading &reading = p.reading;

    reading.now = GetTickCount();
    reading.publishable = frame_hook::reached(frame_hook::ready::stage_settled);
    reading.stored_read = reading.publishable && stored_due(p.state, reading.now);
    if (reading.stored_read) {
        read_career(reading.career, career::progression_log_count());
        read_offers(reading.offers, reading.career.stage);
    }
    if (reading.publishable) { read_player(reading, p.state.race_active && !p.state.race_done); }
    else { p.counts.held++; }
    step(p.state, reading, p.output);
    hand_over();
}

/* ---- the network thread's side ------------------------------------------ */
std::size_t trackers::stored_key_name(int team, int slot, int key, std::span<char> out) noexcept {
    const std::optional<stored_key> stored = stored_key_of(key);
    if (!stored) {
        copy_out("", out);
        return 0;
    }

    const core::fixed_text<64> name = key_name(team, slot, *stored);
    copy_out(name.view(), out);
    return name.size();
}

bool trackers::take_stored(int key, unsigned &sent_version, std::span<char> out) noexcept {
    const std::optional<stored_key> stored = stored_key_of(key);
    if (!stored) { return false; }
    const std::optional<published_value> value = g_mailbox.take_stored(*stored, sent_version);
    if (!value) { return false; }

    copy_out(value->text.view(), out);
    sent_version = value->version;
    return true;
}

bool trackers::take_bounce(std::span<char> out) noexcept {
    const std::optional<bounce_text> text = g_mailbox.take_bounce();
    if (!text) { return false; }

    copy_out(text->view(), out);
    return true;
}
