/*
 * tracker_state.h - the career state published to the room for trackers: its
 * JSON, and when each piece is due. No Win32, host-tested.
 *
 * Stored keys (Set "replace", the whole object; again on every connect):
 *   nfsu2_<team>_<slot>_career  {"stage":n,"sponsors":{"S":hash},"dvds":{"S":[done,required]},
 *                                "covers":{"S":[done,total]}}
 *   nfsu2_<team>_<slot>_offers  {"offered":[race...],"unoffered":[race...],"blocked":null|"reason"}
 *   nfsu2_<team>_<slot>_live    {"act":"menu"|"loading"|"free_roam"|"race"|"front_end",
 *                                "nbh":hash|null,"race":race|null,"car":hash|null,
 *                                "stars":n.nn|null,"suv":true|false|null,"cash":n}
 * Bounced to our own slot, never stored:
 *   {"type":"nfsu2_pos","p":[x,y,z],"h":degrees,"v":tenths of m/s}
 *   {"type":"nfsu2_race","phase":"start","race":r,"leg":n,"legs":n,"laps":n}
 *   {"type":"nfsu2_race","phase":"split","race":r,"leg":n,"legs":n,"lap":n,"line":n,"t_ms":n,
 *    "place":n,"of":n[,"lap_ms":n][,"drift_points":n]}
 *   {"type":"nfsu2_race","phase":"leg_finish"|"finish","race":r,"leg":n,"legs":n,"place":n
 *    [,"t_ms":n][,"drift_points":n]}
 *   {"type":"nfsu2_race","phase":"ended","race":r,"leg":n,"legs":n,"reason":token}
 * A race is its career record index (the apworld's tracker block keys races
 * the same way); hashes are unsigned 32-bit.
 */
#ifndef NFSU2_AP_TRACKER_STATE_H
#define NFSU2_AP_TRACKER_STATE_H

#include "core/fixed_text.h"
#include "network_thread.h"

#include <array>
#include <cstddef>
#include <optional>
#include <utility>

