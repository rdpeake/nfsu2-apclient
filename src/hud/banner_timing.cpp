/*
 * banner_timing.cpp - see banner_timing.h.
 */
#include "hud/banner_timing.h"
#include "lookup/timing.h"

hud::banner_action hud::banner_timer::lose(unsigned now, banner_loss why) {
    in_flight_ = false;
    shown_message_tick_ = now; /* the gap starts again */
    report_.loss = why;
    report_.lost_after_ms = now - published_tick_;
    report_.losses++;
    return banner_action::lost;
}

hud::banner_action hud::banner_timer::step(const banner_frame &frame) {
    const unsigned now = frame.now;
    /* A long gap between frames is a loading screen. */
    if (last_frame_tick_ && now - last_frame_tick_ > timing::banner_stall_ms) {
        widget_tick_ = now;
    }
    last_frame_tick_ = now;
    if (frame.widget != widget_) {
        widget_ = frame.widget;
        widget_tick_ = now;
        shown_message_ = frame.shown_message;
        shown_message_tick_ = now;
    }
    else if (frame.shown_message != shown_message_) {
        shown_message_ = frame.shown_message;
        shown_message_tick_ = now;
    }

    if (in_flight_) {
        report_.frames++;
        if (!frame.widget || frame.widget != published_widget_) {
            return lose(now, banner_loss::rebuilt);
        }
        if (frame.banners_published != published_count_) { return lose(now, banner_loss::ours); }
        if (!frame.hud_shows_banner) { return lose(now, banner_loss::hidden); }
        if (frame.shown_message == frame.our_message && !drawn_tick_) {
            drawn_tick_ = now;
            report_.drawn_ms = now - published_tick_;
        }
        if (frame.waiting_message != frame.our_message) {
            return lose(now, frame.waiting_message ? banner_loss::replaced : banner_loss::undrawn);
        }
        if (frame.shown_message != frame.our_message) {
            if (frame.shown_message) { return lose(now, banner_loss::replaced); }
            if (now - published_tick_ >= timing::banner_grace_ms) {
                return lose(now, banner_loss::undrawn);
            }
        }
        if (now - published_tick_ < timing::banner_confirm_ms) { return banner_action::wait; }
        in_flight_ = false;
        report_.shown_ms = now - published_tick_;
        return banner_action::confirmed;
    }
    if (now - frame.last_banner_tick < timing::banner_gap_ms) { return banner_action::wait; }
    if (!frame.widget) { return banner_action::no_widget; }
    /* A closed gate is a pause or another HUD: settle again once it opens. */
    if (!frame.hud_shows_banner) {
        widget_tick_ = now;
        return banner_action::wait;
    }
    if (now - widget_tick_ < timing::banner_settle_ms) { return banner_action::wait; }
    if (now - shown_message_tick_ < timing::banner_gap_ms) { return banner_action::wait; }
    /* The game's own message waiting to be drawn. Our hash left undrawn by a
     * lost notice is not: publishing again replaces it. */
    if (frame.waiting_message && frame.waiting_message != frame.shown_message &&
        frame.waiting_message != frame.our_message) {
        return banner_action::wait;
    }
    return banner_action::publish;
}

void hud::banner_timer::published(unsigned now, unsigned widget, unsigned banners_published) {
    /* A confirmed notice starts a new count of losses. */
    const unsigned losses = report_.shown_ms ? 0 : report_.losses;
    in_flight_ = true;
    published_tick_ = now;
    published_widget_ = widget;
    published_count_ = banners_published;
    drawn_tick_ = 0;
    report_ = banner_report{};
    report_.losses = losses;
}

std::string_view hud::banner_loss_text(banner_loss loss) {
    switch (loss) {
        case banner_loss::hidden:
            return "hud-hidden";
        case banner_loss::undrawn:
            return "not-drawn";
        case banner_loss::replaced:
            return "game-message";
        case banner_loss::rebuilt:
            return "widget-rebuilt";
        case banner_loss::ours:
            return "replaced";
    }
    return "unknown";
}
