/*
 * connect_window.h - the connection window: a login form until the launch
 * gate releases, then a status panel (connect_window.cpp).
 */
#ifndef NFSU2_AP_CONNECT_WINDOW_H
#define NFSU2_AP_CONNECT_WINDOW_H

#include <windows.h>

#include <string_view>

namespace launch {

/* Asks the window to redraw its text. Any thread. */
void redraw_window();
/* The gate could not arm the seed: the window's final message. */
void show_arming_failed();
/* The window's thread; the gate starts it. */
DWORD WINAPI window_thread(LPVOID unused);
/* The slot the last Connect used. Read once the gate has proceeded, after
 * which Connect is refused. */
std::string_view connected_slot();

} // namespace launch

#endif /* NFSU2_AP_CONNECT_WINDOW_H */
