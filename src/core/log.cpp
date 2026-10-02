/*
 * log.cpp - nfsu2_ap.log, next to the .asi.
 *
 * Any thread may log; none touches the file. A line is stamped and copied
 * into a ring under a short lock; one writer thread drains it every
 * timing::log_period_ms, or when half full, through a handle it keeps open, so what
 * it wrote survives a crash in the OS file cache.
 *
 * The lines still in the ring at the end are written by:
 *   - the unhandled-exception filter (a crash), on the faulting thread,
 *     before it defers to the filter installed before it;
 *   - core::log_detach(): at DLL_PROCESS_DETACH, and before the gate's Quit
 *     terminates the process, which runs no DLL_PROCESS_DETACH.
 * So a log without a `detach:` or `crash:` line was killed. Both take the
 * locks with a bounded wait, since the thread holding one may be the one
 * that faulted, or one the process has already stopped.
 *
 * A line that does not fit in the ring is dropped and counted in its place.
 * Before the writer runs (or if it cannot start) a line goes straight to the
 * file. Nothing here allocates.
 */
#include "core/log.h"
#include "core/exclusive_lock.h"
#include "core/fixed_text.h"
#include "core/game_memory.h"
#include "core/log_ring.h"
#include "core/module.h"
#include "core/unique_handle.h"
#include "lookup/timing.h"
#include "network_thread.h"

#include <array>
#include <atomic>
#include <mutex>

