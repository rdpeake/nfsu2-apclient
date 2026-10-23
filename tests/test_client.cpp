/*
 * test_client.cpp - host tests for the pure code of launch/ and career/: a
 * seed's file and folder names (launch/seed_paths.cpp), the refusal wording
 * (launch/connection_refused.cpp), the slot data's value checks
 * (launch/slot_data.cpp), the received-item merge (career/item_list.h); and
 * the Win32 stub the host-tested units build against (tests/win32/windows.h).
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
#include "career/unlock_file.h"
#include "career/item_list.h"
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

int main(void) {
    test_seed_paths();
    test_fixed_text();
    test_refusal();
    test_item_list();
    test_slot_data();
    test_win32_stub();
    test_core();
    printf("client: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
