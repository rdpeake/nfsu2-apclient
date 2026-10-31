/*
 * notices.cpp - putting text in front of the player: the free-roam HUD banner,
 * the notice queue that feeds it, and the menu dialog it falls back to.
 *
 * ---- the banner -------------------------------------------------------
 * Published through one dword, C+0x9B8: the region-message updater
 * (NFSU2_FN_REGION_MSG_UPDATE) draws the language string of a hash it has not
 * drawn (widget+0x24 latches it); a direct label write is undone in a frame.
 *
 * The text is borrowed: DEFAULT_STRING_ERROR's language string is repointed at
 * our buffer, as the table cannot grow in place. Every failed lookup returns
 * that string, so it is lent only until the banner is drawn (the label keeps a
 * copy at label+0x64), and our hash is never left in C+0x9B8 undrawn.
 *
 * Free roam only: the widget exists only when RACE_TYPE == 0 and
 * game::game_mode_bits == 1, so hud::show_banner() is false in a race or a
 * menu.
 *
 * The queue (notice_queue.h) is pushed from the client, game and window
 * threads; it holds its own lock. Everything else here is the game thread's.
 */
#include "hud/hud.h"
#include "hud/banner_timing.h"
#include "hud/notice_queue.h"
#include "settings.h"
#include "network_thread.h"
#include "career/race_unlocks.h"
#include "launch/connect_window.h"
#include "launch/connection.h"
#include "core/game_memory.h"
#include "core/log.h"
#include "lookup/game_addresses.h"
#include "lookup/timing.h"

#include <windows.h>

