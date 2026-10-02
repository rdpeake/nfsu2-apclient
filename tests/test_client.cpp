/*
 * test_client.cpp - host tests for the Win32 stub the host-tested units build
 * against (tests/win32/windows.h).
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

/* The embedding; the last line is kept for the log tests. */
static std::string g_last_log_line;
void core::log_detail::write_line(std::string_view format, std::format_args args) noexcept {
    g_last_log_line = std::vformat(format, args);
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
    test_fixed_text();
    test_win32_stub();
    test_core();
    printf("client: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
