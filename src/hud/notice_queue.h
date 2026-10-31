/*
 * notice_queue.h - the notice queue behind the HUD banner, its rendered lines,
 * and the pin banner's win-counter line. Host-tested (tests/win32 stands in
 * for the lock's <windows.h>).
 *
 * The banner is one short line shared with the game and shown only in free
 * roam, so notices wait in a small queue and are condensed while they wait,
 * by kind (network::notice_kind):
 *   received  items received. A burst becomes one entry: one item reads
 *             "Unlocked: Stage 3 Circuit 2 (from Alice)", several read
 *             "Received 5 items (Alice, Bob)".
 *   sent      items sent to other players, condensed the same way: "Sent X to
 *             Bob" or "Sent 3 items (Bob, Carol)".
 *   hint      hints involving this slot. Two are kept; any more fold into the
 *             second as "N more hints".
 *   goal, server, game
 *             one entry each; the same text already waiting is not queued
 *             twice.
 *
 * A notice merges only into an entry that is still waiting: once an entry
 * goes up on the banner, what arrives waits behind it for the next banner, so
 * a shown item is never counted again.
 *
 * At most notices_waiting_max entries wait; a notice that can neither merge
 * nor fit is dropped and counted. Text is folded to what the banner can draw
 * (core::drawable_char): '$' and '%' become '?', '^' and a line break a
 * space, and a non-ASCII character one '?'.
 */
#ifndef NFSU2_AP_NOTICE_QUEUE_H
#define NFSU2_AP_NOTICE_QUEUE_H

#include "core/exclusive_lock.h"
#include "career/races.h"
#include "core/fixed_text.h"
#include "network_thread.h"

#include <array>
#include <optional>
#include <span>
#include <string_view>

namespace hud {

inline constexpr int notices_waiting_max = 8;
/* A rendered line: at most 127 characters. */
using notice_line = core::fixed_text<128>;

/* The line one notice renders to on its own. `text` is, for a received item
 * the whole single-item line without its sender ("Unlocked: Stage 3 Circuit
 * 2"), for a sent item the item's name, and for the rest the whole line. `who`
 * is the sender of a received item ("" for this slot's own world), the
 * receiver of a sent one, or "". */
notice_line single_notice_line(network::notice_kind kind, std::string_view text,
                               std::string_view who);

/* Any thread: it holds its own lock. */
class notice_queue {
public:
    struct push_result {
        bool queued;      /* false: dropped */
        unsigned dropped; /* dropped since the last clear */
    };
    struct waiting_head {
        unsigned generation = 0; /* 0 = the queue is empty; a waiting notice's is never 0 */
        notice_line line;
    };

    constexpr notice_queue() = default;
    notice_queue(const notice_queue &) = delete;
    notice_queue &operator=(const notice_queue &) = delete;

    push_result push(network::notice_kind kind, std::string_view text, std::string_view who);
    waiting_head head() const;
    /* The head's generation alone (0 = empty): nothing is rendered. */
    unsigned head_generation() const;
    /* The head with this generation went up on the banner: nothing merges
     * into it any more. */
    void mark_published(unsigned generation);
    /* Removes the head if its generation is still `generation`: nothing was
     * merged into it after head() rendered it. */
    bool pop(unsigned generation);
    void clear();
    int size() const;

private:
    struct waiting_notice {
        network::notice_kind kind = network::notice_kind::game;
        int count = 0;                             /* notices merged into this entry */
        unsigned generation = 0;                   /* bumped on every merge */
        core::fixed_text<96> text;                 /* the first notice's text */
        std::array<core::fixed_text<20>, 3> names; /* distinct names, in arrival order */
        int name_count = 0;
        bool more_names = false;
        bool published = false; /* on the banner: closed to merges */
        void add_name(std::string_view who);
        notice_line render() const;
    };
    unsigned next_generation();

    mutable core::exclusive_lock lock_;
    std::array<waiting_notice, notices_waiting_max> waiting_{};
    int count_ = 0;
    unsigned dropped_ = 0;
    unsigned last_generation_ = 0;
};

/* The pin banner of a race with no location of its own, whose win files into
 * one of its tier's counters (career::race_win_counter): "Stage S Race Win n"
 * or "Stage S URL Win n", at tier `stage`. `exist` and `sent` are the
 * stage's latches of that counter (index n-1 = check n); `room_known` is
 * false until the room lists its locations; `counted` = the hash is already
 * filed. None when the room has no check of that counter there. */
std::optional<core::fixed_text<96>> win_counter_line(int stage, career::win_counter counter,
                                                     std::span<const unsigned char> exist,
                                                     std::span<const unsigned char> sent,
                                                     bool room_known, bool counted);

} // namespace hud

#endif /* NFSU2_AP_NOTICE_QUEUE_H */
