/*
 * connection.cpp - the game side's record of the connection that
 * network_thread.cpp reports: its status, the seed from the room's slot data
 * and its acceptance, and a session reset on Connect.
 */
#include "launch/connection.h"
#include "launch/connect_window.h"
#include "launch/launch_gate.h"
#include "frame_hook.h"
#include "network_thread.h"
#include "career/location_checks.h"
#include "career/race_layout.h"
#include "hud/hud.h"
#include "core/exclusive_lock.h"
#include "core/log.h"

#include <atomic>
#include <mutex>

namespace launch {

using core::fixed_text;
using core::log;

namespace {

/* The status and its retry count are any thread's; the texts are written by
 * three threads under text_lock. The seed is written by the client thread
 * only while the acceptance says there is none (launch::on_slot_data). */
struct connection_record {
    std::atomic<network::status> status{network::status::idle};
    std::atomic<int> retry_count{0};
    core::exclusive_lock text_lock;
    fixed_text<400> detail;
    fixed_text<160> last_event;
    bool last_event_from_status = false; /* a connect replaces the status's own text */
    seed_settings seed;
    std::atomic<seed_acceptance> acceptance{seed_acceptance::none};
};
constinit connection_record g_connection;

/* A slot data value the room may leave out, as the slotdata line logs it. */
std::string_view absent_if_empty(std::string_view value) {
    return value.empty() ? "absent" : value;
}

} // namespace
} // namespace launch

network::status launch::status() { return g_connection.status; }

int launch::retry_count() { return g_connection.retry_count; }

void launch::set_last_event(std::string_view text) {
    std::lock_guard hold(g_connection.text_lock);
    g_connection.last_event.assign("{}", text);
    g_connection.last_event_from_status = false;
}

launch::status_texts launch::status_text() {
    std::lock_guard hold(g_connection.text_lock);
    status_texts texts;
    texts.last_event = g_connection.last_event;
    texts.detail = g_connection.detail;
    texts.status = g_connection.status;
    return texts;
}

std::string_view launch::status_name(network::status status) {
    using enum network::status;
    switch (status) {
        case idle:
            return "idle";
        case connecting:
            return "connecting";
        case room_info:
            return "room-info";
        case connected:
            return "connected";
        case refused:
            return "refused";
        case bad_slot_data:
            return "bad-slot-data";
        case error:
            return "error";
        case disconnected:
            return "disconnected";
        case disabled:
            return "disabled";
    }
    return "?";
}

const launch::seed_settings &launch::seed() { return g_connection.seed; }

bool launch::seed_reached(seed_level level) noexcept {
    seed_level now = seed_level::none;
    switch (g_connection.acceptance.load()) {
        case seed_acceptance::none:
            now = seed_level::none;
            break;
        case seed_acceptance::refused:
            now = seed_level::named;
            break;
        case seed_acceptance::slot_data_ok:
            now = seed_level::accepted;
            break;
        case seed_acceptance::verified:
            now = g_connection.status == network::status::connected ? seed_level::sending
                                                                    : seed_level::verified;
            break;
    }
    return now >= level;
}

void launch::seed_layout_verdict(seed_acceptance verdict, std::string_view why) {
    seed_acceptance now = g_connection.acceptance;
    if (now == seed_acceptance::none) { return; }
    g_connection.acceptance.compare_exchange_strong(now, acceptance_after_verdict(now, verdict));
    if (verdict == seed_acceptance::refused) { on_status(network::status::bad_slot_data, why); }
}

void launch::forget_connection() {
    g_connection.acceptance = seed_acceptance::none;
    career::forget_connection();
    g_connection.retry_count = 0;
    {
        std::lock_guard hold(g_connection.text_lock);
        g_connection.detail.clear();
        g_connection.last_event.clear();
        g_connection.last_event_from_status = false;
    }
    hud::forget_connection();
}

/* A socket error or a drop counts one retry: apclientpp reconnects by itself,
 * and the window says how many times it has tried. A connect resets it. */
