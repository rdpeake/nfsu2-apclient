/*
 * career_races.cpp - the career's race table as the engine parsed it, the Career
 * object's readable span, the progression log's count and entries, and the
 * seed's stage goal races. A race's index is its index in the engine's
 * table, which is what the .APUNLOCK names. Everything here is the game
 * thread's.
 */
#include "career/races.h"
#include "career/race_layout.h"
#include "career/unlock_file.h"
#include "frame_hook.h"
#include "launch/connection.h"
#include "core/game_memory.h"
#include "core/log.h"
#include "lookup/game_addresses.h"

#include <array>

namespace career {

using core::log;
using core::peek_u32;
using core::pointer_ok;
using core::read_u32;
using core::readable;
namespace career_race = game::career_race;
namespace career_stage = game::career_stage;
namespace progression = game::progression;

namespace {

struct race_table {
    std::array<race, max_races> races{};
    unsigned count = 0; /* 0 while unbound or being refilled */
    unsigned base = 0;  /* the engine's array */
};
constinit race_table g_table;

/* ---- the career's static span ------------------------------------------
 * The Career object is one static in the exe's data, so every field the
 * poll reads - the stage arrays, the progression log, currentStage - is
 * readable once the image is (core::prove_image_readable), and the fields
 * are read directly rather than one VirtualQuery each. */
constexpr unsigned career_span = progression::entries + progression::capacity * progression::stride;
static_assert(career_stage::in_career + NFSU2_N_CAREER_STAGES * career_stage::size <= career_span);

/* The Career object's span is readable (an exe static: free once the image is proved). */
bool career_readable() {
    return readable(game::player_career, career_span) && readable(game::current_stage, 4);
}

} // namespace
} // namespace career

std::span<const career::race> career::races() { return {g_table.races.data(), g_table.count}; }

std::span<career::race> career::races_mutable() { return {g_table.races.data(), g_table.count}; }

std::span<career::race> career::race_slots() { return g_table.races; }

/* The engine binds the tables in its own init, once per process; a zero
 * count means it has not done so yet. */
bool career::build_race_table() {
    const unsigned base = read_u32(game::career_race_table);
    const unsigned count = read_u32(game::career_race_count);
    g_table.count = 0; /* readers stop while we refill */
    if (!pointer_ok(base)) { return false; }
    /* Refuse, do not clamp. */
    if (count == 0 || count > max_races) { return false; }
    if (!readable(base, count * career_race::stride)) { return false; }
    for (unsigned i = 0; i < count; i++) {
        const unsigned address = base + i * career_race::stride;
        g_table.races[i].address = address;
        g_table.races[i].hash = peek_u32(address + career_race::hash);
        g_table.races[i].marker = peek_u32(address + career_race::marker_hash);
    }
    g_table.base = base;
    g_table.count = count;
    return true;
}

void career::clear_race_table() { g_table.count = 0; }

bool career::race_table_readable() {
    return g_table.count && readable(g_table.base, g_table.count * career_race::stride);
}

std::string_view career::race_name(unsigned address) {
    /* The game's race names are short ids; a longer run is not one. */
    constexpr unsigned name_max = 64;
    const unsigned pool = read_u32(game::string_pool);
    if (!address || !pointer_ok(pool)) { return {}; }
    return core::readable_text(pool + core::peek_u16(address + career_race::name), name_max);
}

std::string_view career::race_log_name(unsigned address) {
    const std::string_view name = race_name(address);
    return name.empty() ? "?" : name;
}

int career::race_at_address(unsigned address) {
    if (address < g_table.base) { return -1; }
    const unsigned bytes = address - g_table.base;
    if (bytes % career_race::stride) { return -1; }

    const unsigned race = bytes / career_race::stride;
    return race < g_table.count ? static_cast<int>(race) : -1;
}

/* A career is in place once its progression log is: InitOnProfileLoad
 * zeroes the count and the save restores it, a new career gets its first
 * entry when its first race is offered. The engine appends with no bound
 * check, so a count past the array is refused rather than walked. */
unsigned career::progression_log_count() {
    static bool said;
    if (!race_table_readable() || !career_readable()) { return 0; }
    const unsigned count = peek_u32(game::player_career + progression::count);
    if (count <= progression::capacity) { return count; }
    if (!said) {
        said = true;
        log("progression: ! refused why=count count={} max={}", count, progression::capacity);
    }
    return 0;
}

std::optional<unsigned> career::current_stage() {
    if (!career_readable()) { return std::nullopt; }
    const unsigned stage = peek_u32(game::current_stage);
    if (stage > static_cast<unsigned>(playable_stages)) { return std::nullopt; }
    return stage;
}

bool career::career_loaded() { return progression_log_count() > 0; }

unsigned career::race_progress_by_hash(unsigned hash, unsigned count) {
    const unsigned progression_log = game::player_career + progression::entries;
    for (unsigned i = 0; i < count; i++) {
        const unsigned progress = progression_log + i * progression::stride;
        if (peek_u32(progress) == hash) { return progress; }
    }
    return 0;
}

/* ---- stage goal races ---------------------------------------------------
 * Stage 1 ships with goalRace == 0, which means "finish EVERY race whose
 * tier is 1". With races parked that set is whatever has been granted
 * so far, so the stage would advance early. The seed names a goal race per
 * stage (stage_goals) and it is written here. */
unsigned career::stage_settings(unsigned stage) {
    if (stage >= NFSU2_N_CAREER_STAGES) { return 0; }
    const unsigned pointer = game::stage_settings + stage * career_stage::size;
    if (!readable(pointer, 4)) { return 0; }

    const unsigned settings = read_u32(pointer);
    return (settings && readable(settings, 0x50)) ? settings : 0;
}

/* The stage settings pointers (stage[n].settings) are the Career's, so the
 * goals wait for a loaded career. */
void career::apply_stage_goals() {
    if (!frame_hook::reached(frame_hook::ready::career_loaded) ||
        !frame_hook::take(frame_hook::work::stage_goals)) {
        return;
    }
    for (int stage = 0; stage < NFSU2_N_CAREER_STAGES; stage++) {
        const int goal = launch::seed().stage_goal_race[static_cast<std::size_t>(stage)];
        if (goal < 0) { continue; }
        const unsigned settings = stage_settings(static_cast<unsigned>(stage));
        if (!settings) {
            log("stage: ! goal-unwritten stage={} why=no-settings", stage);
            continue;
        }
        if (static_cast<unsigned>(goal) >= g_table.count) {
            log("stage: ! goal-unwritten stage={} race={} why=out-of-range", stage, goal);
            continue;
        }
        const race &target = g_table.races[static_cast<std::size_t>(goal)];
        /* Already ours. */
        if (read_u32(settings + game::settings_goal_race) == target.hash) { continue; }
        /* tier != stage: the stage completes only once the race's item drops
         * it there (IncrementStageIfFinished runs on the race's own tier). */
        if (core::write_u32("goalRace", settings + game::settings_goal_race, target.hash,
                            core::write_log::failures_only)) {
            log("stage: goal stage={} race={} name={} hash=0x{:08X} tier={}", stage, goal,
                race_log_name(target.address), target.hash,
                static_cast<int>(core::peek_s8(target.address + career_race::tier)));
        }
    }
}