namespace {

constexpr unsigned ring_bytes = 512u * 1024u; /* a power of two */
constexpr unsigned chunk_bytes = 64u * 1024u;
constexpr int line_max = 1023;

/* The ring's bytes, and the drainer's chunk (under file_lock): zero-filled
 * storage of their own, so the image does not carry them. */
constinit std::array<char, ring_bytes> g_ring_text{};
constinit std::array<char, chunk_bytes> g_chunk{};

/* The writer's state. The locks: the ring, and one drainer at a time, in
 * order (taken in that order: file, then ring). */
struct log_writer {
    core::exclusive_lock ring_lock;
    core::exclusive_lock file_lock;
    std::atomic<bool> started{false};
    std::atomic<bool> writer_up{false};
    HANDLE wake = nullptr;
    HANDLE file = nullptr; /* kept open for the process */
    core::log_ring ring{g_ring_text};
    LPTOP_LEVEL_EXCEPTION_FILTER previous_filter = nullptr;
};
constinit log_writer g_log;

/* `[hh:mm:ss.mmm] <line>\r\n` into `out`, the line cut at line_max. Returns
 * the length; `out` holds at least line_max + 20 bytes. */
int stamped_line(char *out, std::string_view format, std::format_args args) {
    SYSTEMTIME now;
    GetLocalTime(&now);
    const auto stamp = std::format_to_n(out, 16, "[{:02}:{:02}:{:02}.{:03}] ", now.wHour,
                                        now.wMinute, now.wSecond, now.wMilliseconds);
    const auto stamp_length = static_cast<std::size_t>(stamp.out - out);
    const std::size_t length = core::text_detail::append_formatted(out, stamp_length + line_max + 1,
                                                                   stamp_length, format, args);
    out[length] = '\r';
    out[length + 1] = '\n';
    return static_cast<int>(length + 2);
}

/* Opens, appends, closes: for lines that arrive while no writer runs. */
void write_direct(const char *text, int length) {
    DWORD written;
    if (length <= 0 || !core::module().log_path[0]) { return; }
    const core::unique_handle file(CreateFileA(core::module().log_path, FILE_APPEND_DATA,
                                               FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!file) { return; }
    WriteFile(file.get(), text, static_cast<DWORD>(length), &written, nullptr);
}

bool file_open() {
    if (g_log.file) { return true; }
    const HANDLE file = CreateFileA(core::module().log_path, FILE_APPEND_DATA,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                    OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) { return false; }

    g_log.file = file;
    return true;
}

/* Moves the ring to the file. The caller holds file_lock (or has given up
 * waiting for it at exit); `take_ring_lock` says whether to take ring_lock. */
void drain(bool take_ring_lock) {
    for (;;) {
        std::size_t taken;
        unsigned dropped;
        DWORD written;
        /* The ring keeps it for next time. */
        if (!file_open()) { return; }
        if (take_ring_lock) { g_log.ring_lock.lock(); }
        taken = g_log.ring.take(g_chunk);
        dropped = g_log.ring.take_dropped_lines();
        if (take_ring_lock) { g_log.ring_lock.unlock(); }
        if (taken) {
            WriteFile(g_log.file, g_chunk.data(), static_cast<DWORD>(taken), &written, nullptr);
        }
        if (dropped) {
            char line[96];
            const auto end = std::format_to_n(line, sizeof line,
                                              "log: ! dropped lines={} why=ring-full\r\n", dropped);
            WriteFile(g_log.file, line, static_cast<DWORD>(end.out - line), &written, nullptr);
        }
        if (taken < chunk_bytes) { return; }
    }
}

DWORD WINAPI writer_thread(LPVOID) {
    for (;;) {
        WaitForSingleObject(g_log.wake, timing::log_period_ms);
        std::lock_guard hold(g_log.file_lock);
        drain(true);
    }
    return 0;
}

/* The ordinary path: into the ring, or straight to the file before the
 * writer runs. */
void put(const char *text, int length) {
    if (length <= 0) { return; }

    if (!g_log.writer_up) {
        std::lock_guard hold(g_log.file_lock);
        write_direct(text, length);
        return;
    }
    bool stored;
    bool half_full;
    {
        std::lock_guard hold(g_log.ring_lock);
        stored = g_log.ring.put({text, static_cast<std::size_t>(length)});
        half_full = g_log.ring.used() >= ring_bytes / 2;
    }
    if (half_full || !stored) { SetEvent(g_log.wake); }
}

/* The exit and crash path: into the ring within timing::log_final_wait_ms, or not. */
bool put_bounded(const char *text, int length) {
    if (!g_log.ring_lock.try_lock_within(timing::log_final_wait_ms)) { return false; }

    const bool stored = g_log.ring.put({text, static_cast<std::size_t>(length)});
    g_log.ring_lock.unlock();
    return stored;
}

/* The last drain: on a crash, or at the process's end. A lock still held
 * after the bounded wait belongs to a thread that is not coming back. */
void final_drain() {
    const bool file_locked = g_log.file_lock.try_lock_within(timing::log_final_wait_ms);
    const bool ring_free = g_log.ring_lock.try_lock_within(timing::log_final_wait_ms);
    if (ring_free) { g_log.ring_lock.unlock(); }
    drain(ring_free);
    if (g_log.file) { FlushFileBuffers(g_log.file); }
    if (file_locked) { g_log.file_lock.unlock(); }
}

/* The final line goes in the ring, so it lands after what is already there;
 * if the ring stays locked, it is written after the drain. */
void write_final_line(std::string_view format, std::format_args args) {
    char line[line_max + 20];
    const int length = stamped_line(line, format, args);
    const bool in_ring = put_bounded(line, length);
    final_drain();
    if (!in_ring && g_log.file) {
        DWORD written;
        WriteFile(g_log.file, line, static_cast<DWORD>(length), &written, nullptr);
    }
}

LONG WINAPI crash_filter(EXCEPTION_POINTERS *exception) {
    static constinit std::atomic<bool> entered{false};
    /* A filter we chain to may chain back to us. */
    if (entered.exchange(true)) { return EXCEPTION_CONTINUE_SEARCH; }
    const unsigned code = exception->ExceptionRecord->ExceptionCode;
    const unsigned at = reinterpret_cast<unsigned>(exception->ExceptionRecord->ExceptionAddress);
    write_final_line("crash: exception code=0x{:08X} at=0x{:08X}", std::make_format_args(code, at));
    const LONG verdict =
        g_log.previous_filter ? g_log.previous_filter(exception) : EXCEPTION_CONTINUE_SEARCH;
    entered = false;
    return verdict;
}

} // namespace

void core::log_detail::write_line(std::string_view format, std::format_args args) noexcept {
    char line[line_max + 20];
    put(line, stamped_line(line, format, args));
}

void core::start_log() {
    g_log.started = true;
    g_log.wake = CreateEventA(nullptr, FALSE, FALSE, nullptr);
    /* Every line is written directly. */
    if (!g_log.wake) { return; }
    /* Created under the loader lock, it starts running once DllMain returns;
     * until then the ring holds what is logged. */
    const unique_handle thread(CreateThread(nullptr, 0, writer_thread, nullptr, 0, nullptr));
    if (!thread) { return; }
    g_log.writer_up = true;
    g_log.previous_filter = SetUnhandledExceptionFilter(crash_filter);
}

void core::log_detach(std::string_view why) {
    if (!g_log.started) { return; }
    write_final_line("detach: {}", std::make_format_args(why));
}

void core::retake_crash_filter() {
    if (!g_log.writer_up) { return; }
    const LPTOP_LEVEL_EXCEPTION_FILTER previous = SetUnhandledExceptionFilter(crash_filter);
    if (previous == crash_filter) {
        core::log("crash: filter-kept");
        return;
    }
    g_log.previous_filter = previous;
    const void *previous_code = reinterpret_cast<const void *>(previous);
    const core::code_module module = core::code_module_at(previous_code);

    core::log("crash: filter-retaken previous=0x{:08X} module=\"{}\"",
              reinterpret_cast<unsigned>(previous_code),
              previous ? module.file.view() : std::string_view("none"));
}

void core::log_line(std::string_view line) noexcept { core::log("{}", line); }