void launch::on_status(network::status status, std::string_view text) noexcept {
    const bool dropped =
        status == network::status::disconnected && g_connection.status != network::status::error;
    if (status == network::status::error || dropped) { g_connection.retry_count++; }
    if (status == network::status::connected) { g_connection.retry_count = 0; }
    g_connection.status = status;
    {
        std::lock_guard hold(g_connection.text_lock);
        g_connection.detail.assign("{}", text);
        if (!text.empty() && status != network::status::connecting) {
            g_connection.last_event.assign("{}", text);
            g_connection.last_event_from_status = true;
        }
        else if (status == network::status::connected && g_connection.last_event_from_status) {
            g_connection.last_event.clear();
            g_connection.last_event_from_status = false;
        }
    }
    log("status: {} text=\"{}\"", status_name(status), text);
    redraw_window();
}

/* Until this room's slot data passes, nothing is sent and nothing it sends
 * is taken. */
void launch::on_slot_data_error(std::string_view why) noexcept {
    g_connection.acceptance = seed_acceptance::none;
    on_status(network::status::bad_slot_data, why);
}

/* The seed is built whole in `next` and published only once it has passed. */
void launch::on_slot_data(const network::slot_data &slot_data) noexcept {
    const std::expected<seed_settings, refusal_text> parsed = seed_from_slot_data(slot_data);
    if (!parsed) {
        on_slot_data_error(parsed.error().view());
        return;
    }
    /* Last, because it names the files the gate looks for: only a seed that
     * passed everything else names them. */
    const std::expected<void, refusal_text> named =
        name_seed_files(slot_data.seed_hash, slot_data.save_leaf);
    if (!named) {
        on_slot_data_error(named.error().view());
        return;
    }
    const seed_settings &next = *parsed;

    /* A reconnect to the same room brings the same seed, which is not
     * rewritten under a frame that may be reading it; a different one is
     * copied while the acceptance says there is none. */
    seed_settings &seed = g_connection.seed;
    if (!(next == seed)) {
        g_connection.acceptance = seed_acceptance::none;
        seed = next;
    }
    g_connection.acceptance = seed_acceptance::slot_data_ok;

    fixed_text<network::career_stages * 12 + 1> goals;
    for (int i = 0; i < network::career_stages; i++) {
        const int race = seed.stage_goal_race[static_cast<std::size_t>(i)];
        if (race >= 0) { goals.append("{}s{}={}", goals.empty() ? "" : ",", i, race); }
    }
    log("slotdata: accepted version={} seed={} order={} race_sanity={} perf_sanity={} per_car={:d} "
        "progressive={:d} park_tier={} required_stages={} stage_exit={} auto_send={:d} "
        "cash_item={} payout_x={} "
        "hidden_races={} content_crc=0x{:08X} id_scheme=v{}/{} item_base={} location_base={} "
        "goals={}",
        slot_data.version, seed.hash, seed.race_order, slot_data.race_sanity, seed.perf_sanity,
        seed.perf_per_car, seed.perf_progressive, seed.park_tier, seed.required_stages,
        absent_if_empty(slot_data.stage_exit_checks), seed.stage_exit_auto_send, seed.cash_amount,
        slot_data.race_payout_multiplier, absent_if_empty(slot_data.hidden_races), seed.content_crc,
        slot_data.id_scheme_version, slot_data.id_scheme_hash, seed.item_base, seed.location_base,
        goals.empty() ? "none" : goals.c_str());
    if (!seed.required_stages) {
        log("slotdata: ! no-goal required_stages={} max={}", slot_data.required_stages,
            career::playable_stages);
        set_last_event("This seed has no goal stage, so the goal will never be sent.");
    }
    if (!seed.cash_amount) {
        log("slotdata: ! cash-item-empty");
        set_last_event("Cash items in this seed grant nothing.");
    }
    log("checks: held why=layout-unverified");

    frame_hook::owe(frame_hook::work::stage_goals);
    frame_hook::owe(frame_hook::work::race_items);
    frame_hook::owe(frame_hook::work::cash);
    /* The tables may already be parsed (a reconnect mid-career), in which
     * case no profile load is coming to read the layout. */
    frame_hook::owe(frame_hook::work::layout);
    on_status(network::status::connected, "");
}
