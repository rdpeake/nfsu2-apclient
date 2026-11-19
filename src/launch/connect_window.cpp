/*
 * connect_window.cpp - the connection window: a login form until the launch
 * gate releases, then a status panel.
 *
 * It runs on its own thread, started from DllMain (launch::start_window).
 * Connect always replaces the running client with one built from the fields,
 * and a successful connect saves the fields to nfsu2_ap.ini. The window only
 * reports and records the player's choice; the gate releases itself
 * (launch_gate.cpp). A topmost window is not guaranteed to show over an
 * exclusive-fullscreen D3D9 device, so a mid-session disconnect may be
 * visible only in the log and on alt-tab.
 *
 * Everything here is the window thread's except the window handle, which
 * any thread reads to post a redraw.
 */
#include "launch/connect_window.h"
#include "launch/connection.h"
#include "launch/connection_refused.h"
#include "launch/launch_gate.h"
#include "settings.h"
#include "network_thread.h"
#include "parts/perf_shop.h"
#include "parts/perf_shop_hooks.h"
#include "career/race_unlocks.h"
#include "career/received_items.h"
#include "career/location_checks.h"
#include "career/unlock_file.h"
#include "core/fixed_text.h"
#include "core/log.h"
#include "core/module.h"
#include "lookup/timing.h"

#include <windows.h>

#include <atomic>

