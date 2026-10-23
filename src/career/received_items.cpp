/*
 * received_items.cpp - what the room has sent. Ids are matched on the game
 * thread, not on arrival: they often arrive before any profile load, when the
 * race -> item map does not exist yet.
 */
#include "career/received_items.h"
#include "career/location_checks.h"
#include "frame_hook.h"
#include "network_thread.h"
#include "launch/connection.h"
#include "core/fixed_text.h"
#include "core/log.h"

namespace career {

using core::log;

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
    if (merge.changed) { frame_hook::owe(frame_hook::work::race_items); }
}
