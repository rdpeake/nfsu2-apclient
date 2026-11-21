/*
 * test_client.cpp - host tests for the pure code of launch/, hud/, career/ and
 * trackers/: a seed's file and folder names (launch/seed_paths.cpp), the
 * refusal wording (launch/connection_refused.cpp), the slot data's value
 * checks (launch/slot_data.cpp), the banner's notice queue and pin counter
 * line (hud/notice_queue.cpp) with the counter a race's win files into
 * (career/races.h), the banner timing (hud/banner_timing.cpp), the
 * received-item merge (career/item_list.h), the pending part checks
 * (career/pending_part_checks.cpp), the shop's refund text
 * (parts/purchase_checks.cpp) and the trackers' state
 * (trackers/tracker_state.cpp) with its mailbox (trackers/tracker_mailbox.h); and the Win32 stub
 * the host-tested units build against (tests/win32/windows.h).
 *
 *   tests/run.sh
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <windows.h> /* tests/win32/windows.h */

#include <array>
#include <mutex>
#include <span>
#include <string>

#include "launch/seed_paths.h"
#include "launch/connection_refused.h"
#include "launch/slot_data.h"
#include "hud/notice_queue.h"
#include "hud/banner_timing.h"
#include "career/unlock_file.h"
#include "career/item_list.h"
#include "career/pending_part_checks.h"
#include "parts/purchase_checks.h"
#include "trackers/tracker_state.h"
#include "trackers/tracker_mailbox.h"
#include "lookup/timing.h"
#include "core/bounded_queue.h"
#include "core/exclusive_lock.h"
#include "core/log.h"
#include "core/fixed_text.h"

static int g_fail, g_pass;

