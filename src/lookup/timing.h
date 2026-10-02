/*
 * timing.h - every wait, pace and retry in nfsu2_ap.asi, one line each, the
 * unit in the name (_ms milliseconds, _frames rendered frames). Constants
 * only: the network thread and the host tests include it too.
 */
#ifndef NFSU2_AP_TIMING_H
#define NFSU2_AP_TIMING_H

namespace timing {

/* ---- before the engine runs (launch/launch_gate.cpp, launch/connect_window.cpp) --- */
inline constexpr unsigned gate_wait_ms = 50u; /* the hold loop waits this long for the window */
inline constexpr unsigned files_recheck_ms = 1000u; /* a missing seed file is looked for again */
/* the window redraws: counts change without a status */
inline constexpr unsigned status_redraw_ms = 500u;
/* release to first frame: what the game does, logged */
inline constexpr unsigned startup_watch_ms = 5000u;
inline constexpr unsigned startup_poll_ms = 100u; /* the watch looks for the first frame */
inline constexpr int startup_watch_reports = 24;  /* reports before the watch stops (two minutes) */

/* ---- the network thread (network_thread.cpp) ------------------------- */
inline constexpr unsigned poll_sleep_ms = 20u; /* between polls: queued checks wait at most this */
inline constexpr unsigned retry_sleep_ms = 500u; /* after poll() threw */
/* after the APClient could not be rebuilt */
inline constexpr unsigned rebuild_fail_sleep_ms = 5000u;
inline constexpr int throws_before_rebuild = 10; /* throws in a row that rebuild the APClient */

/* ---- the game thread, every frame (frame_hook.cpp and its steps) ------- */
inline constexpr unsigned check_poll_ms = 50u; /* the check poll runs; a win is queued within it */
/* a loaded stage must hold this long before it is acted on */
inline constexpr unsigned stage_settle_ms = 3000u;
inline constexpr int race_items_per_frame = 24; /* race items applied in one frame */
inline constexpr int race_apply_attempts = 3;   /* failed applies before a race item is refused */
/* the unlock-all notice repeats at most this often */
inline constexpr unsigned unlock_all_tell_ms = 10000u;
inline constexpr int menu_dialog_frames = 200; /* a menu dialog notice is dismissed after (~3 s) */
inline constexpr int pin_retry_frames = 120;   /* a declined pin banner is retried for (~2 s) */

/* ---- the trackers' state (trackers/tracker_state.cpp, trackers/tracker_publish.cpp) --- */
/* the stored keys (career, offers, live) are read, compared and Set at most this often */
inline constexpr unsigned stored_compare_ms = 1000u;
/* the position is bounced at most this often */
inline constexpr unsigned position_bounce_ms = 5000u;
/* the publish counters are logged at most this often */
inline constexpr unsigned tracker_summary_ms = 60000u;
inline constexpr unsigned bounce_log_ms = 10000u; /* a position bounce's log line */

/* ---- banner notices (hud/banner_timing.cpp) ---------------------------- */
inline constexpr unsigned banner_gap_ms = 4000u; /* nothing shown for this long before a notice */
inline constexpr unsigned banner_settle_ms = 3000u;  /* free roam settled after a load */
inline constexpr unsigned banner_confirm_ms = 1500u; /* a notice must stay ours and visible */
inline constexpr unsigned banner_grace_ms = 500u; /* for the widget to pick up a published hash */
inline constexpr unsigned banner_stall_ms = 500u; /* a frame gap this long is a load */

/* ---- the log and the save folder (core/log.cpp, launch/seed_save_folder.cpp) --- */
inline constexpr unsigned log_period_ms = 100u;        /* the writer drains the ring */
inline constexpr unsigned log_final_wait_ms = 250u;    /* the last drain at exit may take */
inline constexpr unsigned save_root_wait_ms = 120000u; /* the engine's save tree is waited for */
inline constexpr unsigned save_root_poll_ms = 250u;    /* ...and looked for this often */

} // namespace timing

#endif /* NFSU2_AP_TIMING_H */
