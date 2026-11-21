/*
 * tracker_state.cpp - the trackers' JSON and when each piece is due; see
 * tracker_state.h.
 */
#include "trackers/tracker_state.h"
#include "lookup/timing.h"

#include <span>
#include <string_view>

namespace trackers {

using core::fixed_text;

namespace {

using namespace trackers;

constexpr std::array<std::string_view, stored_key_count> stored_suffix = {"career", "offers",
                                                                          "live"};
constexpr std::array<std::string_view, 5> activity_name = {"menu", "loading", "free_roam", "race",
                                                           "front_end"};

/* A per-stage pair object: {"S":[done,of]} for each stage whose `of` is not 0. */
void append_stage_pairs(stored_text &out, std::span<const unsigned char> done,
                        std::span<const unsigned char> of) {
    bool first = true;
    out.append("{{");
    for (std::size_t stage = 0; stage < of.size(); stage++) {
        if (!of[stage]) { continue; }
        out.append("{}\"{}\":[{},{}]", first ? "" : ",", stage, done[stage], of[stage]);
        first = false;
    }
    out.append("}}");
}

void append_races(stored_text &out, std::span<const short> races) {
    out.append("[");
    for (std::size_t i = 0; i < races.size(); i++) { out.append("{}{}", i ? "," : "", races[i]); }
    out.append("]");
}

/* `name` then the number, or null when it is absent. */
template <std::size_t Bytes, typename Number>
void append_number_or_null(fixed_text<Bytes> &out, std::string_view name, bool present,
                           Number number) {
    if (!present) { out.append("{}null", name); }
    else { out.append("{}{}", name, number); }
}

/* A stored value's JSON, built whole and compared as text. */
stored_text stored_json(stored_key key, const poll_reading &reading, const publish_state &state) {
    stored_text out;
    if (key == stored_key::career) {
        const career_snapshot &career = reading.career;
        bool first = true;
        out.append("{{\"stage\":{},\"sponsors\":{{", career.stage);
        for (std::size_t stage = 0; stage < career.signed_sponsor.size(); stage++) {
            if (!career.signed_sponsor[stage]) { continue; }
            out.append("{}\"{}\":{}", first ? "" : ",", stage, career.signed_sponsor[stage]);
            first = false;
        }
        out.append("}},\"dvds\":");
        append_stage_pairs(out, career.dvds_done, career.dvds_required);
        out.append(",\"covers\":");
        append_stage_pairs(out, career.covers_done, career.covers_total);
        out.append("}}");
    }
    else if (key == stored_key::offers) {
        const offers_snapshot &offers = reading.offers;
        out.append("{{\"offered\":");
        append_races(
            out, std::span(offers.offered).first(static_cast<std::size_t>(offers.offered_count)));
        out.append(",\"unoffered\":");
        append_races(
            out,
            std::span(offers.unoffered).first(static_cast<std::size_t>(offers.unoffered_count)));
        /* rebuild_blocked()'s reasons hold no quote or backslash. */
        if (offers.blocked) { out.append(",\"blocked\":\"{}\"}}", offers.blocked); }
        else { out.append(",\"blocked\":null}}"); }
    }
    else {
        const live_snapshot &live = reading.live;
        out.append("{{\"act\":\"{}\"",
                   activity_name[static_cast<std::size_t>(std::to_underlying(live.activity))]);
        append_number_or_null(out, ",\"nbh\":", state.neighbourhood != 0, state.neighbourhood);
        append_number_or_null(out, ",\"race\":", live.race >= 0, live.race);
        append_number_or_null(out, ",\"car\":", live.has_car, live.car);
        if (live.star_hundredths) {
            out.append(",\"stars\":{}.{:02}", *live.star_hundredths / 100,
                       *live.star_hundredths % 100);
        }
        else { out.append(",\"stars\":null"); }
        if (live.suv) { out.append(",\"suv\":{}", *live.suv ? "true" : "false"); }
        else { out.append(",\"suv\":null"); }
        out.append(",\"cash\":{}}}", live.cash);
    }
    return out;
}

bool position_moved(const car_position &now, const car_position &last) {
    const int dx = now.x - last.x;
    const int dy = now.y - last.y;
    const int dz = now.z - last.z;
    unsigned turn = (now.heading - last.heading) & 0xFFFFu;
    if (turn > 0x8000u) { turn = 0x10000u - turn; }
    if (turn >= turned) { return true; }
    return dx * dx + dy * dy + dz * dz >= moved_units * moved_units;
}

/* The step's next bounce, of `kind`, or null when the step's bounces are full. */
bounce_text *open_bounce(step_output &output, bounce_kind kind) {
    if (output.bounce_count >= bounces_per_step) { return nullptr; }

    bounce &opened = output.bounces[static_cast<std::size_t>(output.bounce_count)];
    output.bounce_count++;
    opened.kind = kind;
    opened.text.clear();
    return &opened.text;
}

/* A race bounce's opening, {"type":"nfsu2_race","phase":...,"race":...,"leg":n,"legs":n, for the
 * race the start saw, or null when the step's bounces are full. */
bounce_text *open_race_bounce(const publish_state &state, step_output &output, bounce_kind kind,
                              std::string_view phase) {
    bounce_text *text = open_bounce(output, kind);
    if (!text) { return nullptr; }
    text->append("{{\"type\":\"nfsu2_race\",\"phase\":\"{}\"", phase);
    append_number_or_null(*text, ",\"race\":", state.race >= 0, state.race);
    text->append(",\"leg\":{},\"legs\":{}", state.race_leg, state.race_legs);
    return text;
}

/* The race's end, once: a finish (leg_finish before the last leg) or ended
 * with why. */
void race_end(publish_state &state, const race_reading &race, step_output &output) {
    const race_outcome outcome = outcome_of(race, state.race_kind_at_start, state.race_is_drift);
    const std::string_view phase = state.race_leg < state.race_legs ? "leg_finish" : "finish";

    state.race_done = true;
    if (!outcome.finished) {
        bounce_text *text = open_race_bounce(state, output, bounce_kind::race_ended, "ended");
        if (text) { text->append(",\"reason\":\"{}\"}}", outcome.end_reason); }
        return;
    }
    bounce_text *text = open_race_bounce(state, output, bounce_kind::race_finish, phase);
    if (!text) { return; }
    if (outcome.place > 0) { text->append(",\"place\":{}", outcome.place); }
    if (state.race_is_drift) { text->append(",\"drift_points\":{}", race.drift_points); }
    if (outcome.time_ms >= 0) { text->append(",\"t_ms\":{}", outcome.time_ms); }
    text->append("}}");
}

/* A start when a race begins running or its split counter falls (the green
 * light of a restart), one split per new highest split, and one end: decided
 * while running, or when the race stops or restarts undecided. A dyno run
 * sends nothing. */
void race_events(publish_state &state, const race_reading &race, step_output &output) {
    const bool running = outcome_of(race, race.kind, race.is_drift).running;
    const bool restarted = running && race.highest_split < state.race_last_split;

    if (state.race_active && !state.race_done && (!running || restarted)) {
        race_end(state, race, output);
    }
    if (!running) {
        state.race_active = false;
        return;
    }
    if (!state.race_active || restarted) {
        state.race_active = true;
        state.race_done = false;
        state.race_last_split = race.highest_split;
        state.race_kind_at_start = race.kind;
        state.race = race.race;
        state.race_leg = race.leg;
        state.race_legs = race.legs;
        state.race_is_drift = race.is_drift;
        bounce_text *text = open_race_bounce(state, output, bounce_kind::race_start, "start");
        if (text) { text->append(",\"laps\":{}}}", race.laps); }
    }
    else if (state.race_kind_at_start == race_kind::split_lines && !state.race_done &&
             race.highest_split > state.race_last_split) {
        const int lap = split_lap(race.highest_split);
        state.race_last_split = race.highest_split;
        bounce_text *text = open_race_bounce(state, output, bounce_kind::race_split, "split");
        if (text) {
            text->append(",\"lap\":{},\"line\":{}", lap, race.highest_split - 5 * lap);
            if (race.split_ms >= 0) { text->append(",\"t_ms\":{}", race.split_ms); }
            text->append(",\"place\":{},\"of\":{}", race.place, race.racers);
            if (race.lap_ms >= 0) { text->append(",\"lap_ms\":{}", race.lap_ms); }
            if (state.race_is_drift) { text->append(",\"drift_points\":{}", race.drift_points); }
            text->append("}}");
        }
    }
    if (!state.race_done &&
        outcome_of(race, state.race_kind_at_start, state.race_is_drift).decided) {
        race_end(state, race, output);
    }
}

} // namespace
} // namespace trackers