namespace hud {

using core::address_of;
using core::fixed_text;
using core::game_function;
using core::log;
using core::peek_u32;
using core::pointer_ok;
using core::poke_u32;
using core::read_u32;
using core::readable;
namespace hash = game::hash;
namespace marker_processor = game::marker_processor;
namespace region_message = game::region_message;

namespace {

/* The language string lent to the banner, and the text it points at while
 * lent. The game holds a pointer to `text`. */
struct lent_language_string {
    unsigned error_string = 0;  /* DEFAULT_STRING_ERROR's pair: hash, text */
    unsigned table = 0;         /* the language table it was found in */
    unsigned original_text = 0; /* what the pair pointed at */
    bool lent = false;          /* the pair points at `text` */
    fixed_text<192> text;
};
constinit lent_language_string g_lent;

/* This mod's banners of any kind: how many, and when the last went up. */
struct banners_published {
    unsigned count = 0;
    unsigned last_tick = 0;
};
constinit banners_published g_published;

constinit notice_queue g_notices;

/* The notice on its way to the banner, and what the log has said of it. The
 * time on screen is the ZoomIn script the updater starts
 * (HUD_SingleRace.fng in InGameFreeRoam.bun): fade in to 300, full to 1720,
 * gone at 1800 in FE script time; timing::banner_gap_ms outlasts it. */
struct notice_in_flight {
    banner_timer timer;
    unsigned generation = 0;      /* the notice being confirmed */
    bool hud_shows_logged = true; /* the draw gate as last logged with a notice waiting */
    unsigned lost_generation = 0; /* the notice whose first loss was logged */
};
constinit notice_in_flight g_in_flight;

/* The menu dialog: the live one (0 = none) and frames until it is dismissed. */
struct menu_dialog {
    int id = 0;
    int frames_left = 0;
};
constinit menu_dialog g_menu_dialog;

/* The language table's string-error pair, searched in a table of `count` strings at `base`. */
bool search_error_string(unsigned base, unsigned count) {
    if (!readable(base, count * 8)) { return false; }

    for (unsigned i = 0; i < count; i++) {
        const unsigned pair = base + i * 8;
        if (peek_u32(pair) == hash::string_error) {
            g_lent.error_string = pair;
            g_lent.table = base;
            g_lent.original_text = peek_u32(pair + 4);
            return true;
        }
    }
    g_lent.error_string = 0;
    return false;
}

bool error_string_found() {
    const unsigned base = read_u32(game::language_strings);
    const unsigned count = read_u32(game::language_count);
    const bool bound = base >= 0x10000 && base != core::unreadable_u32 && count && count <= 65536;
    if (!bound) { return false; }
    return (g_lent.error_string && g_lent.table == base) || search_error_string(base, count);
}

/* The banner's widget and its owner C, or 0 when there is no widget. */
struct banner_widget {
    unsigned owner = 0;
    unsigned widget = 0;
};
banner_widget find_banner_widget() {
    banner_widget found;
    const unsigned owner = read_u32(game::marker_processors);
    found.owner = owner;
    if (!pointer_ok(owner) || !readable(owner, marker_processor::message + 4)) { return found; }
    const unsigned hud = read_u32(owner + marker_processor::hud);
    if (!hud || !readable(hud, marker_processor::region_message_in_hud + 4)) { return found; }
    const unsigned widget = read_u32(hud + marker_processor::region_message_in_hud);
    if (!widget || !readable(widget, region_message::latch + 4)) { return found; }
    found.widget = widget;
    return found;
}

/* The updater's draw gate: closed, it hides the banner every frame. */
bool banner_draw_open(unsigned widget) {
    return (read_u32(widget + region_message::draw_flags) &
            read_u32(widget + region_message::draw_mask)) ||
           (read_u32(widget + region_message::draw_flags + 4) &
            read_u32(widget + region_message::draw_mask + 4));
}

/* Gives the string back once the banner is drawn, replaced, undrawn after
 * timing::banner_grace_ms or gone. An undrawn hash of ours is withdrawn from
 * C+0x9B8, which the banner timer reads as lost and retries. `found` is this
 * frame's widget. */
void lent_string_tick(const banner_widget &found) {
    const bool pending =
        core::read_field_u32(found.owner, marker_processor::message) == hash::string_error &&
        !(found.widget && read_u32(found.widget + region_message::latch) == hash::string_error);

    if (g_lent.lent && pending && found.widget &&
        GetTickCount() - g_published.last_tick < timing::banner_grace_ms) {
        return;
    }

    if (pending) { poke_u32(found.owner + marker_processor::message, 0); }
    if (!g_lent.lent) { return; }
    /* A language table loaded since is a fresh copy and holds nothing of ours. */
    if (read_u32(game::language_strings) == g_lent.table && readable(g_lent.error_string, 8) &&
        peek_u32(g_lent.error_string + 4) == address_of(g_lent.text.c_str())) {
        poke_u32(g_lent.error_string + 4, g_lent.original_text);
    }
    g_lent.lent = false;
}

/* Any thread. */
void push_notice(network::notice_kind kind, std::string_view text, std::string_view who) {
    const notice_line line = single_notice_line(kind, text, who);
    const notice_queue::push_result pushed = g_notices.push(kind, text, who);
    launch::set_last_event(line.c_str());
    launch::redraw_window();
    if (pushed.queued) { log("notice: queued text=\"{}\"", line.view()); }
    else {
        log("notice: ! dropped why=queue-full count={} text=\"{}\"", pushed.dropped, line.view());
    }
}

/* ---- the menu dialog --------------------------------------------------------
 * Outside free roam, with [ap] menu_popup=1. NFSU2_FN_DLG_BUTTONLESS takes a
 * printf string; a "" template sizes onto GenericDialog_SMALL/_MED/_LARGE,
 * which every frontend bundle carries. Never NULL: NFSU2_FN_DLG_PICK_TEMPLATE
 * passes it to strcmp unchecked.
 *
 * It cannot be escaped, so every show is paired with a frame countdown and an
 * unconditional dismiss. Off by default: a game dialog shown meanwhile shares
 * ShowDialog's one global dialog and can inherit its buttonless screen.
 * False when declined: a dialog of the player's own is never replaced. */
using show_buttonless_dialog = int __cdecl(const char *parent, const char *layout,
                                           const char *format, void *arguments);

bool menu_dialog_ready() {
    if (!settings::ini().menu_popup || g_menu_dialog.id) { return false; }
    return core::read_u8(game::dialog_suppressed) == 0 && read_u32(game::current_dialog) == 0 &&
           pointer_ok(read_u32(game::ui_data));
}

bool menu_dialog_show(const char *text) {
    if (!menu_dialog_ready()) { return false; }
    const char *arguments[1] = {text};
    /* "" for the parent too: it only supplies a control mask, and an unloaded
     * name falls back to the topmost screen. */
    const int id =
        game_function<show_buttonless_dialog>(game::fn::buttonless_dialog)("", "", "%s", arguments);
    if (!id) { return false; }

    g_menu_dialog.id = id;
    g_menu_dialog.frames_left = timing::menu_dialog_frames;
    return true;
}

} // namespace
} // namespace hud

bool hud::show_banner(std::string_view text) {
    const banner_widget found = find_banner_widget();
    if (!found.widget) { return false; }
    if (!error_string_found()) { return false; }

    g_lent.text.assign("{}", text);
    poke_u32(g_lent.error_string + 4, address_of(g_lent.text.c_str()));
    g_lent.lent = true;
    poke_u32(found.widget + region_message::latch, 0);
    poke_u32(found.owner + marker_processor::message, hash::string_error);
    g_published.count++;
    g_published.last_tick = GetTickCount();
    return true;
}

