/*
 * banner_timing.h - when the HUD banner may take a notice, and whether the
 * notice stayed up. No Win32, host-tested.
 *
 * The game writes the banner too: the marker tick publishes the
 * neighbourhood name on every change, including the first frames after a
 * loading screen. banner_timer::step() decides once per frame from a
 * banner_frame.
 *
 * Published only when the widget has existed for timing::banner_settle_ms
 * with no frame stall and the draw flags open, no game message is pending, and
 * nothing has been shown for timing::banner_gap_ms. Shown only once it stays
 * ours and visible for timing::banner_confirm_ms; otherwise lost
 * (banner_timer::report), kept at the head and retried after the gap. The
 * timer only decides; the caller publishes and logs.
 */
#ifndef NFSU2_AP_BANNER_TIMING_H
#define NFSU2_AP_BANNER_TIMING_H

#include <string_view>

namespace hud {

/* publish: publish the head now and report it with banner_timer::published().
 * confirmed: pop the published notice. lost: keep it queued.
 * no_widget: no widget, so the caller may use another channel. */
enum class banner_action { wait, publish, confirmed, lost, no_widget };

/* Why a published notice was lost. */
enum class banner_loss {
    hidden,   /* the draw gate closed */
    undrawn,  /* the widget did not draw it within timing::banner_grace_ms */
    replaced, /* the game put its own hash up */
    rebuilt,  /* the widget was rebuilt or is gone */
    ours      /* another banner of ours went up */
};
std::string_view banner_loss_text(banner_loss loss);

/* What the game shows this frame. */
struct banner_frame {
    unsigned now = 0;    /* GetTickCount */
    unsigned widget = 0; /* the region-message widget, 0 when there is none (not free roam) */
    unsigned waiting_message = 0;   /* C+0x9B8, the hash waiting to be shown (0 = none) */
    unsigned shown_message = 0;     /* widget+0x24, the hash the widget last showed */
    unsigned banners_published = 0; /* banners this mod has published so far */
    unsigned last_banner_tick = 0;  /* GetTickCount of this mod's last banner of any kind */
    unsigned our_message = 0;       /* the hash this mod publishes under */
    /* the widget's draw gate is open; closed, the game hides the banner */
    bool hud_shows_banner = false;
};

/* The notice in flight, as the last step() left it. */
struct banner_report {
    banner_loss loss = banner_loss::hidden; /* set with banner_action::lost */
    unsigned lost_after_ms = 0;
    unsigned drawn_ms = 0; /* published to first drawn */
    unsigned frames = 0;   /* frames up */
    unsigned shown_ms = 0; /* published to confirmed */
    unsigned losses = 0;   /* losses before it was confirmed */
};

class banner_timer {
public:
    constexpr banner_timer() = default;
    banner_action step(const banner_frame &frame);
    void published(unsigned now, unsigned widget, unsigned banners_published);
    const banner_report &report() const { return report_; }

private:
    banner_action lose(unsigned now, banner_loss why);

    unsigned last_frame_tick_ = 0;
    unsigned widget_ = 0;
    unsigned widget_tick_ = 0;
    unsigned shown_message_ = 0;
    unsigned shown_message_tick_ = 0;
    bool in_flight_ = false;
    unsigned published_tick_ = 0;
    unsigned published_widget_ = 0;
    unsigned published_count_ = 0;
    unsigned drawn_tick_ = 0; /* 0 = not yet */
    banner_report report_;
};

} // namespace hud

#endif /* NFSU2_AP_BANNER_TIMING_H */
