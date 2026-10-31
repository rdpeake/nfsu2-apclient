/*
 * notice_queue.cpp - see notice_queue.h.
 */
#include "hud/notice_queue.h"

#include <mutex>

namespace hud {

using core::fixed_text;

namespace {

constexpr int hints_kept = 2; /* hint entries kept before they fold */

} // namespace
} // namespace hud

hud::notice_line hud::single_notice_line(network::notice_kind kind, std::string_view text,
                                         std::string_view who) {
    fixed_text<96> drawn;
    fixed_text<20> name;
    notice_line line;
    drawn.append_drawable(text);
    name.append_drawable(who);
    switch (kind) {
        case network::notice_kind::received:
            line.append("{}", drawn.view());
            if (!name.empty()) { line.append(" (from {})", name.view()); }
            break;
        case network::notice_kind::sent:
            line.append("Sent {}", drawn.view());
            if (!name.empty()) { line.append(" to {}", name.view()); }
            break;
        default:
            line.append("{}", drawn.view());
            break;
    }
    return line;
}

/* ---- one waiting entry -------------------------------------------------- */
void hud::notice_queue::waiting_notice::add_name(std::string_view who) {
    if (who.empty()) { return; }

    fixed_text<20> name;
    name.append_drawable(who);
    for (int i = 0; i < name_count; i++) {
        if (names[static_cast<std::size_t>(i)].view() == name.view()) { return; }
    }
    if (name_count < static_cast<int>(names.size())) {
        names[static_cast<std::size_t>(name_count)] = name;
        name_count++;
    }
    else { more_names = true; }
}

hud::notice_line hud::notice_queue::waiting_notice::render() const {
    if (count <= 1) {
        return single_notice_line(kind, text.view(), name_count ? names[0].view() : "");
    }

    notice_line line;
    switch (kind) {
        case network::notice_kind::received:
        case network::notice_kind::sent:
            line.append("{}{} items",
                        kind == network::notice_kind::received ? "Received " : "Sent ", count);
            if (name_count) {
                line.append("{}", kind == network::notice_kind::received ? " (" : " (to ");
                for (int i = 0; i < name_count; i++) {
                    line.append("{}{}", i ? ", " : "", names[static_cast<std::size_t>(i)].view());
                }
                if (more_names) { line.append(" and others"); }
                line.append(")");
            }
            break;
        case network::notice_kind::hint:
            line.append("{} more hints are in your Archipelago text client", count);
            break;
        default:
            line.append("{}", text.view());
            break;
    }
    return line;
}

/* ---- the queue ---------------------------------------------------------- */
unsigned hud::notice_queue::next_generation() {
    if (++last_generation_ == 0) { last_generation_ = 1; }
    return last_generation_;
}

hud::notice_queue::push_result
hud::notice_queue::push(network::notice_kind kind, std::string_view text, std::string_view who) {
    const std::lock_guard hold(lock_);
    int hints = 0;

    /* Merge into an entry of the same kind that is already waiting. */
    for (int i = 0; i < count_; i++) {
        waiting_notice &waiting = waiting_[static_cast<std::size_t>(i)];
        if (waiting.kind != kind) { continue; }
        if ((kind == network::notice_kind::received || kind == network::notice_kind::sent) &&
            !waiting.published) {
            waiting.count++;
            waiting.add_name(who);
            waiting.generation = next_generation();
            return {true, dropped_};
        }
        if (kind == network::notice_kind::game || kind == network::notice_kind::goal ||
            kind == network::notice_kind::server) {
            fixed_text<96> drawn;
            drawn.append_drawable(text);
            /* The same line twice. */
            if (waiting.text.view() == drawn.view()) { return {true, dropped_}; }
        }
        if (kind == network::notice_kind::hint) { hints++; }
    }
    if (kind == network::notice_kind::hint && hints >= hints_kept) {
        /* Fold into the last hint waiting. */
        for (int i = count_ - 1; i >= 0; i--) {
            waiting_notice &waiting = waiting_[static_cast<std::size_t>(i)];
            if (waiting.kind != network::notice_kind::hint || waiting.published) { continue; }
            waiting.count++;
            waiting.generation = next_generation();
            return {true, dropped_};
        }
    }
    if (count_ >= notices_waiting_max) {
        dropped_++;
        return {false, dropped_};
    }

    waiting_notice &added = waiting_[static_cast<std::size_t>(count_)];
    added = waiting_notice{};
    added.kind = kind;
    added.count = 1;
    added.text.append_drawable(text);
    added.add_name(who);
    added.generation = next_generation();
    count_++;
    return {true, dropped_};
}

hud::notice_queue::waiting_head hud::notice_queue::head() const {
    const std::lock_guard hold(lock_);
    waiting_head head;
    if (count_ <= 0) { return head; }
    head.generation = waiting_[0].generation;
    head.line = waiting_[0].render();
    return head;
}

unsigned hud::notice_queue::head_generation() const {
    const std::lock_guard hold(lock_);
    return count_ > 0 ? waiting_[0].generation : 0;
}

void hud::notice_queue::mark_published(unsigned generation) {
    const std::lock_guard hold(lock_);
    if (count_ > 0 && waiting_[0].generation == generation) { waiting_[0].published = true; }
}

bool hud::notice_queue::pop(unsigned generation) {
    const std::lock_guard hold(lock_);
    if (count_ <= 0 || waiting_[0].generation != generation) { return false; }

    for (int i = 1; i < count_; i++) {
        waiting_[static_cast<std::size_t>(i - 1)] = waiting_[static_cast<std::size_t>(i)];
    }
    count_--;
    return true;
}

void hud::notice_queue::clear() {
    const std::lock_guard hold(lock_);
    count_ = 0;
    dropped_ = 0;
    last_generation_ = 0;
}

int hud::notice_queue::size() const {
    const std::lock_guard hold(lock_);
    return count_;
}

std::optional<core::fixed_text<96>> hud::win_counter_line(int stage, career::win_counter counter,
                                                          std::span<const unsigned char> exist,
                                                          std::span<const unsigned char> sent,
                                                          bool room_known, bool counted) {
    const bool url = counter == career::win_counter::url;
    const char *race = url ? " URL race " : " race ";
    const char *check = url ? "URL Win" : "Race Win";
    int total = 0;
    int next = 0;
    for (std::size_t i = 0; i < exist.size() && i < sent.size(); i++) {
        if (!exist[i]) { continue; }
        total++;
        if (!next && !sent[i]) { next = static_cast<int>(i) + 1; }
    }
    if (room_known && !total) { return std::nullopt; }
    fixed_text<96> line;
    line.append("Stage {}{}", stage, race);
    if (!room_known) { line.append("counts toward {}s", check); }
    else if (!next) { line.append("has no {} check left", check); }
    else if (counted) { line.append("already counted"); }
    else { line.append("counts as {} {} of {}", check, next, total); }
    return line;
}