#define CHECK(cond, ...)                                \
    do {                                                \
        if (cond) g_pass++;                             \
        else {                                          \
            g_fail++;                                   \
            printf("FAIL %s:%d: ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                        \
            printf("\n");                               \
        }                                               \
    } while (0)

/* The embedding unlock_file.cpp expects; the last line is kept for the log
 * tests. */
static std::string g_last_log_line;
void core::log_detail::write_line(std::string_view format, std::format_args args) noexcept {
    g_last_log_line = std::vformat(format, args);
}

/* ---- seed paths ----------------------------------------------------------- */
static void test_seed_paths(void) {

    /* installer.bundle_keys: GLOBAL\GLOBALB_AP_<first 8, upper case><suffix>. */
    std::optional<launch::bundle_path_text> path =
        launch::seed_bundle_path("3fa9c0d1e2b4a5f6", ".LZC", 58);
    CHECK(path && path->view() == "GLOBAL\\GLOBALB_AP_3FA9C0D1.LZC" && path->size() == 30,
          "lzc: %s", path ? path->c_str() : "-");
    path = launch::seed_bundle_path("3fa9c0d1e2b4a5f6", ".BUN", 58);
    CHECK(path && path->view() == "GLOBAL\\GLOBALB_AP_3FA9C0D1.BUN", "bun: %s",
          path ? path->c_str() : "-");
    CHECK(!launch::seed_bundle_path("3fa9c0d", ".BUN", 58), "short hash");
    CHECK(!launch::seed_bundle_path("3fa9c0dz11", ".BUN", 58), "non-hex");
    CHECK(!launch::seed_bundle_path("", ".BUN", 58), "empty hash");
    CHECK(!launch::seed_bundle_path("3fa9c0d1", ".BUN", 28), "over limit");
    CHECK(launch::seed_bundle_path("3fa9c0d1", ".BUN", 30), "at the limit");
    const std::optional<launch::seed_stem_text> stem = launch::seed_stem("ABCDEF0123");
    CHECK(stem && stem->view() == "GLOBALB_AP_ABCDEF01", "stem: %s", stem ? stem->c_str() : "-");

    /* output.save_leaf: "<slot folded>_<first 8>", one component. */
    CHECK(launch::seed_leaf_ok("Alice_3fa9c0d1", 95), "plain leaf");
    CHECK(!launch::seed_leaf_ok("", 95), "empty leaf");
    CHECK(!launch::seed_leaf_ok("a\\b", 95) && !launch::seed_leaf_ok("a/b", 95) &&
              !launch::seed_leaf_ok("c:x", 95) && !launch::seed_leaf_ok("a|b", 95),
          "separators");
    CHECK(!launch::seed_leaf_ok(".", 95) && !launch::seed_leaf_ok("..", 95) &&
              launch::seed_leaf_ok("..a", 95),
          "dot names");
    CHECK(!launch::seed_leaf_ok("abcdef", 5) && launch::seed_leaf_ok("abcde", 5), "length bound");
    CHECK(!launch::seed_leaf_ok("a\tb", 95), "control byte");

    /* WidescreenFix's CustomUserFilesDirectoryInGameDir. */
    std::optional<std::string_view> value = launch::widescreenfix_folder_value("SAVE");
    CHECK(value && *value == "SAVE", "SAVE");
    value = launch::widescreenfix_folder_value("  SAVE ; where saves go");
    CHECK(value && *value == "SAVE", "comment");
    value = launch::widescreenfix_folder_value("\"My Saves\"");
    CHECK(value && *value == "My Saves", "quotes");
    CHECK(!launch::widescreenfix_folder_value("0"), "0 = off");
    CHECK(!launch::widescreenfix_folder_value(" 0 "), "0 with spaces = off");
    CHECK(!launch::widescreenfix_folder_value("") && !launch::widescreenfix_folder_value(" ;x"),
          "empty = off");
    CHECK(launch::widescreenfix_folder_value("00"), "00 is a folder name");

    std::optional<launch::path_text> joined = launch::path_join("C:\\Games\\NFSU2", "SAVE");
    CHECK(joined && joined->view() == "C:\\Games\\NFSU2\\SAVE", "join");
    joined = launch::path_join("C:\\Games\\NFSU2\\", "SAVE");
    CHECK(joined && joined->view() == "C:\\Games\\NFSU2\\SAVE", "join trailing");
    joined = launch::path_join("C:\\Games", "D:\\Saves");
    CHECK(joined && joined->view() == "D:\\Saves", "join absolute");
    const std::string longest(launch::path_text::max_length - 5, 'a');
    joined = launch::path_join(longest, "SAVE");
    CHECK(joined && joined->size() == launch::path_text::max_length, "join at the limit");
    CHECK(!launch::path_join(longest, "SAVES"), "join overflow");
}

/* ---- core::fixed_text ---------------------------------------------------- */
static void test_fixed_text(void) {
    core::fixed_text<8> text;
    CHECK(text.empty() && text.view().empty() && !text.c_str()[0], "starts empty");
    text.append("{}-{}", 12, "ab");
    CHECK(text.view() == "12-ab" && text.size() == 5, "formats: %s", text.c_str());
    text.append("{:04X}", 0xBEEFu);
    CHECK(text.view() == "12-abBE" && text.size() == 7, "cut at 7: %s", text.c_str());
    text.append("more");
    CHECK(text.view() == "12-abBE", "full stays full: %s", text.c_str());
    text.assign("{}", static_cast<const char *>(nullptr));
    CHECK(text.view() == "(null)", "a null C string: %s", text.c_str());
    const core::fixed_text<4> cut("abcdef");
    CHECK(cut.view() == "abc" && cut.c_str()[3] == 0, "constructor cuts: %s", cut.c_str());
    text.clear();
    CHECK(text.empty() && !text.c_str()[0], "clear");

    /* As the banner draws it: '$' '%' folded, '^' and '\n' a space, a UTF-8 sequence one '?', a
     * NUL ends it. */
    core::fixed_text<16> drawn;
    drawn.append_drawable("a$b%c^d\ne");
    CHECK(drawn.view() == "a?b?c d e", "folded: %s", drawn.c_str());
    drawn.clear();
    drawn.append_drawable("Caf\xC3\xA9 x");
    CHECK(drawn.view() == "Caf? x", "one ? per sequence: %s", drawn.c_str());
    drawn.clear();
    drawn.append_drawable(std::string_view("ab\0cd", 5));
    CHECK(drawn.view() == "ab", "stops at a NUL: %s", drawn.c_str());
    drawn.clear();
    drawn.append_drawable("abcdef", 3);
    drawn.append_drawable("0123456789ABCDEFGH");
    CHECK(drawn.view() == "abc0123456789AB" && drawn.size() == 15, "kept, then cut: %s",
          drawn.c_str());
    drawn.push_back('!');
    CHECK(drawn.size() == 15, "push_back on a full text");
    core::fixed_text<4> pushed;
    pushed.push_back('x');
    pushed.push_back('y');
    CHECK(pushed.view() == "xy" && pushed == core::fixed_text<4>("xy") &&
              !(pushed == core::fixed_text<4>("x")),
          "push_back and ==: %s", pushed.c_str());
}

/* ---- notice queue -------------------------------------------------------------- */
static void head_is(hud::notice_queue &q, const char *want, int pop) {
    const hud::notice_queue::waiting_head head = q.head();
    CHECK(head.generation && head.line.view() == want, "head \"%s\", want \"%s\"",
          head.line.c_str(), want);
    if (pop) { CHECK(q.pop(head.generation), "pop \"%s\"", want); }
}

static void test_notify(void) {
    hud::notice_queue q;
    unsigned gen;
    int i;

    q.clear();
    CHECK(q.head().generation == 0 && q.head().line.empty(), "empty queue");

    /* One item: its own line; own-world items name no sender. */
    q.push(network::notice_kind::received, "Unlocked: Stage 3 Circuit 2", "Alice");
    head_is(q, "Unlocked: Stage 3 Circuit 2 (from Alice)", 1);
    q.push(network::notice_kind::received, "Unlocked: Stage 1 Sprint 4", "");
    head_is(q, "Unlocked: Stage 1 Sprint 4", 1);
    q.push(network::notice_kind::sent, "Hookshot", "Bob");
    head_is(q, "Sent Hookshot to Bob", 1);

    /* A burst condenses, naming distinct senders once, self excluded. */
    q.push(network::notice_kind::received, "Received: Cash", "Alice");
    q.push(network::notice_kind::received, "Unlocked: Stage 2 Drift 1", "Bob");
    q.push(network::notice_kind::received, "Received: Cash", "Alice");
    q.push(network::notice_kind::received, "Received: Cash", "");
    q.push(network::notice_kind::received, "Received: Cash", "Bob");
    CHECK(q.size() == 1, "one entry for the burst, %d", q.size());
    head_is(q, "Received 5 items (Alice, Bob)", 1);

    for (i = 0; i < 5; i++) {
        char who[8];
        snprintf(who, sizeof who, "P%d", i);
        q.push(network::notice_kind::sent, "Thing", who);
    }
    head_is(q, "Sent 5 items (to P0, P1, P2 and others)", 1);

    /* Order is kept between kinds, and a merge does not move an entry. */
    q.push(network::notice_kind::goal, "Alice has completed their goal", "");
    q.push(network::notice_kind::received, "Received: Cash", "Alice");
    q.push(network::notice_kind::hint, "Hint: your Stage 4 Sprint 1 is at Bob's Boss", "");
    q.push(network::notice_kind::received, "Received: Cash", "Carol");
    CHECK(q.size() == 3, "three entries, %d", q.size());
    head_is(q, "Alice has completed their goal", 1);
    head_is(q, "Received 2 items (Alice, Carol)", 1);
    head_is(q, "Hint: your Stage 4 Sprint 1 is at Bob's Boss", 1);

    /* A banner's items are never counted again: what arrives while it is up
     * waits behind it, merged. */
    q.push(network::notice_kind::received, "Received: Cash", "Alice");
    gen = q.head().generation;
    q.mark_published(gen);
    q.push(network::notice_kind::received, "Received: Cash", "Bob");
    q.push(network::notice_kind::received, "Unlocked: Stage 2 Drift 1", "Carol");
    CHECK(q.size() == 2 && q.pop(gen), "the banner's entry pops, %d", q.size());
    head_is(q, "Received 2 items (Bob, Carol)", 1);
    q.push(network::notice_kind::hint, "Hint: A", "");
    q.push(network::notice_kind::hint, "Hint: B", "");
    gen = q.head().generation;
    q.mark_published(gen);
    q.push(network::notice_kind::hint, "Hint: C", "");
    q.push(network::notice_kind::hint, "Hint: D", "");
    CHECK(q.size() == 2 && q.pop(gen), "a shown hint takes no fold, %d", q.size());
    head_is(q, "3 more hints are in your Archipelago text client", 1);

    /* A merge after the head was rendered, while it still waits, keeps it
     * queued, updated. */
    q.push(network::notice_kind::received, "Received: Cash", "Alice");
    gen = q.head().generation;
    q.push(network::notice_kind::received, "Received: Cash", "Bob");
    CHECK(!q.pop(gen) && q.size() == 1, "stale gen does not pop");
    head_is(q, "Received 2 items (Alice, Bob)", 1);

    /* Hints: two kept, the rest fold into the second. */
    q.push(network::notice_kind::hint, "Hint: A", "");
    q.push(network::notice_kind::hint, "Hint: B", "");
    q.push(network::notice_kind::hint, "Hint: C", "");
    q.push(network::notice_kind::hint, "Hint: D", "");
    CHECK(q.size() == 2, "two hint entries, %d", q.size());
    head_is(q, "Hint: A", 1);
    head_is(q, "3 more hints are in your Archipelago text client", 1);

    /* The same announcement twice waits once. */
    q.push(network::notice_kind::game, "Archipelago: +5000 cash", "");
    q.push(network::notice_kind::game, "Archipelago: +5000 cash", "");
    CHECK(q.size() == 1, "dedup, %d", q.size());
    q.pop(q.head().generation);

    /* The cap: unmergeable notices past hud::notices_waiting_max are dropped and counted;
     * mergeable ones still merge. */
    {
        hud::notice_queue::push_result pushed{};
        for (i = 0; i < hud::notices_waiting_max + 3; i++) {
            char t[16];
            snprintf(t, sizeof t, "Server: %d", i);
            pushed = q.push(network::notice_kind::server, t, "");
        }
        CHECK(q.size() == hud::notices_waiting_max && !pushed.queued && pushed.dropped == 3,
              "cap: n %d dropped %u", q.size(), pushed.dropped);
        pushed = q.push(network::notice_kind::received, "Received: Cash", "A");
        CHECK(!pushed.queued && pushed.dropped == 4, "full: new kind dropped");
        q.clear();
        pushed = q.push(network::notice_kind::game, "after clear", "");
        CHECK(q.size() == 1 && pushed.queued && pushed.dropped == 0, "clear");
        q.clear();
    }

    /* Text is folded to what the banner draws. */
    q.push(network::notice_kind::sent, "100% $Gold^", "Z\xC3\xA9lie");
    head_is(q, "Sent 100? ?Gold  to Z?lie", 1);
    {
        core::fixed_text<6> cut;
        cut.append_drawable("abcdefgh");
        CHECK(cut.view() == "abcde", "clean bound: %s", cut.c_str());
        core::fixed_text<64> kept;
        kept.append_drawable("abcdefgh", 3);
        kept.append_drawable("\x80\x81z");
        CHECK(kept.view() == "abc?z", "kept count and a lone continuation byte: %s", kept.c_str());
    }

    /* A long line stays inside the rendered buffer. */
    {
        char longt[300];
        memset(longt, 'x', sizeof longt - 1);
        longt[sizeof longt - 1] = 0;
        q.push(network::notice_kind::sent, longt, longt);
        const hud::notice_queue::waiting_head head = q.head();
        /* "Sent " + 95 of the text + " to " + 19 of the name. */
        CHECK(head.generation && head.line.size() == 5 + 95 + 4 + 19, "long line %u",
              static_cast<unsigned>(head.line.size()));
        q.pop(head.generation);
    }
}

static void test_refusal(void) {
    core::fixed_text<600> out = launch::connection_refused_text("InvalidSlot", "Alice");
    CHECK(strstr(out.c_str(), "slot \"Alice\"") && strstr(out.c_str(), "no slot by that name"),
          "%s", out.c_str());
    out = launch::connection_refused_text("InvalidPassword, InvalidGame", "Bob");
    CHECK(strstr(out.c_str(), "password is wrong") && strstr(out.c_str(), "different game"), "%s",
          out.c_str());
    out = launch::connection_refused_text("IncompatibleVersion", "x");
    CHECK(strstr(out.c_str(), "newer Archipelago client") != NULL, "%s", out.c_str());
    out = launch::connection_refused_text("InvalidItemsHandling", "x");
    CHECK(strstr(out.c_str(), "receives items") != NULL, "%s", out.c_str());
    out = launch::connection_refused_text("SomethingNew", "x");
    CHECK(strstr(out.c_str(), "Reason given: SomethingNew.") != NULL, "%s", out.c_str());
    out = launch::connection_refused_text("", "x");
    CHECK(strstr(out.c_str(), "no reason") != NULL, "%s", out.c_str());
    out = launch::connection_refused_text(" ,InvalidGame, ", "Z\xC3\xA9");
    CHECK(out.view() == "The room refused slot \"Z?\". That slot belongs to a different game.",
          "%s", out.c_str());
}

/* ---- the shop's refund dialog --------------------------------------------- */
static void test_refund_text(void) {
    using parts::purchase_checks;
    core::fixed_text<96> out =
        parts::refund_dialog_text("Sway Bars (Bob)", purchase_checks::offline);
    CHECK(out.view() == "Sway Bars (Bob): not connected, refunded.", "%s", out.c_str());
    out = parts::refund_dialog_text("Package", purchase_checks::queue_full);
    CHECK(out.view() == "Package: send queue full, refunded.", "%s", out.c_str());
    out = parts::refund_dialog_text("Sway Bars", purchase_checks::queued);
    CHECK(out.view().empty(), "%s", out.c_str());
    /* The dialog uses its text as a format: no placeholder survives a name. */
    out = parts::refund_dialog_text("100%$d off \xC3\xA9", purchase_checks::offline);
    CHECK(out.view() == "100??d off ?: not connected, refunded.", "%s", out.c_str());
    /* A name is cut at 60 characters; the reason is always whole. */
    out = parts::refund_dialog_text(std::string(80, 'x'), purchase_checks::queue_full);
    CHECK(out.view() == std::string(60, 'x') + ": send queue full, refunded.", "%s", out.c_str());
    CHECK(parts::purchase_checks_name(purchase_checks::queue_full) == "queue-full", "name");
}

/* ---- banner_step: when the banner may take a notice -------------------------- */
#define OURS 0xC01A6F63u
#define NBH  0x11111111u
static hud::banner_action banner_run(hud::banner_timer &s, hud::banner_frame &in, unsigned ms,
                                     hud::banner_action stop_on) {
    /* Steps 16 ms frames for up to `ms`, returning the first result equal to
     * stop_on (or the last result). */
    unsigned end = in.now + ms;
    hud::banner_action r = hud::banner_action::wait;
    while (in.now < end) {
        in.now += 16;
        r = s.step(in);
        if (r == stop_on) { return r; }
    }
    return r;
}

static void test_banner(void) {
    hud::banner_timer s;
    hud::banner_frame in;
    hud::banner_action r;
    in.now = 100000;
    in.our_message = OURS;
    in.hud_shows_banner = true;

    /* No widget: another channel. */
    CHECK(s.step(in) == hud::banner_action::no_widget, "no widget");

    /* Back in free roam after a load: the neighbourhood is published at once;
     * we wait out the settle time and the game's message. */
    in.widget = 0x1000;
    in.waiting_message = NBH;
    in.shown_message = 0;
    CHECK(s.step(in) == hud::banner_action::wait, "fresh widget waits");
    in.shown_message = NBH; /* the game shows it */
    r = banner_run(s, in, timing::banner_settle_ms, hud::banner_action::publish);
    CHECK(r == hud::banner_action::wait, "no publish inside settle/gap, got %d",
          static_cast<int>(r));
    r = banner_run(s, in, timing::banner_gap_ms + 100, hud::banner_action::publish);
    CHECK(r == hud::banner_action::publish, "publish once idle, got %d", static_cast<int>(r));

    /* Published and it sticks: confirmed after timing::banner_confirm_ms. */
    in.waiting_message = OURS;
    in.shown_message = 0;
    in.banners_published = 1;
    in.last_banner_tick = in.now;
    s.published(in.now, in.widget, 1);
    CHECK(s.step(in) == hud::banner_action::wait, "grace: latch not picked up yet");
    in.shown_message = OURS;
    r = banner_run(s, in, timing::banner_confirm_ms + 100, hud::banner_action::confirmed);
    CHECK(r == hud::banner_action::confirmed, "confirmed, got %d", static_cast<int>(r));
    CHECK(s.report().drawn_ms == 16 &&
              s.report().frames == 1 + (timing::banner_confirm_ms + 15) / 16,
          "drawn on the next frame, %u frames", s.report().frames);

    /* Next notice: the gap holds it back, then the game overwrites it. */
    r = banner_run(s, in, 1000, hud::banner_action::publish);
    CHECK(r == hud::banner_action::wait, "gap after a notice, got %d", static_cast<int>(r));
    r = banner_run(s, in, timing::banner_gap_ms, hud::banner_action::publish);
    CHECK(r == hud::banner_action::publish, "publish after the gap, got %d", static_cast<int>(r));
    in.shown_message = 0;
    in.banners_published = 2;
    in.last_banner_tick = in.now;
    s.published(in.now, in.widget, 2);
    in.now += 16;
    in.shown_message = OURS;
    CHECK(s.step(in) == hud::banner_action::wait, "shown");
    in.now += 16;
    in.waiting_message = NBH; /* new neighbourhood */
    CHECK(s.step(in) == hud::banner_action::lost, "overwritten by the game -> lost");
    CHECK(s.report().loss == hud::banner_loss::replaced && s.report().lost_after_ms == 32,
          "replaced after 32 ms, got %d %u", static_cast<int>(s.report().loss),
          s.report().lost_after_ms);
    in.now += 16;
    in.shown_message = NBH;
    r = banner_run(s, in, timing::banner_gap_ms - 200, hud::banner_action::publish);
    CHECK(r == hud::banner_action::wait, "retry waits the gap, got %d", static_cast<int>(r));
    r = banner_run(s, in, 400, hud::banner_action::publish);
    CHECK(r == hud::banner_action::publish, "retry after the gap, got %d", static_cast<int>(r));

    /* Hidden HUD: the widget never picks the hash up -> lost after grace. */
    in.waiting_message = OURS;
    in.shown_message = 0;
    in.banners_published = 3;
    in.last_banner_tick = in.now;
    s.published(in.now, in.widget, 3);
    r = banner_run(s, in, timing::banner_grace_ms + 100, hud::banner_action::lost);
    CHECK(r == hud::banner_action::lost && s.report().loss == hud::banner_loss::undrawn,
          "never drawn -> lost, got %d %d", static_cast<int>(r), static_cast<int>(s.report().loss));

    /* A pin banner of ours replaces the notice -> lost. */
    in.last_banner_tick = 0;
    r = banner_run(s, in, timing::banner_gap_ms + 100, hud::banner_action::publish);
    CHECK(r == hud::banner_action::publish, "publish again, got %d", static_cast<int>(r));
    in.banners_published = 4;
    in.last_banner_tick = in.now;
    in.shown_message = OURS;
    s.published(in.now, in.widget, 4);
    in.now += 16;
    CHECK(s.step(in) == hud::banner_action::wait, "ours");
    in.banners_published = 5;
    in.now += 16;
    CHECK(s.step(in) == hud::banner_action::lost, "pin banner replaced it -> lost");
    CHECK(s.report().loss == hud::banner_loss::ours, "lost to our own banner, got %d",
          static_cast<int>(s.report().loss));

    /* A loading-screen stall restarts the settle time, even on the same
     * widget pointer. */
    in.last_banner_tick = 0;
    in.waiting_message = NBH;
    in.shown_message = NBH;
    r = banner_run(s, in, timing::banner_gap_ms + 100, hud::banner_action::publish);
    CHECK(r == hud::banner_action::publish, "idle, got %d", static_cast<int>(r));
    in.now += 5000; /* loading screen */
    CHECK(s.step(in) == hud::banner_action::wait, "stall -> settle again");
    r = banner_run(s, in, timing::banner_settle_ms - 100, hud::banner_action::publish);
    CHECK(r == hud::banner_action::wait, "inside settle after stall, got %d", static_cast<int>(r));
    r = banner_run(s, in, 200, hud::banner_action::publish);
    CHECK(r == hud::banner_action::publish, "after settle, got %d", static_cast<int>(r));

    /* A pending game message (msg != latch) always waits. */
    in.waiting_message = 0x22222222u;
    r = banner_run(s, in, 10000, hud::banner_action::publish);
    CHECK(r == hud::banner_action::wait, "game message pending, got %d", static_cast<int>(r));
}

/* The draw gate: never publish into a hidden banner; a banner hidden while
 * in flight is lost and retried. */
static void test_banner_gate(void) {
    hud::banner_timer s;
    hud::banner_frame in;
    hud::banner_action r;
    int published = 0;
    unsigned end;
    in.now = 100000;
    in.our_message = OURS;
    in.widget = 0x1000;
    in.waiting_message = NBH;
    in.shown_message = NBH;
    in.hud_shows_banner = false;
    end = in.now + 60000;
    while (in.now < end) {
        in.now += 16;
        if (s.step(in) == hud::banner_action::publish) { published++; }
    }
    CHECK(!published, "a closed gate never publishes, got %d", published);

    in.hud_shows_banner = true;
    r = banner_run(s, in, timing::banner_settle_ms - 100, hud::banner_action::publish);
    CHECK(r == hud::banner_action::wait, "settles after the gate opens, got %d",
          static_cast<int>(r));
    r = banner_run(s, in, 200, hud::banner_action::publish);
    CHECK(r == hud::banner_action::publish, "publishes once settled, got %d", static_cast<int>(r));

    in.waiting_message = OURS;
    in.shown_message = 0;
    in.banners_published = 1;
    in.last_banner_tick = in.now;
    s.published(in.now, in.widget, 1);
    in.now += 16;
    in.shown_message = OURS;
    CHECK(s.step(in) == hud::banner_action::wait, "drawn");
    in.now += 400;
    in.hud_shows_banner = false;
    CHECK(s.step(in) == hud::banner_action::lost, "hidden in flight -> lost");
    CHECK(s.report().loss == hud::banner_loss::hidden && s.report().lost_after_ms == 416,
          "hidden after 416 ms, got %d %u", static_cast<int>(s.report().loss),
          s.report().lost_after_ms);

    in.hud_shows_banner = true;
    in.last_banner_tick = 0;
    r = banner_run(s, in, timing::banner_settle_ms + timing::banner_gap_ms,
                   hud::banner_action::publish);
    CHECK(r == hud::banner_action::publish, "retried once shown again, got %d",
          static_cast<int>(r));
    in.banners_published = 2;
    s.published(in.now, in.widget, 2);
    in.now += 16;
    in.widget = 0x2000;
    CHECK(s.step(in) == hud::banner_action::lost && s.report().loss == hud::banner_loss::rebuilt,
          "rebuilt widget, got %d", static_cast<int>(s.report().loss));
    CHECK(hud::banner_loss_text(hud::banner_loss::hidden) == "hud-hidden", "reason text");
}

/* ---- the pin banner of a counter-only race --------------------------- */
static void line_is(const std::optional<core::fixed_text<96>> &got, const char *want) {
    CHECK(got && got->view() == want, "got \"%s\", want \"%s\"", got ? got->c_str() : "(none)",
          want);
}

static void test_pin_counter(void) {
    unsigned char exist[35], sent[35];
    int i;
    std::optional<core::fixed_text<96>> line;

    using career::win_counter;
    namespace reward = game::race_reward;
    static_assert(career::race_win_counter(reward::url, false) == win_counter::url, "URL race");
    static_assert(career::race_win_counter(reward::url, true) == win_counter::url,
                  "URL ignores the SUV flag");
    static_assert(career::race_win_counter(reward::regular, false) == win_counter::regular,
                  "regular race");
    static_assert(!career::race_win_counter(reward::regular, true), "SUV race files nowhere");
    static_assert(!career::race_win_counter(reward::sponsor, false),
                  "sponsor race: slots, not a counter");
    static_assert(!career::race_win_counter(reward::dday, false), "DDay pair files nowhere");

    /* Stage 3 URL Win 1..6 exist, 1..3 sent. */
    memset(exist, 0, sizeof exist);
    memset(sent, 0, sizeof sent);
    for (i = 0; i < 6; i++) { exist[i] = 1; }
    for (i = 0; i < 3; i++) { sent[i] = 1; }
    line = hud::win_counter_line(3, career::win_counter::url, exist, sent, true, false);
    CHECK(line.has_value(), "written");
    line_is(line, "Stage 3 URL race counts as URL Win 4 of 6");
    line = hud::win_counter_line(3, career::win_counter::url, exist, sent, true, true);
    line_is(line, "Stage 3 URL race already counted");
    line = hud::win_counter_line(3, career::win_counter::url, exist, sent, false, false);
    line_is(line, "Stage 3 URL race counts toward URL Wins");
    for (i = 0; i < 6; i++) { sent[i] = 1; }
    line = hud::win_counter_line(3, career::win_counter::url, exist, sent, true, false);
    line_is(line, "Stage 3 URL race has no URL Win check left");
    line = hud::win_counter_line(3, career::win_counter::url, exist, sent, true, true);
    line_is(line, "Stage 3 URL race has no URL Win check left");

    /* Regular wins: 10 exist, the first unsent is 8. */
    memset(exist, 0, sizeof exist);
    memset(sent, 0, sizeof sent);
    for (i = 0; i < 10; i++) { exist[i] = 1; }
    for (i = 0; i < 7; i++) { sent[i] = 1; }
    line = hud::win_counter_line(2, career::win_counter::regular, exist, sent, true, false);
    line_is(line, "Stage 2 race counts as Race Win 8 of 10");

    /* The room lists no check on the counter: nothing written. */
    memset(exist, 0, sizeof exist);
    line = hud::win_counter_line(4, career::win_counter::url, exist, sent, true, false);
    CHECK(!line, "no check on the counter -> none");

    /* None sent: the first check is next. */
    for (i = 0; i < 6; i++) { exist[i] = 1; }
    memset(sent, 0, sizeof sent);
    line = hud::win_counter_line(3, career::win_counter::url, exist, sent, true, false);
    line_is(line, "Stage 3 URL race counts as URL Win 1 of 6");
}

/* ---- the received-item merge ----------------------------------------------- */
static void test_item_list(void) {
    static career::item_list<8> list;
    const long long first[3] = {11, 12, 13};
    const long long more[2] = {14, 15};
    const long long restate[5] = {11, 12, 13, 14, 15};
    const long long other[1] = {99};
    const long long late[2] = {17, 18};
    const long long six[6] = {1, 2, 3, 4, 5, 6};
    const long long overflow[4] = {21, 22, 23, 24};
    career::item_list<8>::merge_result m;

    m = list.merge(first, 0);
    CHECK(list.size() == 3 && list.at(0) == 11 && list.at(2) == 13 && m.changed && m.at == 0 &&
              !m.dropped,
          "first packet");
    m = list.merge(more, 3);
    CHECK(list.size() == 5 && list.at(4) == 15 && m.changed && m.at == 3, "next index appends");
    /* A reconnect restates the list from 0: nothing changes, the count stays. */
    m = list.merge(restate, 0);
    CHECK(list.size() == 5 && !m.changed, "restate is no change");
    m = list.merge(first, 0);
    CHECK(list.size() == 5 && !m.changed && list.at(4) == 15,
          "a shorter restate never shortens the list");
    /* An index the room says it sent differently is overwritten in place. */
    m = list.merge(other, 1);
    CHECK(list.size() == 5 && list.at(1) == 99 && m.changed, "in-place change");
    /* -1: the sender could not say, so it appends. */
    m = list.merge(other, -1);
    CHECK(list.size() == 6 && list.at(5) == 99 && m.at == 5 && m.changed, "negative index appends");
    CHECK(list.received(99) && list.count_of(99) == 2 && !list.received(98) &&
              list.count_of(11) == 1,
          "lookups");
    /* A forward gap holds 0 until the room fills it. */
    m = list.merge(std::span<const long long>(late, 1), 7);
    CHECK(list.size() == 8 && list.at(6) == 0 && list.at(7) == 17 && m.changed && !m.dropped,
          "forward gap");
    m = list.merge(late, 7);
    CHECK(list.size() == 8 && m.dropped == 1 && list.at(7) == 17, "past capacity dropped");
    list.clear();
    CHECK(list.size() == 0 && !list.received(11), "clear");
    list.merge(six, 0);
    m = list.merge(overflow, 6);
    CHECK(list.size() == 8 && m.dropped == 2 && list.at(6) == 21 && list.at(7) == 22,
          "partial overflow");
}

/* ---- the slot data's value checks ----------------------------------------- */
static network::slot_data slot_data_good(void) {
    static const int goals[8] = {-1, 40, 80, -1, -1, -1, -1, -1};
    network::slot_data sd;
    sd.version = network::slot_data_version;
    sd.park_tier = 6;
    sd.required_stages = 6;
    sd.race_order = "shuffled";
    sd.seed_hash = "3fa9c0d1e2b4a5f6";
    sd.save_leaf = "Alice_3fa9c0d1";
    sd.content_crc = 0x12345678u;
    sd.goals = goals;
    sd.stage_exit_checks = "auto_send";
    sd.perf_sanity = "per_car";
    sd.perf_progressive = 2;
    sd.cash_item_amount = 5000;
    sd.item_base = 1000;
    sd.location_base = 2000;
    return sd;
}

/* seed_from_slot_data's answer, both sides kept for the checks below. */
struct slot_parse {
    bool ok = false;
    launch::seed_settings seed;
    launch::refusal_text why;
};
static slot_parse parse_slot_data(const network::slot_data &sd) {
    const std::expected<launch::seed_settings, launch::refusal_text> parsed =
        launch::seed_from_slot_data(sd);
    return parsed ? slot_parse{true, *parsed, {}} : slot_parse{false, {}, parsed.error()};
}

static void test_slot_data(void) {
    slot_parse p;
    network::slot_data sd = slot_data_good();

    CHECK((p = parse_slot_data(sd)).ok, "good slot data: %s", p.why.c_str());
    CHECK(p.seed.park_tier == 6 && p.seed.required_stages == 6 &&
              p.seed.content_crc == 0x12345678u && p.seed.item_base == 1000 &&
              p.seed.location_base == 2000,
          "values");
    CHECK(p.seed.perf_on && p.seed.perf_per_car && p.seed.perf_progressive &&
              p.seed.cash_amount == 5000 && p.seed.stage_exit_auto_send,
          "flags");
    CHECK(p.seed.stage_goal_race[0] == -1 && p.seed.stage_goal_race[1] == 40, "goals");
    CHECK(p.seed.hash.view() == "3fa9c0d1e2b4a5f6" && p.seed.race_order.view() == "shuffled",
          "strings");

    CHECK(launch::acceptance_after_verdict(launch::seed_acceptance::slot_data_ok,
                                           launch::seed_acceptance::verified) ==
              launch::seed_acceptance::verified,
          "verdict verifies");
    CHECK(launch::acceptance_after_verdict(launch::seed_acceptance::slot_data_ok,
                                           launch::seed_acceptance::refused) ==
              launch::seed_acceptance::refused,
          "verdict refuses");
    CHECK(launch::acceptance_after_verdict(launch::seed_acceptance::verified,
                                           launch::seed_acceptance::refused) ==
              launch::seed_acceptance::refused,
          "verified then refused");
    CHECK(launch::acceptance_after_verdict(launch::seed_acceptance::refused,
                                           launch::seed_acceptance::verified) ==
              launch::seed_acceptance::refused,
          "refused stays refused");
    CHECK(launch::acceptance_after_verdict(launch::seed_acceptance::none,
                                           launch::seed_acceptance::verified) ==
              launch::seed_acceptance::none,
          "no slot data stays none");
    sd.version = network::slot_data_version - 1;
    CHECK(!(p = parse_slot_data(sd)).ok && strstr(p.why.c_str(), "older than the mod"),
          "old version: %s", p.why.c_str());
    sd = slot_data_good();
    sd.park_tier = 10;
    CHECK(!(p = parse_slot_data(sd)).ok, "park tier 10");
    sd = slot_data_good();
    sd.location_base = 0;
    CHECK(!(p = parse_slot_data(sd)).ok, "zero location base");
    sd = slot_data_good();
    sd.perf_sanity = std::nullopt;
    CHECK(!(p = parse_slot_data(sd)).ok, "perf_sanity absent");
    sd.perf_sanity = "per_slot";
    CHECK(!(p = parse_slot_data(sd)).ok && strstr(p.why.c_str(), "\"per_slot\""),
          "perf_sanity unknown: %s", p.why.c_str());
    sd.perf_sanity = "off";
    CHECK((p = parse_slot_data(sd)).ok && !p.seed.perf_on && !p.seed.perf_per_car, "perf off");
    sd.perf_sanity = "career";
    CHECK((p = parse_slot_data(sd)).ok && p.seed.perf_on && !p.seed.perf_per_car, "perf career");

    /* Out of range is not refused: no goal, no Cash. */
    sd = slot_data_good();
    sd.required_stages = 7;
    sd.cash_item_amount = -1;
    sd.stage_exit_checks = "sometimes";
    CHECK((p = parse_slot_data(sd)).ok && !p.seed.required_stages && !p.seed.cash_amount &&
              !p.seed.stage_exit_auto_send,
          "out of range becomes 0");
    sd.required_stages = 0;
    sd.goals = {};
    sd.stage_exit_checks = {};
    CHECK((p = parse_slot_data(sd)).ok && !p.seed.required_stages &&
              p.seed.stage_goal_race[1] == -1 && p.seed.stage_goal_race[7] == -1,
          "absent goals");
    /* An unknown perf_sanity is quoted as kept: 31 characters. */
    const std::string long_sanity(500, 'p');
    sd.perf_sanity = long_sanity.c_str();
    CHECK(!(p = parse_slot_data(sd)).ok &&
              strstr(p.why.c_str(), (std::string(31, 'p') + "\" is").c_str()),
          "kept value: %s", p.why.c_str());
}

/* ---- the trackers' state ------------------------------------------------- */
static trackers::poll_reading tracker_reading_career(void) {
    trackers::poll_reading reading;
    reading.now = 100000;
    reading.publishable = 1;
    reading.stored_read = 1;
    reading.career.stage = 2;
    reading.career.signed_sponsor[2] = 0xADB1E2C3u;
    reading.career.dvds_required[2] = 1;
    reading.career.covers_done[2] = 1;
    reading.career.covers_total[2] = 5;
    reading.offers.offered_count = 2;
    reading.offers.offered[0] = 12;
    reading.offers.offered[1] = 40;
    reading.offers.unoffered_count = 1;
    reading.offers.unoffered[0] = 33;
    reading.live.activity = trackers::player_activity::free_roam;
    reading.live.neighbourhood = 0x8D5BF3A1u;
    reading.live.race = -1;
    reading.live.has_car = 1;
    reading.live.car = 0x2D7C9B5Du;
    reading.live.star_hundredths = 139;
    reading.live.suv = false;
    reading.live.cash = 12000;
    return reading;
}

static void test_tracker_keys_and_shapes(void) {
    static trackers::publish_state state;
    trackers::poll_reading reading = tracker_reading_career();
    trackers::step_output output;

    CHECK(trackers::key_name(0, 3, trackers::stored_key::career).view() == "nfsu2_0_3_career",
          "career key");
    CHECK(trackers::key_name(1, 12, trackers::stored_key::offers).view() == "nfsu2_1_12_offers",
          "offers key");
    CHECK(trackers::key_name(0, 3, trackers::stored_key::live).view() == "nfsu2_0_3_live",
          "live key");
    CHECK(trackers::stored_key_of(2) == trackers::stored_key::live &&
              !trackers::stored_key_of(network::tracker_keys) && !trackers::stored_key_of(-1),
          "the network thread's key numbers");

    trackers::step(state, reading, output);
    CHECK(output.changed(trackers::stored_key::career) &&
              output.changed(trackers::stored_key::offers) &&
              output.changed(trackers::stored_key::live),
          "first step sets every key");
    /* The hashes are above 2^31 and go out unsigned. */
    CHECK(!strcmp(state.value(trackers::stored_key::career).text.c_str(),
                  "{\"stage\":2,\"sponsors\":{\"2\":2914116291},\"dvds\":{\"2\":[0,1]},\"covers\":{"
                  "\"2\":[1,5]}}"),
          "career %s", state.value(trackers::stored_key::career).text.c_str());
    CHECK(!strcmp(state.value(trackers::stored_key::offers).text.c_str(),
                  "{\"offered\":[12,40],\"unoffered\":[33],\"blocked\":null}"),
          "offers %s", state.value(trackers::stored_key::offers).text.c_str());
    CHECK(!strcmp(state.value(trackers::stored_key::live).text.c_str(),
                  "{\"act\":\"free_roam\",\"nbh\":2371613601,\"race\":null,\"car\":763140957,"
                  "\"stars\":1.39,\"suv\":false,\"cash\":12000}"),
          "live %s", state.value(trackers::stored_key::live).text.c_str());

    reading.offers.blocked = "a D-Day step is active";
    reading.live.activity = trackers::player_activity::front_end;
    reading.live.neighbourhood = 0;
    reading.live.has_car = 0;
    reading.live.star_hundredths = std::nullopt;
    reading.live.suv = std::nullopt;
    reading.live.race = 7;
    reading.now += timing::stored_compare_ms;
    trackers::step(state, reading, output);
    CHECK(!output.changed(trackers::stored_key::career) &&
              output.changed(trackers::stored_key::offers),
          "only what changed");
    CHECK(
        !strcmp(state.value(trackers::stored_key::offers).text.c_str(),
                "{\"offered\":[12,40],\"unoffered\":[33],\"blocked\":\"a D-Day step is active\"}"),
        "blocked %s", state.value(trackers::stored_key::offers).text.c_str());
    CHECK(
        !strcmp(state.value(trackers::stored_key::live).text.c_str(),
                "{\"act\":\"front_end\",\"nbh\":2371613601,\"race\":7,\"car\":null,\"stars\":null,"
                "\"suv\":null,\"cash\":12000}"),
        "live nulls %s", state.value(trackers::stored_key::live).text.c_str());

    /* Read and compared at most once a second: the change waits for the next comparison. */
    reading.live.cash = 13000;
    reading.now += 10;
    CHECK(!trackers::stored_due(state, reading.now), "not due inside the second");
    reading.stored_read = 0;
    trackers::step(state, reading, output);
    CHECK(!output.changed(trackers::stored_key::live), "nothing compared without a read");
    reading.now += timing::stored_compare_ms;
    CHECK(trackers::stored_due(state, reading.now), "due after the second");
    reading.stored_read = 1;
    trackers::step(state, reading, output);
    CHECK(output.changed(trackers::stored_key::live) &&
              strstr(state.value(trackers::stored_key::live).text.c_str(), "\"cash\":13000"),
          "live after the second");
}

/* The live key's rating goes out with two decimals from hundredths, the SUV flag as a JSON bool. */
static void test_tracker_live_car_rating(void) {
    struct rating_case {
        int hundredths;
        const char *json;
    };
    static const rating_case cases[] = {{0, "\"stars\":0.00,"},
                                        {5, "\"stars\":0.05,"},
                                        {139, "\"stars\":1.39,"},
                                        {302, "\"stars\":3.02,"},
                                        {1000, "\"stars\":10.00,"}};
    for (const rating_case &rating : cases) {
        static trackers::publish_state state;
        state = {};
        trackers::poll_reading reading = tracker_reading_career();
        trackers::step_output output;
        reading.live.star_hundredths = rating.hundredths;
        reading.live.suv = true;
        trackers::step(state, reading, output);
        const char *live = state.value(trackers::stored_key::live).text.c_str();
        CHECK(strstr(live, rating.json) && strstr(live, "\"suv\":true,"), "rating %d %s",
              rating.hundredths, live);
    }

    static trackers::publish_state state;
    trackers::poll_reading reading = tracker_reading_career();
    trackers::step_output output;
    trackers::step(state, reading, output);
    reading.live.star_hundredths = 140;
    reading.now += timing::stored_compare_ms;
    trackers::step(state, reading, output);
    CHECK(output.changed(trackers::stored_key::live) &&
              strstr(state.value(trackers::stored_key::live).text.c_str(), "\"stars\":1.40,"),
          "a rating change changes the live key %s",
          state.value(trackers::stored_key::live).text.c_str());
    reading.live.suv = true;
    reading.now += timing::stored_compare_ms;
    trackers::step(state, reading, output);
    CHECK(output.changed(trackers::stored_key::live) &&
              strstr(state.value(trackers::stored_key::live).text.c_str(), "\"suv\":true,"),
          "an SUV change changes the live key");
}

static void test_tracker_gating_and_reconnect(void) {
    static trackers::publish_state state;
    trackers::poll_reading reading = tracker_reading_career();
    trackers::step_output output;
    unsigned sent;

    /* Before the stage settles or the seed is verified, nothing at all. */
    reading.publishable = 0;
    reading.in_world = 1;
    reading.race.running = 1;
    trackers::step(state, reading, output);
    CHECK(!output.changed(trackers::stored_key::career) && !output.bounce_count &&
              !state.value(trackers::stored_key::career).version,
          "held while not publishable");
    CHECK(!state.value(trackers::stored_key::career).due(0), "nothing due before the first value");

    reading.publishable = 1;
    trackers::step(state, reading, output);
    CHECK(state.value(trackers::stored_key::career).due(0), "due once set");
    sent = state.value(trackers::stored_key::career).version;
    CHECK(!state.value(trackers::stored_key::career).due(sent), "not due once sent");
    trackers::step(state, reading, output);
    CHECK(!output.changed(trackers::stored_key::career) &&
              !state.value(trackers::stored_key::career).due(sent),
          "an unchanged career is not due");
    /* A reconnect resets the sent version: every value is due again. */
    CHECK(state.value(trackers::stored_key::career).due(0) &&
              state.value(trackers::stored_key::live).due(0),
          "due again after a reconnect");
    reading.career.stage = 3;
    trackers::step(state, reading, output);
    CHECK(output.changed(trackers::stored_key::career) &&
              state.value(trackers::stored_key::career).due(sent),
          "a change is due");
}

static void test_tracker_position(void) {
    static trackers::publish_state state;
    trackers::poll_reading reading = tracker_reading_career();
    trackers::step_output output;

    trackers::step(state, reading, output);
    CHECK(!output.bounce_count, "no position outside the world");
    reading.in_world = 1;
    reading.position.x = 100;
    reading.position.y = -200;
    reading.position.z = 5;
    reading.position.heading = 16384;
    reading.position.speed_tenths = 254;
    trackers::step(state, reading, output);
    CHECK(output.bounce_count == 1 && output.bounces[0].kind == trackers::bounce_kind::position &&
              !strcmp(output.bounces[0].text.c_str(),
                      "{\"type\":\"nfsu2_pos\",\"p\":[100,-200,5],\"h\":90,\"v\":254}"),
          "first position %s", output.bounces[0].text.c_str());

    /* Moved far, but inside the 5 s clock. */
    reading.position.x += 500;
    reading.now += timing::position_bounce_ms - 1;
    trackers::step(state, reading, output);
    CHECK(!output.bounce_count, "held inside 5 s");
    reading.now += 1;
    trackers::step(state, reading, output);
    CHECK(output.bounce_count == 1, "sent at 5 s");

    /* Inside the deadband: 9 units and 22.4 degrees. */
    reading.position.x += 9;
    reading.position.heading += trackers::turned - 1;
    reading.now += timing::position_bounce_ms;
    trackers::step(state, reading, output);
    CHECK(!output.bounce_count, "inside the deadband");
    reading.position.x += 1;
    trackers::step(state, reading, output);
    CHECK(output.bounce_count == 1, "10 units moved");
    /* A turn across the wrap, 0xF800 -> 0x0800, is 4096. */
    reading.now += timing::position_bounce_ms;
    reading.position.heading = 0xF800;
    trackers::step(state, reading, output);
    reading.now += timing::position_bounce_ms;
    reading.position.heading = 0x0800;
    trackers::step(state, reading, output);
    CHECK(output.bounce_count == 1 && strstr(output.bounces[0].text.c_str(), "\"h\":11"),
          "turn across the wrap %s", output.bounces[0].text.c_str());
}

/* A career race at its green light: leg 1 of 1, two laps, four racers. */
static trackers::poll_reading tracker_reading_race(void) {
    trackers::poll_reading reading = tracker_reading_career();
    reading.in_world = 1;
    reading.race.running = 1;
    reading.race.kind = trackers::race_kind::split_lines;
    reading.race.race = 51;
    reading.race.leg = 1;
    reading.race.legs = 1;
    reading.race.laps = 2;
    reading.race.highest_split = -1;
    reading.race.lap_ms = -1;
    reading.race.place = 3;
    reading.race.racers = 4;
    reading.race.result = trackers::racer_result::racing;
    return reading;
}

/* The race bounces of one step, the position left out. */
static int race_bounces(const trackers::step_output &output, const char **first,
                        const char **second) {
    int count = 0;
    *first = "";
    *second = "";
    for (int i = 0; i < output.bounce_count; i++) {
        const trackers::bounce &sent = output.bounces[static_cast<std::size_t>(i)];
        if (sent.kind == trackers::bounce_kind::position) { continue; }
        if (count == 0) { *first = sent.text.c_str(); }
        if (count == 1) { *second = sent.text.c_str(); }
        count++;
    }
    return count;
}

static void test_tracker_race(void) {
    static trackers::publish_state state;
    trackers::poll_reading reading = tracker_reading_race();
    trackers::step_output output;
    const char *first;
    const char *second;

    trackers::step(state, reading, output);
    CHECK(race_bounces(output, &first, &second) == 1 &&
              !strcmp(first, "{\"type\":\"nfsu2_race\",\"phase\":\"start\",\"race\":51,\"leg\":1,"
                             "\"legs\":1,\"laps\":2}"),
          "start %s", first);
    trackers::step(state, reading, output);
    CHECK(!race_bounces(output, &first, &second), "no split yet");

    reading.race.highest_split = 1;
    reading.race.split_ms = 20500;
    trackers::step(state, reading, output);
    CHECK(race_bounces(output, &first, &second) == 1 &&
              !strcmp(first, "{\"type\":\"nfsu2_race\",\"phase\":\"split\",\"race\":51,\"leg\":1,"
                             "\"legs\":1,\"lap\":0,"
                             "\"line\":1,\"t_ms\":20500,\"place\":3,\"of\":4}"),
          "split %s", first);
    trackers::step(state, reading, output);
    CHECK(!race_bounces(output, &first, &second), "the same split once");

    /* Lap 1's line 0, the lap line. */
    reading.race.highest_split = 5;
    reading.race.lap_ms = 61000;
    trackers::step(state, reading, output);
    CHECK(race_bounces(output, &first, &second) == 1 && strstr(first, "\"lap\":1,\"line\":0,") &&
              strstr(first, "\"lap_ms\":61000}"),
          "lap split %s", first);

    /* A restart: the counter falls at the green light, and the attempt ends. */
    reading.race.highest_split = -1;
    trackers::step(state, reading, output);
    CHECK(
        race_bounces(output, &first, &second) == 2 &&
            !strcmp(first,
                    "{\"type\":\"nfsu2_race\",\"phase\":\"ended\",\"race\":51,\"leg\":1,\"legs\":1,"
                    "\"reason\":\"abandoned\"}") &&
            strstr(second, "\"phase\":\"start\""),
        "restart %s %s", first, second);
}

/* The last split and the finish land in one poll: both are sent. */
static void test_tracker_split_and_finish(void) {
    static trackers::publish_state state;
    trackers::poll_reading reading = tracker_reading_race();
    trackers::step_output output;
    const char *first;
    const char *second;

    reading.race.laps = 1;
    trackers::step(state, reading, output);
    reading.race.highest_split = 2;
    trackers::step(state, reading, output);
    reading.race.highest_split = 3;
    reading.race.split_ms = 36310;
    reading.race.result = trackers::racer_result::finished;
    reading.race.finishing_place = 1;
    reading.race.finish_ms = 36310;
    trackers::step(state, reading, output);
    CHECK(race_bounces(output, &first, &second) == 2 && strstr(first, "\"phase\":\"split\"") &&
              strstr(first, "\"line\":3") &&
              !strcmp(
                  second,
                  "{\"type\":\"nfsu2_race\",\"phase\":\"finish\",\"race\":51,\"leg\":1,\"legs\":1,"
                  "\"place\":1,\"t_ms\":36310}"),
          "split and finish %s %s", first, second);
    trackers::step(state, reading, output);
    CHECK(!race_bounces(output, &first, &second), "finish once");
    /* The results screen, then the race stops: nothing more. */
    reading.race.running = 0;
    trackers::step(state, reading, output);
    CHECK(!race_bounces(output, &first, &second), "no end after a finish");
}

/* A two-leg race: the first leg ends with leg_finish, the last with finish. */
static void test_tracker_legs(void) {
    static trackers::publish_state state;
    trackers::poll_reading reading = tracker_reading_race();
    trackers::step_output output;
    const char *first;
    const char *second;

    reading.race.legs = 2;
    reading.race.laps = 1;
    trackers::step(state, reading, output);
    CHECK(race_bounces(output, &first, &second) == 1 &&
              strstr(first, "\"leg\":1,\"legs\":2,\"laps\":1}"),
          "leg 1 start %s", first);
    reading.race.result = trackers::racer_result::finished;
    reading.race.finishing_place = 1;
    reading.race.finish_ms = 41690;
    trackers::step(state, reading, output);
    CHECK(race_bounces(output, &first, &second) == 1 &&
              !strcmp(first, "{\"type\":\"nfsu2_race\",\"phase\":\"leg_finish\",\"race\":51,"
                             "\"leg\":1,\"legs\":2,"
                             "\"place\":1,\"t_ms\":41690}"),
          "leg_finish %s", first);

    /* The load between the legs, then leg 2. */
    reading.race.running = 0;
    trackers::step(state, reading, output);
    CHECK(!race_bounces(output, &first, &second), "nothing between the legs");
    reading = tracker_reading_race();
    reading.race.leg = 2;
    reading.race.legs = 2;
    reading.race.laps = 1;
    trackers::step(state, reading, output);
    CHECK(race_bounces(output, &first, &second) == 1 && strstr(first, "\"phase\":\"start\"") &&
              strstr(first, "\"leg\":2,\"legs\":2"),
          "leg 2 start %s", first);
    /* The leg pointer may move on before the finish is seen: the start's leg is kept. */
    reading.race.leg = 3;
    reading.race.result = trackers::racer_result::finished;
    reading.race.finishing_place = 2;
    reading.race.finish_ms = 61720;
    trackers::step(state, reading, output);
    CHECK(race_bounces(output, &first, &second) == 1 &&
              !strcmp(
                  first,
                  "{\"type\":\"nfsu2_race\",\"phase\":\"finish\",\"race\":51,\"leg\":2,\"legs\":2,"
                  "\"place\":2,\"t_ms\":61720}"),
          "finish %s", first);
}

/* A drift is won on points: the finish has the place by points and the
 * total, and no time, whatever the finishing order says. */
static void test_tracker_drift_finish(void) {
    static trackers::publish_state state;
    trackers::poll_reading reading = tracker_reading_race();
    trackers::step_output output;
    const char *first;
    const char *second;

    reading.race.is_drift = 1;
    reading.race.laps = 3;
    trackers::step(state, reading, output);
    reading.race.highest_split = 1;
    reading.race.split_ms = 43560;
    reading.race.drift_points = 19107;
    trackers::step(state, reading, output);
    CHECK(race_bounces(output, &first, &second) == 1 && strstr(first, "\"drift_points\":19107}"),
          "drift split %s", first);
    /* Finished, its points not yet final in the finishing order: the place is by points. */
    reading.race.result = trackers::racer_result::finished;
    reading.race.finishing_place = 0;
    reading.race.finish_ms = 0;
    reading.race.drift_points = 258846;
    reading.race.drift_place = 1;
    trackers::step(state, reading, output);
    CHECK(race_bounces(output, &first, &second) == 1 &&
              !strcmp(
                  first,
                  "{\"type\":\"nfsu2_race\",\"phase\":\"finish\",\"race\":51,\"leg\":1,\"legs\":1,"
                  "\"place\":1,\"drift_points\":258846}"),
          "drift finish %s", first);
}

/* A wreck ends the race with the reason; a quit ends it as abandoned. */
static void test_tracker_ended(void) {
    static trackers::publish_state state;
    trackers::poll_reading reading = tracker_reading_race();
    trackers::step_output output;
    const char *first;
    const char *second;

    trackers::step(state, reading, output);
    reading.race.highest_split = 1;
    trackers::step(state, reading, output);
    /* The totalled drag is given a finishing place, but it did not finish. */
    reading.race.result = trackers::racer_result::out;
    reading.race.out_reason = "drag_totalled";
    reading.race.finishing_place = 4;
    reading.race.finish_ms = 0;
    trackers::step(state, reading, output);
    CHECK(
        race_bounces(output, &first, &second) == 1 &&
            !strcmp(first,
                    "{\"type\":\"nfsu2_race\",\"phase\":\"ended\",\"race\":51,\"leg\":1,\"legs\":1,"
                    "\"reason\":\"drag_totalled\"}"),
        "wreck %s", first);
    reading.race.running = 0;
    trackers::step(state, reading, output);
    CHECK(!race_bounces(output, &first, &second), "ended once");

    /* A test drive quit after a lap: the race stops undecided. */
    reading = tracker_reading_race();
    reading.race.race = -1;
    reading.race.laps = 10;
    reading.race.racers = 1;
    trackers::step(state, reading, output);
    reading.race.highest_split = 5;
    trackers::step(state, reading, output);
    reading.race.running = 0;
    trackers::step(state, reading, output);
    CHECK(race_bounces(output, &first, &second) == 1 &&
              !strcmp(
                  first,
                  "{\"type\":\"nfsu2_race\",\"phase\":\"ended\",\"race\":null,\"leg\":1,\"legs\":1,"
                  "\"reason\":\"abandoned\"}"),
          "quit %s", first);
}

/* An outrun: no splits; won after its session has ended, with a place and no
 * time. A dyno run sends nothing, and no time is ever negative. */
static void test_tracker_outrun_and_dyno(void) {
    static trackers::publish_state state;
    trackers::poll_reading reading = tracker_reading_race();
    trackers::step_output output;
    const char *first;
    const char *second;

    reading.race.kind = trackers::race_kind::outrun;
    reading.race.race = -1;
    reading.race.laps = 0;
    reading.race.highest_split = 0;
    trackers::step(state, reading, output);
    CHECK(race_bounces(output, &first, &second) == 1 && strstr(first, "\"race\":null") &&
              strstr(first, "\"laps\":0}"),
          "outrun start %s", first);
    reading.race.highest_split = 3;
    trackers::step(state, reading, output);
    CHECK(!race_bounces(output, &first, &second), "no splits without split lines");
    /* The game ends the outrun's session, then decides it. */
    reading.race.running = 0;
    reading.race.result = trackers::racer_result::got_away;
    reading.race.finish_ms = -8141;
    trackers::step(state, reading, output);
    CHECK(
        race_bounces(output, &first, &second) == 1 &&
            !strcmp(
                first,
                "{\"type\":\"nfsu2_race\",\"phase\":\"finish\",\"race\":null,\"leg\":1,\"legs\":1,"
                "\"place\":1}"),
        "outrun won %s", first);

    /* Caught: place 2. */
    reading = tracker_reading_race();
    reading.race.kind = trackers::race_kind::outrun;
    trackers::step(state, reading, output);
    reading.race.result = trackers::racer_result::caught;
    trackers::step(state, reading, output);
    CHECK(race_bounces(output, &first, &second) == 1 && strstr(first, "\"phase\":\"finish\"") &&
              strstr(first, "\"place\":2}"),
          "outrun lost %s", first);

    /* The dyno run: the car spinning on the rollers. */
    reading = tracker_reading_race();
    reading.race.running = 0;
    trackers::step(state, reading, output);
    reading = tracker_reading_race();
    reading.race.kind = trackers::race_kind::dyno_run;
    reading.race.race = -1;
    reading.race.laps = 0;
    trackers::step(state, reading, output);
    CHECK(!race_bounces(output, &first, &second), "dyno start %s", first);
    reading.race.result = trackers::racer_result::finished;
    reading.race.finishing_place = 1;
    reading.race.finish_ms = -8141;
    trackers::step(state, reading, output);
    reading.race.running = 0;
    trackers::step(state, reading, output);
    CHECK(!race_bounces(output, &first, &second), "dyno end %s", first);

    /* A negative time is left out. */
    reading = tracker_reading_race();
    trackers::step(state, reading, output);
    reading.race.highest_split = 1;
    reading.race.split_ms = -40;
    reading.race.result = trackers::racer_result::finished;
    reading.race.finishing_place = 1;
    reading.race.finish_ms = -8141;
    trackers::step(state, reading, output);
    CHECK(race_bounces(output, &first, &second) == 2 && !strstr(first, "t_ms") &&
              !strstr(second, "t_ms"),
          "no negative time %s %s", first, second);
}

/* The one normalisation every race bounce reads. */
static void test_tracker_race_outcome(void) {
    trackers::race_reading race = tracker_reading_race().race;
    trackers::race_outcome outcome =
        trackers::outcome_of(race, trackers::race_kind::split_lines, false);

    CHECK(outcome.running && !outcome.finished && !outcome.decided &&
              !strcmp(outcome.end_reason, "abandoned"),
          "racing");
    race.kind = trackers::race_kind::dyno_run;
    CHECK(!trackers::outcome_of(race, trackers::race_kind::dyno_run, false).running,
          "a dyno run is not running");

    race = tracker_reading_race().race;
    race.result = trackers::racer_result::finished;
    race.finish_ms = 36310;
    outcome = trackers::outcome_of(race, trackers::race_kind::split_lines, false);
    CHECK(outcome.finished && !outcome.place && outcome.time_ms == 36310 && !outcome.decided,
          "finished, no place yet");
    race.finishing_place = 2;
    outcome = trackers::outcome_of(race, trackers::race_kind::split_lines, false);
    CHECK(outcome.place == 2 && outcome.decided, "finished 2nd");
    race.drift_place = 1;
    outcome = trackers::outcome_of(race, trackers::race_kind::split_lines, true);
    CHECK(outcome.place == 1 && outcome.time_ms == -1 && outcome.decided,
          "a drift: by points, no time");
    race.drift_place = 0;
    CHECK(trackers::outcome_of(race, trackers::race_kind::split_lines, true).decided,
          "a drift is decided once finished");
    race.finish_ms = -8141;
    CHECK(trackers::outcome_of(race, trackers::race_kind::split_lines, false).time_ms == -1,
          "no negative time");

    race.result = trackers::racer_result::got_away;
    race.finish_ms = 9000;
    outcome = trackers::outcome_of(race, trackers::race_kind::outrun, false);
    CHECK(outcome.finished && outcome.place == 1 && outcome.time_ms == -1 && outcome.decided,
          "got away");
    race.result = trackers::racer_result::caught;
    outcome = trackers::outcome_of(race, trackers::race_kind::outrun, false);
    CHECK(outcome.finished && outcome.place == 2 && outcome.decided, "caught");

    race.result = trackers::racer_result::out;
    race.out_reason = "drag_totalled";
    race.finishing_place = 4;
    outcome = trackers::outcome_of(race, trackers::race_kind::split_lines, false);
    CHECK(!outcome.finished && outcome.decided && !strcmp(outcome.end_reason, "drag_totalled"),
          "out");
}

/* The neighbourhood is held between polygons and outside free roam, and
 * forgotten across a profile load. */
static void test_tracker_neighbourhood(void) {
    static trackers::publish_state state;
    trackers::poll_reading reading = tracker_reading_career();
    trackers::step_output output;

    trackers::step(state, reading, output);
    CHECK(strstr(state.value(trackers::stored_key::live).text.c_str(), "\"nbh\":2371613601,"),
          "in a polygon %s", state.value(trackers::stored_key::live).text.c_str());
    reading.live.neighbourhood = 0;
    reading.live.cash = 12500;
    reading.now += timing::stored_compare_ms;
    trackers::step(state, reading, output);
    CHECK(strstr(state.value(trackers::stored_key::live).text.c_str(), "\"nbh\":2371613601,"),
          "held between polygons %s", state.value(trackers::stored_key::live).text.c_str());
    reading.live.activity = trackers::player_activity::race;
    reading.live.race = 7;
    reading.now += timing::stored_compare_ms;
    trackers::step(state, reading, output);
    CHECK(strstr(state.value(trackers::stored_key::live).text.c_str(),
                 "\"act\":\"race\",\"nbh\":2371613601,"),
          "held in a race %s", state.value(trackers::stored_key::live).text.c_str());

    /* A profile load: nothing publishable until the stage settles. */
    reading.publishable = 0;
    trackers::step(state, reading, output);
    reading.publishable = 1;
    reading.live.activity = trackers::player_activity::free_roam;
    reading.live.race = -1;
    reading.now += timing::stored_compare_ms;
    trackers::step(state, reading, output);
    CHECK(strstr(state.value(trackers::stored_key::live).text.c_str(), "\"nbh\":null,"),
          "reset by a profile load %s", state.value(trackers::stored_key::live).text.c_str());
    reading.live.neighbourhood = 0xF6D63DD7u;
    reading.now += timing::stored_compare_ms;
    trackers::step(state, reading, output);
    CHECK(strstr(state.value(trackers::stored_key::live).text.c_str(), "\"nbh\":4141235671,"),
          "the next polygon %s", state.value(trackers::stored_key::live).text.c_str());
}

/* The hand-over to the network thread: a value is taken once per version,
 * and a full bounce queue drops its oldest. */
static void test_tracker_mailbox(void) {
    static constinit trackers::mailbox mailbox;
    trackers::published_value value;

    CHECK(!mailbox.take_stored(trackers::stored_key::career, 0), "nothing before the first post");
    CHECK(!mailbox.take_bounce(), "no bounce before the first post");

    value.text.assign("{{\"stage\":{}}}", 1);
    value.version = 1;
    mailbox.post_stored(trackers::stored_key::career, value);
    std::optional<trackers::published_value> taken =
        mailbox.take_stored(trackers::stored_key::career, 0);
    CHECK(taken && taken->version == 1 && taken->text.view() == "{\"stage\":1}",
          "taken once posted");
    CHECK(!mailbox.take_stored(trackers::stored_key::career, 1), "not again at the version sent");
    CHECK(mailbox.take_stored(trackers::stored_key::career, 0), "again after a reconnect");
    CHECK(!mailbox.take_stored(trackers::stored_key::live, 0), "the other keys are their own");
    value.text.assign("{{\"stage\":{}}}", 2);
    value.version = 2;
    mailbox.post_stored(trackers::stored_key::career, value);
    taken = mailbox.take_stored(trackers::stored_key::career, 1);
    CHECK(taken && taken->version == 2 && taken->text.view() == "{\"stage\":2}",
          "the latest value only");

    for (unsigned i = 0; i < trackers::bounces_waiting_max; i++) {
        CHECK(!mailbox.post_bounce(std::to_string(i)), "room for bounce %u", i);
    }
    CHECK(mailbox.post_bounce("8") && mailbox.post_bounce("9"), "a full queue drops its oldest");
    std::string order;
    while (const std::optional<trackers::bounce_text> bounce = mailbox.take_bounce()) {
        order += std::string(bounce->view());
    }
    CHECK(order == "23456789", "oldest first: %s", order.c_str());
    CHECK(!mailbox.post_bounce(std::string(300, 'b')), "a long bounce is cut, not refused");
    const std::optional<trackers::bounce_text> cut = mailbox.take_bounce();
    CHECK(cut && cut->size() == trackers::bounce_text::max_length, "cut to the bounce size");
    CHECK(win32_stub::lock_misuses == 0, "no lock misuse");
}

/* ---- core: the log's format rules, the lock ------------------------------ */
static void test_core(void) {
    const char *missing = nullptr;
    const bool parked = true;
    const int below = -3;
    const unsigned address = 0x0057A0F4u;
    enum { RACE_WON_HERE = 1 };

    core::log("items: applied parked={:d} at=0x{:08X} tier={}", parked, address, below);
    CHECK(g_last_log_line == "items: applied parked=1 at=0x0057A0F4 tier=-3", "log line: %s",
          g_last_log_line.c_str());
    core::log("status: {} text=\"{}\" status={}", "error", missing, RACE_WON_HERE);
    CHECK(g_last_log_line == "status: error text=\"(null)\" status=1", "null and enum: %s",
          g_last_log_line.c_str());
    core::log("tracker: {{\"key\":{}}}", 5);
    CHECK(g_last_log_line == "tracker: {\"key\":5}", "braces: %s", g_last_log_line.c_str());

    static constinit core::exclusive_lock lock;
    lock.lock();
    const DWORD t0 = GetTickCount();
    CHECK(!lock.try_lock_within(250) && GetTickCount() - t0 >= 250,
          "a held lock is given up after the wait");
    lock.unlock();
    CHECK(lock.try_lock_within(250) && GetTickCount() - t0 < 260, "a free lock is taken at once");
    lock.unlock();
    {
        std::lock_guard hold(lock);
        CHECK(!lock.try_lock(), "held by the guard");
    }
    CHECK(lock.try_lock(), "released by the guard");
    lock.unlock();

    /* The bounded queue: all or nothing, oldest first, across the wrap. */
    static constinit core::bounded_queue<long long, 4> queue;
    const std::array<long long, 3> three = {1, 2, 3};
    const std::array<long long, 2> two = {4, 5};
    std::array<long long, 4> taken{};
    CHECK(queue.push(three) && queue.size() == 3, "three queued");
    CHECK(!queue.push(two) && queue.size() == 3, "two more do not fit: none queued");
    CHECK(queue.take(std::span(taken).first(2)) == 2 && taken[0] == 1 && taken[1] == 2,
          "oldest first");
    CHECK(queue.push(two) && queue.size() == 3, "room again");
    CHECK(queue.take(taken) == 3 && taken[0] == 3 && taken[1] == 4 && taken[2] == 5,
          "across the wrap: %lld %lld %lld", taken[0], taken[1], taken[2]);
    CHECK(queue.take(taken) == 0 && queue.size() == 0, "empty");
    CHECK(queue.push(three), "queued again");
    queue.clear();
    CHECK(queue.size() == 0, "clear");
    CHECK(win32_stub::lock_misuses == 0, "no lock misuse");
}

/* ---- the Win32 stub ------------------------------------------------------- */
static void test_win32_stub(void) {
    SRWLOCK lock = SRWLOCK_INIT;
    const DWORD t0 = GetTickCount();

    Sleep(250);
    CHECK(GetTickCount() - t0 == 250, "Sleep advances the clock");

    AcquireSRWLockExclusive(&lock);
    CHECK(!TryAcquireSRWLockExclusive(&lock), "a held lock is not taken again");
    ReleaseSRWLockExclusive(&lock);
    CHECK(TryAcquireSRWLockExclusive(&lock), "a free lock is taken");
    ReleaseSRWLockExclusive(&lock);
    CHECK(win32_stub::lock_misuses == 0, "no lock misuse");
}

/* ---- the pending part checks (career/pending_part_checks.cpp) ------------- */
static void test_pending_part_checks(void) {
    using career::pending_part_checks;
    const std::string folder = "C:\\Saves\\Slot_3fa9c0d1";
    const std::string file = folder + "\\Archipelago pending checks.txt";
    win32_stub::files.clear();
    win32_stub::lock_misuses = 0;
    static pending_part_checks held;

    /* Before the folder is known: held, not saved. */
    const std::array<long long, 2> first = {1003005, 1003007};
    CHECK(held.add(first) && held.contains(1003005) && held.contains(1003007) &&
              !held.contains(1003006),
          "held before load");
    CHECK(win32_stub::files.empty(), "nothing saved before load");

    /* No file yet: what was added stays, and the file is written. */
    CHECK(held.load(folder) == 0, "absent file reads nothing");
    CHECK(win32_stub::files[file] == "1003005\r\n1003007\r\n", "saved on load: %s",
          win32_stub::files[file].c_str());

    /* A duplicate is held once; a new one is saved. */
    const std::array<long long, 2> again = {1003007, 1003100};
    CHECK(held.add(again) && win32_stub::files[file] == "1003005\r\n1003007\r\n1003100\r\n",
          "add saves: %s", win32_stub::files[file].c_str());

    /* The server's list drops what it has; one it does not hold changes nothing. */
    const std::array<long long, 3> checked = {1003007, 2000, 1003005};
    CHECK(held.confirm(checked) == 2 && !held.contains(1003007) && held.contains(1003100),
          "confirm drops the listed");
    CHECK(win32_stub::files[file] == "1003100\r\n", "confirm saves: %s",
          win32_stub::files[file].c_str());
    win32_stub::fail_next_write = true;
    const std::array<long long, 1> foreign = {2000};
    CHECK(held.confirm(foreign) == 0 && win32_stub::fail_next_write, "nothing confirmed: no write");
    win32_stub::fail_next_write = false;

    std::array<long long, 4> copied{};
    CHECK(held.copy(copied) == 1 && copied[0] == 1003100, "copy");

    /* Replaced whole or not at all: a failed write or move keeps the old file. */
    const std::array<long long, 1> more = {1003200};
    win32_stub::fail_next_write = true;
    held.add(more);
    CHECK(win32_stub::files[file] == "1003100\r\n" && !win32_stub::files.count(file + ".tmp"),
          "failed write: old file kept, no temporary");
    CHECK(held.contains(1003200), "a failed save still holds the check");
    win32_stub::fail_next_move = true;
    const std::array<long long, 1> more2 = {1003300};
    held.add(more2);
    CHECK(win32_stub::files[file] == "1003100\r\n" && !win32_stub::files.count(file + ".tmp"),
          "failed move: old file kept, no temporary");
    const std::array<long long, 1> more3 = {1003400};
    held.add(more3);
    CHECK(win32_stub::files[file] == "1003100\r\n1003200\r\n1003300\r\n1003400\r\n",
          "the next save writes them all: %s", win32_stub::files[file].c_str());

    /* A later process reads the file: bad lines are skipped, duplicates held once. */
    static pending_part_checks next;
    win32_stub::files[file] = "1003100\r\n\r\nnot a number\r\n-5\r\n1003100\n1003500";
    CHECK(next.load(folder) == 3 && next.contains(1003100) && next.contains(1003500) &&
              next.copy(copied) == 2,
          "parsed");
    CHECK(win32_stub::files[file] == "1003100\r\n1003500\r\n", "rewritten clean: %s",
          win32_stub::files[file].c_str());

    /* Full: every check a seed can have fits, one more does not. */
    static pending_part_checks full;
    std::array<long long, pending_part_checks::capacity + 1> every{};
    for (std::size_t i = 0; i < every.size(); i++) {
        every[i] = 5000000 + static_cast<long long>(i);
    }
    CHECK(full.add(std::span(every).first(pending_part_checks::capacity)), "capacity fits");
    const std::array<long long, 1> one_more = {every.back()};
    CHECK(!full.add(one_more) && !full.contains(every.back()), "past capacity refused");

    /* A folder too long for the file name: held, never saved. */
    static pending_part_checks deep;
    const std::string long_folder(MAX_PATH - 20, 'f');
    CHECK(deep.load(long_folder) == 0 && deep.add(first) && deep.contains(1003005), "too long");
    bool written = false;
    for (const auto &named : win32_stub::files) {
        written = written || named.first.starts_with(long_folder);
    }
    CHECK(!written, "too long: nothing written");

    CHECK(win32_stub::lock_misuses == 0 && win32_stub::open_handles == 0,
          "locks paired, handles closed (%d misuses, %d open)", win32_stub::lock_misuses,
          win32_stub::open_handles);
    win32_stub::files.clear();
}

int main(void) {
    test_seed_paths();
    test_fixed_text();
    test_notify();
    test_refusal();
    test_refund_text();
    test_banner();
    test_banner_gate();
    test_pin_counter();
    test_item_list();
    test_slot_data();
    test_tracker_keys_and_shapes();
    test_tracker_live_car_rating();
    test_tracker_gating_and_reconnect();
    test_tracker_position();
    test_tracker_race();
    test_tracker_split_and_finish();
    test_tracker_legs();
    test_tracker_drift_finish();
    test_tracker_ended();
    test_tracker_outrun_and_dyno();
    test_tracker_race_outcome();
    test_tracker_neighbourhood();
    test_tracker_mailbox();
    test_win32_stub();
    test_pending_part_checks();
    test_core();
    printf("client: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
