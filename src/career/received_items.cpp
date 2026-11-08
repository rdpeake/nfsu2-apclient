/*
 * received_items.cpp - what the room has sent, and Cash items. Ids are matched
 * on the game thread, not on arrival: they often arrive before any profile
 * load, when the race -> item map does not exist yet.
 */
#include "career/received_items.h"
#include "career/location_checks.h"
#include "frame_hook.h"
#include "network_thread.h"
#include "launch/connection.h"
#include "core/fixed_text.h"
#include "core/game_memory.h"
#include "core/log.h"
#include "lookup/archipelago_ids.h"
#include "lookup/game_addresses.h"

namespace career {

using core::log;
using core::peek_u32;
using core::readable;
using core::write_u32;
namespace career_stage = game::career_stage;

namespace {

constinit received_item_list g_items;

} // namespace
} // namespace career

const career::received_item_list &career::items() { return g_items; }

void career::forget_items() { g_items.clear(); }

void career::on_items(std::span<const long long> item_ids, int first_index) noexcept {
    const std::size_t count = item_ids.size();
    if (!launch::seed_reached(launch::seed_level::named)) {
        log("items: ! dropped why=before-slot-data count={}", count);
        return;
    }

    const received_item_list::merge_result merge = g_items.merge(item_ids, first_index);
    if (merge.dropped) {
        core::fixed_text<160> text;
        log("items: ! dropped why=list-full count={} max={}", merge.dropped, max_items);
        text.append("{} items past this client's limit of {} were dropped.", merge.dropped,
                    max_items);
        launch::set_last_event(text.view());
    }
    log("items: received count={} index={} total={}", count, merge.at, g_items.size());
    frame_hook::owe(frame_hook::work::part_grants);
    frame_hook::owe(frame_hook::work::cash);
    if (merge.changed) { frame_hook::owe(frame_hook::work::race_items); }
}

/* == Cash items, paid once per career =================================== */
/*
 * One "Cash" item (item_base + 9000) adds slot data's `cash_item_amount` to
 * the player's cash (game::player_cash), the same way Career::CollectMoneyMarker
 * adds a pickup's value.
 *
 * Items are re-delivered on every reconnect, and one process loads and
 * reloads careers, so the question is how many Cash items THIS CAREER has
 * been paid for. That count lives inside the career, next to the cash it
 * accounts for:
 *
 *     careerStage[7].regularWins[33]  cash_magic (the ledger is present)
 *     careerStage[7].regularWins[34]  Cash items paid into this career
 *
 * The career's save round-trips all eight CareerStage records verbatim and a
 * new career zeroes them (CareerStage::Init), and nothing else reads those
 * two dwords. So cash and ledger are saved and loaded together: a reload
 * pays only what is owed, quitting without saving reverts both, and each
 * profile in a seed has its own ledger.
 *
 * The room's count is items().count_of() over the ordered list, taken when
 * the list or the seed changes (frame_hook::work::cash); the ledger is read
 * every frame, so a career loaded or reverted is paid what it is owed. A
 * ledger above the room's count takes nothing back. The grant waits for a settled stage
 * (frame_hook::ready::stage_settled): the Career object before any profile load is the
 * exe's zeroed static, and a ledger written there pays into nothing. The room's
 * own "Received: Cash" notice is the player's banner; the grant is logged.
 */
namespace career {
namespace {

constexpr unsigned cash_magic = 0x48534341u; /* "ACSH" */
/* VANILLA: start_order */
constexpr unsigned cash_ledger = game::player_career + career_stage::in_career +
                                 7u * career_stage::size + career_stage::regular_wins + 33u * 4u;

/* The room's Cash items, as last counted. Game thread. */
constinit unsigned g_cash_items = 0;

/* Cash items have arrived, the seed pays an amount, the stage is settled, and the ledger and the
 * cash are readable (exe statics: no VirtualQuery once the image is proved). */
bool cash_payable(const launch::seed_settings &seed) {
    return g_cash_items && seed.cash_amount > 0 &&
           frame_hook::reached(frame_hook::ready::stage_settled) && readable(cash_ledger, 8) &&
           readable(game::player_cash, 4);
}

/* The Cash items this career's ledger has paid. */
unsigned cash_items_paid() {
    return peek_u32(cash_ledger) == cash_magic ? peek_u32(cash_ledger + 4) : 0u;
}

} // namespace
} // namespace career

void career::cash_grant_tick() {
    const launch::seed_settings &seed = launch::seed();
    if (frame_hook::take(frame_hook::work::cash)) {
        g_cash_items = g_items.count_of(seed.item_base + ids::cash_item);
    }
    if (!cash_payable(seed)) { return; }
    const unsigned want = g_cash_items;
    const unsigned paid = cash_items_paid();
    if (want <= paid) { return; }

    const int cash = static_cast<int>(peek_u32(game::player_cash));
    const long long added = static_cast<long long>(want - paid) * seed.cash_amount;
    long long now = static_cast<long long>(cash) + added;
    if (now > 0x7FFFFFFFLL) { now = 0x7FFFFFFFLL; }
    /* The ledger first: if the cash write were refused, owing the player one
     * grant beats paying it twice. */
    const bool ledger_written =
        write_u32("cash ledger", cash_ledger, cash_magic, core::write_log::failures_only) &&
        write_u32("cash ledger", cash_ledger + 4, want, core::write_log::failures_only);
    if (!ledger_written ||
        !write_u32("cash", game::player_cash, static_cast<unsigned>(static_cast<int>(now)),
                   core::write_log::failures_only)) {
        return;
    }

    log("cash: paid items={} paid_before={} amount={} added={} cash={}->{}", want, paid,
        seed.cash_amount, added, cash, static_cast<int>(now));
}