void hud::forget_connection() { g_notices.clear(); }

void hud::announce(std::string_view text) { push_notice(network::notice_kind::game, text, ""); }

void hud::notice_tick() {
    const banner_widget found = find_banner_widget();
    banner_frame frame;

    lent_string_tick(found);
    frame.now = GetTickCount();
    frame.widget = found.widget;
    frame.waiting_message = found.widget ? read_u32(found.owner + marker_processor::message) : 0;
    frame.shown_message = found.widget ? read_u32(found.widget + region_message::latch) : 0;
    frame.banners_published = g_published.count;
    frame.last_banner_tick = g_published.last_tick;
    frame.our_message = hash::string_error;
    frame.hud_shows_banner = found.widget && banner_draw_open(found.widget);
    const banner_action action = g_in_flight.timer.step(frame);
    const banner_report &report = g_in_flight.timer.report();

    if (found.widget && frame.hud_shows_banner != g_in_flight.hud_shows_logged &&
        g_notices.head_generation()) {
        const notice_queue::waiting_head waiting = g_notices.head();
        if (waiting.generation) {
            g_in_flight.hud_shows_logged = frame.hud_shows_banner;
            log("notice: gate hud={} flags=0x{:08X}{:08X} mask=0x{:08X}{:08X} next=\"{}\"",
                frame.hud_shows_banner ? "shows" : "hides",
                read_u32(found.widget + region_message::draw_flags + 4),
                read_u32(found.widget + region_message::draw_flags),
                read_u32(found.widget + region_message::draw_mask + 4),
                read_u32(found.widget + region_message::draw_mask), waiting.line.view());
        }
    }
    if (action == banner_action::wait) { return; }
    /* banner_action::no_widget: outside free roam, the menu dialog if it can
     * take the notice now; otherwise nothing is locked or rendered. */
    if (action == banner_action::no_widget && !menu_dialog_ready()) { return; }
    if (action == banner_action::lost) {
        const unsigned generation = g_notices.head_generation();
        if (generation != g_in_flight.lost_generation) {
            const notice_queue::waiting_head waiting = g_notices.head();
            g_in_flight.lost_generation = generation;
            log("notice: lost why={} after_ms={} message=0x{:08X} shown=0x{:08X} text=\"{}\"",
                banner_loss_text(report.loss), report.lost_after_ms, frame.waiting_message,
                frame.shown_message, waiting.line.view());
        }
        return;
    }
    const notice_queue::waiting_head waiting = g_notices.head();
    if (action == banner_action::confirmed) {
        g_notices.pop(g_in_flight.generation);
        log("notice: shown drawn_ms={} frames={} ms={} losses={} text=\"{}\"", report.drawn_ms,
            report.frames, report.shown_ms, report.losses, waiting.line.view());
        return;
    }
    if (!waiting.generation) { return; }
    if (action == banner_action::publish) {
        if (show_banner(waiting.line.view())) {
            g_notices.mark_published(waiting.generation);
            g_in_flight.generation = waiting.generation;
            g_in_flight.timer.published(frame.now, found.widget, g_published.count);
        }
        return;
    }
    if (!menu_dialog_show(waiting.line.c_str())) { return; }
    g_notices.pop(waiting.generation);
    g_published.last_tick = GetTickCount();

    log("notice: dialog text=\"{}\"", waiting.line.view());
}

/* Every frame, whatever else is enabled: the only way the dialog goes away. */
void hud::menu_dialog_tick() {
    if (!g_menu_dialog.id) { return; }
    if (--g_menu_dialog.frames_left > 0) { return; }

    game_function<void __cdecl(int)>(game::fn::dismiss_dialog)(g_menu_dialog.id);
    g_menu_dialog.id = 0;
}

/* An item this seed's .APUNLOCK maps to a race reads "Unlocked: <race>"; any
 * other "Received: <item>". */
void hud::on_notice(network::notice_kind kind, std::string_view text, std::string_view who,
                    long long item_id) noexcept {
    if (kind == network::notice_kind::game) { return; }
    if (kind != network::notice_kind::received) {
        push_notice(kind, text, who);
        return;
    }
    fixed_text<112> line;
    line.append("{}{}", career::is_race_item(item_id) ? "Unlocked: " : "Received: ", text);
    push_notice(kind, line.view(), who);
}