std::optional<trackers::stored_key> trackers::stored_key_of(int key) {
    if (key < 0 || key >= static_cast<int>(stored_key_count)) { return std::nullopt; }
    return stored_keys[static_cast<std::size_t>(key)];
}

core::fixed_text<64> trackers::key_name(int team, int slot, stored_key key) {
    fixed_text<64> name;
    name.append("nfsu2_{}_{}_{}", team, slot, stored_suffix[std::to_underlying(key)]);
    return name;
}

int trackers::split_lap(int highest_split) {
    return highest_split >= 0 ? highest_split / 5 : -((4 - highest_split) / 5);
}

trackers::race_outcome trackers::outcome_of(const race_reading &race, race_kind kind,
                                            bool is_drift) {
    race_outcome outcome;
    outcome.running = race.running && race.kind != race_kind::dyno_run;
    outcome.finished = race.result == racer_result::finished ||
                       race.result == racer_result::got_away || race.result == racer_result::caught;
    outcome.end_reason = race.result == racer_result::out ? race.out_reason : "abandoned";
    if (race.result == racer_result::got_away) { outcome.place = 1; }
    else if (race.result == racer_result::caught) { outcome.place = 2; }
    else if (outcome.finished && is_drift) { outcome.place = race.drift_place; }
    else if (outcome.finished) { outcome.place = race.finishing_place; }
    if (outcome.finished && !is_drift && kind == race_kind::split_lines && race.finish_ms > 0) {
        outcome.time_ms = race.finish_ms;
    }
    outcome.decided =
        race.result == racer_result::out || (outcome.finished && (is_drift || outcome.place > 0));
    return outcome;
}

