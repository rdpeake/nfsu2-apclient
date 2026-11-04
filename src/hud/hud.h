/*
 * hud.h - what the player sees in the game: the free-roam HUD banner and its
 * notice queue, the menu dialog it falls back to, and the shared-pin chooser
 * with its pin banners. The ticks run on the game thread, from the frame
 * hook, in the order it calls them.
 */
#ifndef NFSU2_AP_HUD_H
#define NFSU2_AP_HUD_H

#include <string_view>

namespace hud {

/* Puts `text` on the free-roam banner now. False outside free roam, or when
 * the game's language table cannot lend it an entry. Game thread. */
bool show_banner(std::string_view text);
/* The banner's notice queue, once per frame. */
void notice_tick();
/* Dismisses the menu dialog once its time is up, once per frame. */
void menu_dialog_tick();
/* The mod's own announcement, queued for the banner. Any thread. */
void announce(std::string_view text);
/* launch::forget_connection's banner part: every waiting notice. */
void forget_connection();
/* PgUp/PgDn on a shared map pin, and the pin banners, once per frame. */
void pin_chooser_tick();

} // namespace hud

#endif /* NFSU2_AP_HUD_H */
