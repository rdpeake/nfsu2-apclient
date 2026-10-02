/*
 * launch_gate.cpp - the launch gate: holding the engine at main() until the
 * player has connected or chosen otherwise, then arming the seed.
 *
 * A pre-hook at the top of main() (patched from DllMain, before any game
 * thread exists) holds the engine, with no timeout, until the player is
 * connected with slot data accepted and the seed's files on disk, or chooses
 * Play unmodified or Quit (connect_window.cpp). The seed's files are named by
 * the slot data (launch::name_seed_files, seed_paths.h).
 *
 * Arming, on release, is all-or-nothing across:
 *   1. three operands the engine reads once during init: the save-folder
 *      leaf and both GLOBALB bundle names, redirected to the per-seed files;
 *   2. loading the .APUNLOCK beside the bundle.
 * Any refusal reverts what was written, disconnects, and starts the game
 * unmodified with the reason on screen. Once armed, the seed's save folder
 * is prepared (seed_save_folder.cpp).
 *
 * Threads: the gate's hold loop and arming run on the game thread; Connect
 * on the window's; the seed's names arrive on the client thread before the
 * gate proceeds. The decision lock keeps Connect and the decision apart; the
 * names lock guards the seed's names; the report lock guards the texts the
 * window shows.
 */
#include "launch/launch_gate.h"
#include "launch/connect_window.h"
#include "launch/connection.h"
#include "launch/seed_paths.h"
#include "launch/seed_save_folder.h"
#include "network_thread.h"
#include "career/unlock_file.h"
#include "core/path_names.h"
#include "core/exclusive_lock.h"
#include "core/game_memory.h"
#include "core/log.h"
#include "core/module.h"
#include "core/unique_handle.h"
#include "lookup/game_addresses.h"
#include "lookup/timing.h"

#include <array>
#include <expected>
#include <atomic>
#include <mutex>

namespace launch {

using core::exclusive_lock;
using core::fixed_text;
using core::log;
using core::module;
using core::unique_handle;
using core::write_u32;

namespace {

using bundle_name = fixed_text<game::globalb_path_max + 1>;

/* The three pre-engine operands, each a u32 the engine reads ONCE during
 * init. The engine opens the .LZC with the .BUN as the alternate; each is
 * redirected when the install ships it. */
enum operand_index : std::size_t { save_folder, globalb_bun, globalb_lzc, operand_count };
struct operand {
    const char *label;
    unsigned va;
    unsigned vanilla;
    const char *shipped; /* the bundle this operand names, or nullptr */
};
constexpr std::array<operand, operand_count> operands = {{
    {"save folder", game::save_leaf_operand, game::save_leaf_vanilla, nullptr},
    {"GLOBALB.BUN", game::globalb_bun_operand, game::globalb_bun_vanilla, "GLOBAL\\GLOBALB.BUN"},
    {"GLOBALB.LZC", game::globalb_lzc_operand, game::globalb_lzc_vanilla, "GLOBAL\\GLOBALB.LZC"},
}};
struct operand_state {
    bool use = false; /* set by files_ready() */
    bool wrote = false;
};

/* The seed's file names. */
struct seed_file_names {
    fixed_text<96> save_leaf;
    seed_stem_text stem; /* GLOBALB_AP_<H8> */
    bundle_name lzc;
    bundle_name bun;
    bool operator==(const seed_file_names &) const = default;
};

struct gate_record {
    std::atomic<gate_verdict> verdict{gate_verdict::none};
    std::atomic<bool> released{false};
    bool installed = false;
    HANDLE wake = nullptr; /* manual reset; kept for the process */
    /* Held while the gate decides and while Connect replaces the client, so
     * the two never interleave. */
    exclusive_lock decision;

    /* The seed's names as the slot data named them: the client thread writes
     * them under names_lock, which is held for a copy only, never across a
     * join. `checked` is the game thread's copy, taken by files_ready(); the
     * engine is handed pointers to it, and once the gate proceeds it never
     * changes. */
    exclusive_lock names_lock;
    seed_file_names named;
    seed_file_names checked;
    std::array<operand_state, operand_count> operand_states{{{true, false}, {}, {}}};