bool trackers::stored_due(const publish_state &state, unsigned now) {
    return !state.stored_compared || now - state.stored_tick >= timing::stored_compare_ms;
}

void trackers::step(publish_state &state, const poll_reading &reading, step_output &output) {
    output.stored_changed = {};
    output.bounce_count = 0;
    if (!reading.publishable) {
        state.race_active = false;
        state.neighbourhood = 0;
        return;
    }

    if (reading.stored_read) {
        state.stored_compared = true;
        state.stored_tick = reading.now;
        if (reading.live.neighbourhood) { state.neighbourhood = reading.live.neighbourhood; }
        for (const stored_key key : stored_keys) {
            const std::size_t at = std::to_underlying(key);
            const stored_text text = stored_json(key, reading, state);
            published_value &value = state.stored[at];
            if (value.version && value.text == text) { continue; }
            value.text = text;
            value.version++;
            output.stored_changed[at] = true;
        }
    }

    if (reading.in_world &&
        (!state.position_sent || (reading.now - state.position_tick >= timing::position_bounce_ms &&
                                  position_moved(reading.position, state.position_last)))) {
        const car_position &position = reading.position;
        bounce_text *text = open_bounce(output, bounce_kind::position);
        state.position_sent = true;
        state.position_tick = reading.now;
        state.position_last = position;
        if (text) {
            text->append("{{\"type\":\"nfsu2_pos\",\"p\":[{},{},{}],\"h\":{},\"v\":{}}}",
                         position.x, position.y, position.z, position.heading * 360u / 65536u,
                         position.speed_tenths);
        }
    }
    race_events(state, reading.race, output);
}