namespace launch {

using core::fixed_text;
using core::log;
using core::module;

namespace {

constexpr UINT redraw_message = WM_APP + 2;
constexpr UINT arming_failed_message = WM_APP + 3;

enum control_id : int {
    connect_button = 1001,
    offline_button = 1002,
    quit_button = 1003,
    status_label = 1004,
    host_field = 1005,
    slot_field = 1006,
    password_field = 1007,
    details_box = 1008,
};

constexpr char not_armed_text[] =
    "The seed could not be armed, so the game runs unmodified and disconnected.";

/* The login form's fields, as the player last left them. */
/* The window's fields; the password is never saved. */
struct login_fields {
    settings::login login;
    char password[64] = {};
};

struct window_record {
    std::atomic<HWND> window{nullptr};
#ifdef NFSU2_AP_DIAG
    bool details = true; /* the Details box: the shop's counters */
#else
    bool details = false;
#endif
    bool saved_fields = false;     /* this connection's fields are in the ini */
    bool status_panel_on = false;  /* the window has switched to the status panel */
    bool final_message_on = false; /* ...or to a final message that must not be redrawn */
    login_fields fields;
};
constinit window_record g_window;

using window_text = fixed_text<2400>;

/* The shop's call counters, behind the Details box. "rows" are calls into
 * the taken slots (action/painter/greyer, then how many AP answered), so
 * "never ran" and "ran and did nothing" can be told apart. */
void append_details(window_text &text) {
    const parts::shop_counters &counters = parts::counters();
    const seed_settings &seed = launch::seed();
    text.append(
        "\r\n\r\nseed {}, order {}: {} gated races, {} applied, {} checks queued this session.\r\n",
        seed.hash, seed.race_order, career::loaded_unlock_file().gated_count,
        career::races_applied(), career::checks_queued());
    text.append("shop: {}{}{}, rows {}/{}/{} (ours {}/{}/{}), members {}, messages {}, "
                "avail-narrowed {}, pkg {} (ours {}, {} bought), labels {}/{}; {} buys; "
                "refused {} cash, {} bought, {} busy, {} unkeyed; {}/{} received.",
                seed.perf_on ? "GOVERNED" : "off", seed.perf_per_car ? " per-car" : "",
                parts::shop_taken() ? "" : (seed.perf_on ? " NOT-TAKEN" : ""),
                counters.action_calls.load(), counters.paint_calls.load(),
                counters.grey_calls.load(), counters.actions_answered.load(),
                counters.paints_answered.load(), counters.greys_answered.load(),
                counters.member_paint_calls.load(), counters.message_calls.load(),
                counters.availability_narrowed.load(), counters.package_action_calls.load(),
                counters.package_actions_answered.load(), counters.package_purchases.load(),
                career::loaded_unlock_file().label_count, counters.labelled.load(),
                counters.purchases.load(), counters.refused_cash.load(),
                counters.refused_bought.load(), counters.refused_busy.load(),
                counters.unkeyed.load(), parts::granted_parts(), parts::grant_total());
#ifdef NFSU2_AP_DIAG
    /* Vanilla transactions seen in a shop; 0 for governed parts. */
    text.append("\r\nprobe in shop: buy {} pkg {} fit {}/{} owned {} VIOLATIONS {}.",
                counters.vanilla_purchases.load(), counters.vanilla_package_purchases.load(),
                counters.vanilla_installs.load(), counters.vanilla_group_installs.load(),
                counters.vanilla_owned_writes.load(), counters.vanilla_owned_violations.load());
#endif
}

void enable_login(HWND window, BOOL on) {
    EnableWindow(GetDlgItem(window, connect_button), on);
    EnableWindow(GetDlgItem(window, host_field), on);
    EnableWindow(GetDlgItem(window, slot_field), on);
    EnableWindow(GetDlgItem(window, password_field), on);
}

/* A headline, one line of counts, the last event, and the details. */
void show_status(HWND window) {
    const status_texts status = status_text();
    const gate_report gate = read_gate_report();
    const login_fields &fields = g_window.fields;
    window_text text;
    if (!gate.duplicate_client.empty() && !gate.released) {
        enable_login(window, FALSE);
        SetDlgItemTextA(window, status_label, gate.duplicate_client.c_str());
        return;
    }
    if (gate_decision() == gate_verdict::write_failed) {
        text.append("{}\r\n\r\n{}", not_armed_text, gate.why);
        SetDlgItemTextA(window, status_label, text.c_str());
        return;
    }
    using enum network::status;
    switch (launch::status()) {
        case idle:
            text.append("{}", status.detail.empty() ? "Enter the room details and press Connect."
                                                    : status.detail.c_str());
            break;
        case connecting:
        case room_info:
            text.append("Connecting to {}...", fields.login.host);
            break;
        case error:
        case disconnected:
            text.append("Waiting for {} (retry {}){}", fields.login.host, retry_count(),
                        gate.released ? "" : ", is the host right?");
            break;
        case refused:
            text.append("{}", connection_refused_text(status.detail.view(), fields.login.slot));
            if (!gate.released) { text.append("\r\nCorrect the fields and press Connect."); }
            break;
        case bad_slot_data:
            text.append("This room's seed cannot be played with this client.\r\n{}", status.detail);
            break;
        case disabled:
            text.append("This build cannot connect: {}", status.detail);
            break;
        case connected:
            text.append("Connected to {} as {}", fields.login.host, fields.login.slot);
            if (!gate.released) {
                text.append("\r\n{}",
                            gate.missing.empty() ? "Starting the game..." : gate.missing.c_str());
            }
            break;
    }

    if (!gate.startup_hint.empty()) { text.append("\r\n\r\n{}", gate.startup_hint); }
    if (seed_reached(seed_level::named)) {
        const network::check_counts counts = network::counts();
        text.append("\r\n\r\n");
        const int gated = career::loaded_unlock_file().gated_count;
        if (gated) { text.append("Races unlocked {}/{}    ", career::races_unlocked(), gated); }
        if (counts.locations) {
            text.append("Checks sent {}/{}    ", counts.checked, counts.locations);
        }
        text.append("Items received {}", career::items().size());
    }
    if (!status.last_event.empty()) { text.append("\r\nLast: {}", status.last_event); }
    if (g_window.details && gate.released && gate_applies(gate_decision())) {
        append_details(text);
    }
    SetDlgItemTextA(window, status_label, text.c_str());
}

void read_fields(HWND window) {
    login_fields &fields = g_window.fields;
    GetDlgItemTextA(window, host_field, fields.login.host, sizeof fields.login.host);
    GetDlgItemTextA(window, slot_field, fields.login.slot, sizeof fields.login.slot);
    GetDlgItemTextA(window, password_field, fields.password, sizeof fields.password);
}

/* The host and slot that connected, into nfsu2_ap.ini, so the next launch
 * starts with them. The password is never saved: a password key left by an
 * older client is removed. */
void save_fields() {
    const login_fields &fields = g_window.fields;
    const char *ini = module().ini_path;
    const bool saved = WritePrivateProfileStringA("ap", "host", fields.login.host, ini) &&
                       WritePrivateProfileStringA("ap", "slot", fields.login.slot, ini) &&
                       WritePrivateProfileStringA("ap", "password", nullptr, ini);
    if (saved) { log("config: saved file={}", ini); }
    else { log("config: ! not-saved error={} file={}", GetLastError(), ini); }
}

void show_final_message(HWND window, const char *message) {
    g_window.final_message_on = true;
    SetDlgItemTextA(window, status_label, message);
    EnableWindow(GetDlgItem(window, connect_button), FALSE);
    EnableWindow(GetDlgItem(window, offline_button), FALSE);
    SetWindowTextA(GetDlgItem(window, quit_button), "Close");
    SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

/* Connect: a fresh client for the fields as they are now; nothing the
 * previous connection delivered is kept. */
void connect_from_fields(HWND window) {
    read_fields(window);
    const login_fields &fields = g_window.fields;
    if (!fields.login.host[0]) {
        on_status(network::status::idle,
                  "Enter the room's host, for example archipelago.gg:38281.");
        return;
    }
    if (!fields.login.slot[0]) {
        on_status(network::status::idle, "Enter your slot name.");
        return;
    }
    if (!network::available()) {
        on_status(network::status::disabled, network::client_missing_text);
        return;
    }
    network::stop();
    forget_connection();
    g_window.saved_fields = false;
    log("gate: connect host={} slot={}", fields.login.host, fields.login.slot);
    on_status(network::status::connecting, fields.login.host);
    if (!network::start(fields.login.host, fields.login.slot, fields.password)) {
        on_status(network::status::error, "The client thread would not start.");
    }
}

/* Once the gate has armed the seed, the form becomes a status panel. */
void switch_to_status_panel(HWND window) {
    g_window.status_panel_on = true;
    enable_login(window, FALSE);
    EnableWindow(GetDlgItem(window, offline_button), FALSE);
    SetWindowTextA(GetDlgItem(window, quit_button), "Hide");
    SetWindowLongA(window, GWL_EXSTYLE, GetWindowLongA(window, GWL_EXSTYLE) & ~WS_EX_TOPMOST);
    SetWindowPos(window, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

LRESULT CALLBACK window_procedure(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    const bool released = gate_released();
    switch (message) {
        case WM_COMMAND:
            switch (LOWORD(wparam)) {
                case connect_button: {
                    const connect_permit permit;
                    if (permit) { connect_from_fields(window); }
                    return 0;
                }

                case offline_button:
                    log("gate: play-unmodified");
                    finish_gate(gate_verdict::offline);
                    DestroyWindow(window);
                    return 0;

                case quit_button:
                    if (released) {
                        ShowWindow(window, SW_HIDE);
                        return 0;
                    }
                    finish_gate(gate_verdict::quit);
                    DestroyWindow(window);
                    return 0;

                case details_box:
                    g_window.details = IsDlgButtonChecked(window, details_box) == BST_CHECKED;
                    if (!g_window.final_message_on) { show_status(window); }
                    return 0;
            }
            break;

        case redraw_message:
            if (status() == network::status::connected && !g_window.saved_fields && !released) {
                g_window.saved_fields = true;
                save_fields();
            }
            if (released && gate_applies(gate_decision()) && !g_window.status_panel_on) {
                switch_to_status_panel(window);
            }
            if (!g_window.final_message_on) { show_status(window); }
            return 0;

        case arming_failed_message: {
            fixed_text<700> text;
            text.append("{}\r\n\r\n{}", not_armed_text, read_gate_report().why);
            show_final_message(window, text.c_str());
            return 0;
        }

        case WM_TIMER:
            /* Counts change without a status change. */
            if (!g_window.final_message_on) { show_status(window); }
            return 0;

        case WM_CLOSE:
            /* After release this is a status panel, and closing it must not
             * end the game. Before release, closing is the quit choice. */
            if (released) {
                ShowWindow(window, SW_HIDE);
                return 0;
            }
            finish_gate(gate_verdict::quit);
            DestroyWindow(window);
            return 0;

        case WM_DESTROY:
            g_window.window = nullptr;
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(window, message, wparam, lparam);
}

struct control_place {
    int x, y, width, height;
};

HWND add_control(HWND parent, const char *window_class, const char *text, DWORD style,
                 DWORD extended_style, control_place place, int id, HFONT font) {
    const HWND control =
        CreateWindowExA(extended_style, window_class, text, WS_CHILD | WS_VISIBLE | style, place.x,
                        place.y, place.width, place.height, parent,
                        reinterpret_cast<HMENU>(static_cast<UINT_PTR>(id)), nullptr, nullptr);
    if (control && font) {
        SendMessageA(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    }
    return control;
}

} // namespace
} // namespace launch

void launch::redraw_window() {
    const HWND window = g_window.window;
    if (window) { PostMessageA(window, redraw_message, 0, 0); }
}

void launch::show_arming_failed() {
    const HWND window = g_window.window;
    if (window) { PostMessageA(window, arming_failed_message, 0, 0); }
}

std::string_view launch::connected_slot() { return g_window.fields.login.slot; }

DWORD WINAPI launch::window_thread(LPVOID) {
    const HFONT font = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    constexpr int width = 600;
    constexpr int height = 420;
    constexpr int label_x = 16;
    constexpr int field_x = 96;
    constexpr int field_width = 470;
    constexpr int buttons_y = 340;
    login_fields &fields = g_window.fields;
    fields.login = settings::ini().saved_login;

    WNDCLASSA window_class;
    window_class.style = 0;
    window_class.lpfnWndProc = window_procedure;
    window_class.cbClsExtra = 0;
    window_class.cbWndExtra = 0;
    window_class.hInstance = GetModuleHandleA(nullptr);
    window_class.hIcon = LoadIconA(nullptr, IDI_APPLICATION);
    window_class.hCursor = LoadCursorA(nullptr, IDC_ARROW);
    window_class.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    window_class.lpszMenuName = nullptr;
    window_class.lpszClassName = "NFSU2_AP";
    if (!RegisterClassA(&window_class)) {
        log("gate: ! no-window why=register-class error={}", GetLastError());
        finish_gate(gate_verdict::no_window);
        return 0;
    }
    const int left = (GetSystemMetrics(SM_CXSCREEN) - width) / 2;
    const int top = (GetSystemMetrics(SM_CYSCREEN) - height) / 3;
    const HWND window = CreateWindowExA(WS_EX_TOPMOST, "NFSU2_AP", window_title,
                                        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, left, top, width,
                                        height, nullptr, nullptr, window_class.hInstance, nullptr);
    if (!window) {
        log("gate: ! no-window why=create-window error={}", GetLastError());
        finish_gate(gate_verdict::no_window);
        return 0;
    }
    g_window.window = window;

    add_control(window, "STATIC", "Host:", 0, 0, {label_x, 20, 76, 18}, -1, font);
    add_control(window, "STATIC", "Slot:", 0, 0, {label_x, 50, 76, 18}, -1, font);
    add_control(window, "STATIC", "Password:", 0, 0, {label_x, 80, 76, 18}, -1, font);
    add_control(window, "EDIT", fields.login.host, WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE,
                {field_x, 16, field_width, 22}, host_field, font);
    add_control(window, "EDIT", fields.login.slot, WS_TABSTOP | ES_AUTOHSCROLL, WS_EX_CLIENTEDGE,
                {field_x, 46, field_width, 22}, slot_field, font);
    add_control(window, "EDIT", fields.password, WS_TABSTOP | ES_AUTOHSCROLL | ES_PASSWORD,
                WS_EX_CLIENTEDGE, {field_x, 76, field_width, 22}, password_field, font);
    add_control(window, "STATIC", "", 0, 0, {label_x, 114, width - 44, buttons_y - 124},
                status_label, font);
    add_control(window, "BUTTON", "Connect", WS_TABSTOP | BS_DEFPUSHBUTTON, 0,
                {label_x, buttons_y, 130, 28}, connect_button, font);
    add_control(window, "BUTTON", "Play unmodified", WS_TABSTOP | BS_PUSHBUTTON, 0,
                {156, buttons_y, 150, 28}, offline_button, font);
    add_control(window, "BUTTON", "Quit", WS_TABSTOP | BS_PUSHBUTTON, 0, {316, buttons_y, 110, 28},
                quit_button, font);
    add_control(window, "BUTTON", "Details", WS_TABSTOP | BS_AUTOCHECKBOX, 0,
                {446, buttons_y + 4, 120, 20}, details_box, font);
    CheckDlgButton(window, details_box, g_window.details ? BST_CHECKED : BST_UNCHECKED);

    show_status(window);
    ShowWindow(window, SW_SHOW);
    UpdateWindow(window);
    BringWindowToTop(window);
    SetForegroundWindow(window);
    SetFocus(GetDlgItem(window, fields.login.slot[0] ? connect_button : slot_field));
    SetTimer(window, 1, timing::status_redraw_ms, nullptr);
    log("gate: window thread={} ms={}", static_cast<unsigned>(GetCurrentThreadId()),
        GetTickCount() - module().load_tick);

    MSG message;
    while (GetMessageA(&message, nullptr, 0, 0) > 0) {
        const HWND live = g_window.window;
        if (!live || !IsDialogMessageA(live, &message)) {
            TranslateMessage(&message);
            DispatchMessageA(&message);
        }
    }
    /* Whatever closed the loop, the engine must not be left held. */
    finish_gate(gate_verdict::offline);
    log("gate: window-closed verdict={}", verdict_name(gate_decision()));
    return 0;
}
