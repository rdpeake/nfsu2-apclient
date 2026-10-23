/*
 * races.h - the career's race table as the engine parsed it, the Career
 * object's progression log, and the stage settings (career_races.cpp). A
 * race's index is its index in the engine's table, which is what the
 * .APUNLOCK names. Game thread.
 */
#ifndef NFSU2_AP_CAREER_RACES_H
#define NFSU2_AP_CAREER_RACES_H

#include "lookup/race_reward_types.h"

#include <optional>
#include <span>
#include <string_view>

namespace career {

/* One career race; address, hash and marker are cached once per table. */
struct race {
    unsigned address = 0;           /* the game's CareerRace */
    unsigned hash = 0;              /* +0x08, the race id */
    unsigned marker = 0;            /* +0x28, its map marker */
    signed char assigned_tier = -1; /* the seed's tier for it, -1 = not gated */
    long long item = 0;             /* the item that opens it, 0 = none */
    bool applied = false;           /* its item's tier is written */
    unsigned char attempts = 0;     /* failed applies this table */
    bool parked = false; /* park_tier written and verified; the reload detector checks these */
    bool won = false;    /* won in THIS career, from the progression log alone */
};

/* A progression-log entry's status (game::progression::status). */
enum class race_status : unsigned char {
    won = 1,
    pending = 2,
    declined = 3,
    lost = 4,
    shop_entered = 5
};

/* The races the engine has bound, in its order; empty before it has. */
std::span<const race> races();
/* The same races, writable: the layout pass and the win poll (career/ only). */
std::span<race> races_mutable();
/* All max_races slots, bound or not: the layout pass keeps a race's learned tier there, and
 * resets them all (career/ only). */
std::span<race> race_slots();
/* Every frame: the table bound, moved or rewritten, then the layout pass (race_unlocks.cpp). */
void race_table_tick();
/* Reads the engine's table into races(); false while it is unbound. */
bool build_race_table();
/* The engine's table pointer went away: no races until it is bound again. */
void clear_race_table();
/* One VirtualQuery: the cached table is still committed. */
bool race_table_readable();
/* The race a CareerRace* is, or -1: misaligned or out of range is refused. */
int race_at_address(unsigned address);
/* A race's own name out of the string pool, or empty. `address` must be
 * readable. */
std::string_view race_name(unsigned address);
/* For log lines: the name, or "?". */
std::string_view race_log_name(unsigned address);

/* Entries in the progression log; 0 = no career loaded. */
unsigned progression_log_count();
/* The career's current stage, 0..playable_stages (playable_stages = the career finished); none
 * while the Career is unreadable or the value is not a stage. */
std::optional<unsigned> current_stage();
/* A career with a progression log is in place. */
bool career_loaded();
/* The progression-log entry for `hash` among the first `count`, or 0. */
unsigned race_progress_by_hash(unsigned hash, unsigned count);

/* The tier counter a race's win files into (ids: 0 regularWins, 1 urlWins). */
enum class win_counter { regular = 0, url = 1 };
/* The counter a race's win files into, by its raceRewardType and SUV flag;
 * none for every other race (game::race_reward). */
constexpr std::optional<win_counter> race_win_counter(unsigned char reward_type, bool suv) {
    if (reward_type == game::race_reward::regular && !suv) { return win_counter::regular; }
    if (reward_type == game::race_reward::url) { return win_counter::url; }
    return std::nullopt;
}

/* Stage `stage`'s settings record, or 0. */
unsigned stage_settings(unsigned stage);
/* Once per frame: writes the seed's goal race into each stage's settings
 * when owed (frame_hook::work::stage_goals) and a career is loaded. */
void apply_stage_goals();

} // namespace career

#endif /* NFSU2_AP_CAREER_RACES_H */