namespace trackers {

enum class stored_key : unsigned { career, offers, live };
inline constexpr std::size_t stored_key_count = 3;
inline constexpr std::array<stored_key, stored_key_count> stored_keys = {
    stored_key::career, stored_key::offers, stored_key::live};
static_assert(stored_key_count == network::tracker_keys);
/* The network thread's key number (network_thread.h) as a key, if it is one. */
std::optional<stored_key> stored_key_of(int key);

/* One stored value's JSON, and one bounce's. */
using stored_text = core::fixed_text<network::tracker_text_max>;
using bounce_text = core::fixed_text<256>;
inline constexpr int bounces_per_step = 4; /* bounces one step can make */
inline constexpr int offered_max = 64;     /* the game's offered[] */
inline constexpr int unoffered_max = 128;
/* The position is sent again only past these: 10 world units, or 22.5 degrees
 * (65536 per turn). */
inline constexpr int moved_units = 10;
inline constexpr unsigned turned = 4096;

/* nfsu2_<team>_<slot>_<key>. */
core::fixed_text<64> key_name(int team, int slot, stored_key key);

/* The lap of a highest split (line + 5 * lap, lap from -1): its line is
 * highest_split - 5 * lap. */
int split_lap(int highest_split);

struct career_snapshot {
    int stage = 0;
    std::array<unsigned, network::career_stages>
        signed_sponsor{}; /* the sponsor's hash, 0 = none signed */
    std::array<unsigned char, network::career_stages> dvds_done{};
    std::array<unsigned char, network::career_stages> dvds_required{}; /* 0 = the stage has none */
    std::array<unsigned char, network::career_stages> covers_done{};
    std::array<unsigned char, network::career_stages> covers_total{}; /* 0 = the stage has none */
};

struct offers_snapshot {
    int offered_count = 0;
    std::array<short, offered_max> offered{};
    /* Received and applied for the current stage, not won, and not offered:
     * the rebuild's per-stage quota left them out. */
    int unoffered_count = 0;
    std::array<short, unoffered_max> unoffered{};
    const char *blocked = nullptr; /* why the offer rebuild cannot run, null = it can */
};

enum class player_activity { menu, loading, free_roam, race, front_end };

struct live_snapshot {
    player_activity activity = player_activity::menu;
    unsigned neighbourhood = 0; /* career free roam, in a named polygon; 0 = none */
    int race = -1;              /* -1 = none */
    bool has_car = false;
    unsigned car = 0;                   /* the car's name hash */
    std::optional<int> star_hundredths; /* its visual star rating, 0..1000 */
    std::optional<bool> suv;            /* its car type is an SUV */
    int cash = 0;
};

struct car_position {
    int x = 0;
    int y = 0;
    int z = 0;
    unsigned heading = 0; /* 65536 per turn */
    int speed_tenths = 0; /* tenths of a metre per second */
};

enum class race_kind { split_lines, outrun, dyno_run };

enum class racer_result { racing, finished, got_away, caught, out };

/* The player's racer while a race session is loaded. The result and the
 * finish are read again once the race stops running: an outrun ends its
 * session before it is decided. */
struct race_reading {
    bool running = false; /* the race object is running */
    race_kind kind = race_kind::split_lines;
    int race = -1; /* -1 = not a career race */
    int leg = 0;   /* 1-based */
    int legs = 0;
    int laps = 0;
    int highest_split = 0; /* line + 5 * lap; only grows, reset at the green light */
    int split_ms = 0;      /* the time at the highest split's line */
    int lap_ms = 0;        /* -1 unless that line is the lap line */
    int place = 0;
    int racers = 0;
    bool is_drift = false;
    int drift_points = 0;
    int drift_place = 0; /* the place by points */
    racer_result result = racer_result::racing;
    const char *out_reason = nullptr; /* racer_result::out: why, a token */
    int finishing_place = 0;          /* 0 = not finished */
    int finish_ms = 0;
};

/* The racer as the bounces read it, judged by the race's kind and drift flag
 * as its start saw them. A dyno run is not running; an outrun's getaway is
 * finished 1st and its catch 2nd; a drift is placed by points and has no
 * time. Decided: out, or finished with a place (a drift always has one). */
struct race_outcome {
    bool running = false;
    bool finished = false;
    int place = 0;                    /* 0 = none */
    int time_ms = -1;                 /* -1 = none */
    const char *end_reason = nullptr; /* not finished: the out reason, or "abandoned" */
    bool decided = false;
};
race_outcome outcome_of(const race_reading &race, race_kind kind, bool is_drift);

/* What one poll read of the game. */
struct poll_reading {
    unsigned now = 0;         /* ms */
    bool publishable = false; /* the career stage has settled and the seed is verified */
    bool stored_read = false; /* career, offers and live were read: stored_due() said so */
    career_snapshot career;
    offers_snapshot offers;
    live_snapshot live;
    bool in_world = false; /* driving: a position was read */
    car_position position;
    race_reading race;
};

/* One stored value; version 0 = never set, and it grows on each change. */
struct published_value {
    stored_text text;
    unsigned version = 0;
    /* It has a version the network thread has not sent. */
    bool due(unsigned sent_version) const { return version != 0 && version != sent_version; }
};

enum class bounce_kind : unsigned { position, race_start, race_split, race_finish, race_ended };
inline constexpr std::size_t bounce_kind_count = 5;

/* What the steps remember between polls. */
struct publish_state {
    std::array<published_value, stored_key_count> stored{};
    bool stored_compared = false;
    unsigned stored_tick = 0; /* when the stored values were last compared */
    /* The last neighbourhood seen, held between polygons and outside free
     * roam; 0 = none, as after a profile load. */
    unsigned neighbourhood = 0;
    bool position_sent = false;
    unsigned position_tick = 0;
    car_position position_last;
    /* The race being sent, as its start saw it. */
    bool race_active = false;
    bool race_done = false; /* its leg_finish, finish or ended was sent */
    int race_last_split = 0;
    race_kind race_kind_at_start = race_kind::split_lines;
    int race = -1;
    int race_leg = 0;
    int race_legs = 0;
    bool race_is_drift = false;

    const published_value &value(stored_key key) const { return stored[std::to_underlying(key)]; }
};

struct bounce {
    bounce_kind kind = bounce_kind::position;
    bounce_text text;
};

/* What one step changed. */
struct step_output {
    std::array<bool, stored_key_count> stored_changed{};
    int bounce_count = 0;
    std::array<bounce, bounces_per_step> bounces{};

    bool changed(stored_key key) const { return stored_changed[std::to_underlying(key)]; }
};

/* The stored keys are read and compared on this poll: at most every timing::stored_compare_ms,
 * so each stored key changes at most once a second. */
bool stored_due(const publish_state &state, unsigned now);

/* One poll: the stored values changed and the bounces due; nothing while
 * not publishable. */
void step(publish_state &state, const poll_reading &reading, step_output &output);

} // namespace trackers

#endif /* NFSU2_AP_TRACKER_STATE_H */