    /* The window's texts. */
    exclusive_lock report_lock;
    fixed_text<300> missing;
    fixed_text<400> why;
};
constinit gate_record g_gate;

const char *operand_path(std::size_t index) {
    switch (index) {
        case save_folder:
            return g_gate.checked.save_leaf.c_str();
        case globalb_bun:
            return g_gate.checked.bun.c_str();
        default:
            return g_gate.checked.lzc.c_str();
    }
}

bool file_exists(const char *path) {
    const DWORD attributes = GetFileAttributesA(path);
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

/* The .APUNLOCK's bundle: the .LZC name when the install ships one. */
const char *unlock_bundle() {
    return g_gate.operand_states[globalb_lzc].use ? g_gate.checked.lzc.c_str()
                                                  : g_gate.checked.bun.c_str();
}

/* Are this seed's files on disk? Mirrors the installer: each bundle the
 * install ships must have the seed's copy, and the .APUNLOCK must be beside
 * it. Paths are relative to the working directory, as the engine opens them.
 * Game thread, before release. */
bool files_ready() {
    static constinit fixed_text<300> said;
    std::string_view missing;
    bool shipped = false;
    fixed_text<300> text;

    {
        std::lock_guard hold(g_gate.names_lock);
        g_gate.checked = g_gate.named;
    }
    const std::expected<career::unlock_path_text, career::unlock_path_problem> unlock_path =
        career::unlock_path_for_bundle(unlock_bundle());
    for (std::size_t i = globalb_bun; i < operand_count; i++) {
        g_gate.operand_states[i].use = file_exists(operands[i].shipped);
        shipped = shipped || g_gate.operand_states[i].use;
        if (missing.empty() && g_gate.operand_states[i].use && !file_exists(operand_path(i))) {
            missing = operand_path(i);
        }
    }
    if (!shipped) {
        char folder[MAX_PATH];
        if (!GetCurrentDirectoryA(sizeof folder, folder)) { folder[0] = 0; }
        missing = operands[globalb_bun].shipped;
        text.append("Cannot find GLOBAL\\GLOBALB.BUN in {}, start the game from its own folder.",
                    folder);
    }
    else {
        if (missing.empty() && !unlock_path) { missing = g_gate.checked.stem.view(); }
        if (missing.empty() && !file_exists(unlock_path->c_str())) {
            missing = unlock_path->view();
        }
        if (!missing.empty()) {
            text.append("Cannot find {}, did you apply the patch?", core::file_name_of(missing));
        }
    }
    {
        std::lock_guard hold(g_gate.report_lock);
        g_gate.missing = text;
    }
    if (!(said == text)) {
        said = text;
        if (!text.empty()) {
            log("gate: holding missing={}", core::file_name_of(missing));
            set_last_event(text.view());
            redraw_window();
        }
    }
    return text.empty();
}

/* Records why arming failed, for the window. Always false. */
template <typename... Args>
bool refuse_arming(core::format_for<Args...> format, const Args &...args) {
    {
        std::lock_guard hold(g_gate.report_lock);
        g_gate.why.assign(format, args...);
    }
    return false;
}

fixed_text<400> arming_refusal() {
    std::lock_guard hold(g_gate.report_lock);
    return g_gate.why;
}

/* Puts back exactly the operands the engine shipped. */
void revert_operands() {
    bool stuck = false;
    for (std::size_t i = 0; i < operand_count; i++) {
        if (!g_gate.operand_states[i].wrote) { continue; }
        if (write_u32(operands[i].label, operands[i].va, operands[i].vanilla,
                      core::write_log::done_line)) {
            g_gate.operand_states[i].wrote = false;
        }
        else { stuck = true; }
    }
    if (stuck) { log("gate: ! revert-failed"); }
}

/* ---- the .APUNLOCK beside the bundle ----------------------------------- */
std::expected<void, career::unlock_refusal> unlock_file_load(const char *bundle_path) {
    static unsigned char bytes[career::unlock_file_max_bytes]; /* ~48 KB: not on the stack */
    DWORD got = 0;
    career::unlock_refusal why;

    if (!bundle_path || !bundle_path[0]) {
        why.assign("No seed bundle is named, so there is no .APUNLOCK to load.");
        return std::unexpected(why);
    }
    const std::expected<career::unlock_path_text, career::unlock_path_problem> named =
        career::unlock_path_for_bundle(bundle_path);
    if (!named && named.error() == career::unlock_path_problem::no_dot) {
        why.assign("\"{}\" has no '.', so it names no .APUNLOCK.", bundle_path);
        return std::unexpected(why);
    }
    if (!named) {
        why.assign("\"{}\" is too long to name an .APUNLOCK beside.", bundle_path);
        return std::unexpected(why);
    }
    const career::unlock_path_text &path = *named;
    {
        const unique_handle file(CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                                             OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
        if (!file) {
            why.assign("Cannot open {}, did you apply the patch?", core::file_name_of(path.view()));
            return std::unexpected(why);
        }
        /* One read of a bounded buffer. A file that fills it is larger than
         * any this build can have been handed. */
        if (!ReadFile(file.get(), bytes, static_cast<DWORD>(sizeof bytes), &got, nullptr)) {
            got = 0;
        }
    }
    if (got >= static_cast<DWORD>(sizeof bytes)) {
        why.assign("{} is {} bytes or more, larger than this build reads.",
                   core::file_name_of(path.view()), static_cast<unsigned>(got));
        return std::unexpected(why);
    }
    return career::load_unlock_file(path.view(), std::span<const unsigned char>(bytes, got));
}

/* False with the refusal recorded. The caller reverts. */
bool apply_writes() {
    for (std::size_t i = 0; i < operand_count; i++) {
        const operand &target = operands[i];
        if (!g_gate.operand_states[i].use) { continue; }
        if (!write_u32(target.label, target.va, core::address_of(operand_path(i)),
                       core::write_log::done_line)) {
            return refuse_arming("The {} write at 0x{:08X} could not be verified.", target.label,
                                 target.va);
        }
        g_gate.operand_states[i].wrote = true;
        log("gate: wrote operand=\"{}\" at=0x{:08X} value=0x{:08X}->\"{}\"", target.label,
            target.va, target.vanilla, operand_path(i));
    }
    /* Before the engine reads a byte: as fatal as a missing bundle. */
    const std::expected<void, career::unlock_refusal> loaded = unlock_file_load(unlock_bundle());
    if (!loaded) { return refuse_arming("{}", loaded.error()); }
    return true;
}

bool arm() {
    if (!apply_writes()) { return false; }

    /* Before any frame: from here the exe's statics cost no VirtualQuery. */
    core::prove_image_readable();

    /* Not part of arming: a failure here costs a movie, not the seed. */
    prepare_seed_folder(g_gate.checked.save_leaf.view(), g_gate.checked.stem.view(),
                        connected_slot());
    return true;
}

/* A thread the gate does not wait for. */
bool start_detached(LPTHREAD_START_ROUTINE body) {
    const unique_handle thread(CreateThread(nullptr, 0, body, nullptr, 0, nullptr));
    return static_cast<bool>(thread);
}

/* ---- the hook body: on the game thread, at the top of main ------------- */
__attribute__((force_align_arg_pointer)) void __cdecl gate_enter() {
    static int hits;
    const unsigned entered = GetTickCount();
    unsigned checked = 0;
    bool ready = false;

    log("gate: entered at=0x{:08X} thread={} ms={} hit={}", game::main_function,
        static_cast<unsigned>(GetCurrentThreadId()), entered - module().load_tick, ++hits);
    /* Decided here, off a message pump the gate does not own. A missing file
     * is looked for every timing::files_recheck_ms, so patching while the
     * window waits is enough. */
    while (g_gate.verdict == gate_verdict::none) {
        {
            std::lock_guard hold(g_gate.decision);
            const bool seed_accepted =
                status() == network::status::connected && seed_reached(seed_level::named);
            if (!seed_accepted) {
                ready = false;
                checked = GetTickCount() - timing::files_recheck_ms;
            }
            else if (!ready && GetTickCount() - checked >= timing::files_recheck_ms) {
                ready = files_ready();
                checked = GetTickCount();
            }
            if (seed_accepted && ready) {
                gate_verdict none = gate_verdict::none;
                g_gate.verdict.compare_exchange_strong(none, gate_verdict::proceed);
            }
        }
        if (g_gate.verdict != gate_verdict::none) { break; }
        if (g_gate.wake) { WaitForSingleObject(g_gate.wake, timing::gate_wait_ms); }
        else { Sleep(timing::gate_wait_ms); }
    }

    const unsigned held_ms = GetTickCount() - entered;

    if (gate_applies(g_gate.verdict) && !arm()) {
        /* Releasing here would run a connected session on the vanilla save
         * tree, with vanilla tiers, or with no frame hook - all silent. Fall
         * back to a clean unmodified game, disconnected below. */
        g_gate.verdict = gate_verdict::write_failed;
        const fixed_text<400> why = arming_refusal();
        log("gate: ! arm-failed why=\"{}\"", why);
        revert_operands();
        on_status(network::status::error, why.view());
        show_arming_failed();
    }

    log("gate: released ms={} verdict={} leaf={:d} bun={:d} lzc={:d}", held_ms,
        verdict_name(g_gate.verdict), g_gate.operand_states[save_folder].wrote,
        g_gate.operand_states[globalb_bun].wrote, g_gate.operand_states[globalb_lzc].wrote);

    if (g_gate.verdict == gate_verdict::quit) {
        core::log_detach("quit");
        TerminateProcess(GetCurrentProcess(), 0);
    }

    /* Disconnect on every verdict but proceed: otherwise the client thread
     * could still connect and report PLAYING for a vanilla career. Not called
     * from inside a frame. */
    if (!gate_applies(g_gate.verdict)) {
        log("gate: disconnect why=not-armed");
        network::stop();
    }

    g_gate.released = true;
    redraw_window();
    core::retake_crash_filter();
    start_detached(save_root_report_thread);
}

} // namespace
} // namespace launch

launch::gate_verdict launch::gate_decision() { return g_gate.verdict; }

std::string_view launch::verdict_name(gate_verdict verdict) {
    switch (verdict) {
        case gate_verdict::proceed:
            return "proceed";
        case gate_verdict::offline:
            return "offline";
        case gate_verdict::quit:
            return "quit";
        case gate_verdict::no_window:
            return "no-window";
        case gate_verdict::write_failed:
            return "write-failed";
        case gate_verdict::none:
            break;
    }
    return "none";
}

void launch::finish_gate(gate_verdict verdict) {
    gate_verdict none = gate_verdict::none;
    g_gate.verdict.compare_exchange_strong(none, verdict);
    if (g_gate.wake) { SetEvent(g_gate.wake); }
}

launch::connect_permit::connect_permit() {
    g_gate.decision.lock();
    held_ = g_gate.verdict == gate_verdict::none;
    if (!held_) { g_gate.decision.unlock(); }
}

launch::connect_permit::~connect_permit() {
    if (held_) { g_gate.decision.unlock(); }
}

std::expected<void, launch::refusal_text> launch::name_seed_files(std::string_view seed_hash,
                                                                  std::string_view save_leaf) {
    refusal_text why;
    if (seed_hash.empty()) {
        why.append("The slot data has no seed_hash, was the seed made with the matching apworld?");
        return std::unexpected(why);
    }
    if (save_leaf.empty()) {
        why.append("The slot data has no save_leaf, was the seed made with the matching apworld?");
        return std::unexpected(why);
    }
    const std::optional<seed_stem_text> stem = seed_stem(seed_hash);
    const std::optional<bundle_path_text> lzc =
        seed_bundle_path(seed_hash, ".LZC", game::globalb_path_max);
    const std::optional<bundle_path_text> bun =
        seed_bundle_path(seed_hash, ".BUN", game::globalb_path_max);
    if (!stem || !lzc || !bun) {
        why.append("The seed_hash \"{}\" does not start with 8 hex digits.", seed_hash);
        return std::unexpected(why);
    }
    if (g_gate.verdict == gate_verdict::proceed) {
        /* The engine runs, or is about to run, on the armed seed's files; a
         * reconnect may only bring the same seed back. */
        if (stem->view() == g_gate.checked.stem.view() &&
            save_leaf == g_gate.checked.save_leaf.view()) {
            return {};
        }
        why.append(
            "This room's seed {} is not the one the game started with ({}), restart the game.",
            stem->view(), g_gate.checked.stem.view());
        return std::unexpected(why);
    }
    if (!seed_leaf_ok(save_leaf, decltype(seed_file_names::save_leaf)::max_length)) {
        why.append("The save_leaf \"{}\" is not a single folder name.", save_leaf);
        return std::unexpected(why);
    }
    seed_file_names next;
    next.stem = *stem;
    next.lzc.assign("{}", lzc->view());
    next.bun.assign("{}", bun->view());
    next.save_leaf.assign("{}", save_leaf);
    {
        /* A reconnect to the same room names the same files: nothing is
         * written. */
        std::lock_guard hold(g_gate.names_lock);
        if (!(next == g_gate.named)) { g_gate.named = next; }
    }
    log("gate: seed stem={} lzc={} bun={} save_leaf=\"{}\"", next.stem, next.lzc, next.bun,
        next.save_leaf);
    return {};
}

bool launch::gate_released() { return g_gate.released; }

launch::gate_report launch::read_gate_report() {
    gate_report report;
    report.released = g_gate.released;
    std::lock_guard hold(g_gate.report_lock);
    report.missing = g_gate.missing;
    report.why = g_gate.why;
    return report;
}

/* The 7 bytes at the top of main: `push 1; push 0x007A0DF4`. */
bool launch::install_gate() {
    static const unsigned char want[7] = {0x6A, 0x01, 0x68, 0xF4, 0x0D, 0x7A, 0x00};
    if (!g_gate.installed) {
        g_gate.installed = core::install_prehook("gate", game::main_function, want, 7,
                                                 reinterpret_cast<void *>(gate_enter), false);
    }
    return g_gate.installed;
}

/* The window has its own thread: a modal dialog inside DllMain would pump
 * messages under the loader lock. Without a window nothing could ever
 * release the gate. */
bool launch::start_window() {
    g_gate.wake = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    if (!start_detached(window_thread)) {
        finish_gate(gate_verdict::no_window);
        return false;
    }
    return true;
}
