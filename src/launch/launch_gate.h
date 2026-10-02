/*
 * launch_gate.h - the launch gate: main() held until the player connects or
 * chooses otherwise, then the seed armed (launch_gate.cpp).
 */
#ifndef NFSU2_AP_LAUNCH_GATE_H
#define NFSU2_AP_LAUNCH_GATE_H

#include "core/fixed_text.h"
#include "launch/slot_data.h"

#include <expected>
#include <string_view>

namespace launch {

inline constexpr char window_title[] = "NFS Underground 2 Archipelago";

/* The player's choice, or the gate's own when there is none to make. */
enum class gate_verdict { none, proceed, offline, quit, no_window, write_failed };
gate_verdict gate_decision();
std::string_view verdict_name(gate_verdict verdict);
/* The one predicate that decides whether this mod changes anything at all.
 * Every other verdict leaves a vanilla game. */
constexpr bool gate_applies(gate_verdict verdict) { return verdict == gate_verdict::proceed; }

/* Records the player's choice (the first one wins) and wakes the gate. */
void finish_gate(gate_verdict verdict);
/* Connect's hold on the gate's decision while it replaces the client: held, and true, when the
 * gate has not decided and no other copy is loaded; the decision waits until it goes out of
 * scope. */
class connect_permit {
public:
    connect_permit();
    ~connect_permit();
    connect_permit(const connect_permit &) = delete;
    connect_permit &operator=(const connect_permit &) = delete;
    explicit operator bool() const { return held_; }

private:
    bool held_ = false;
};

/* Names the seed's bundle and save folder from slot data. Refused when they
 * are unusable, or, after release, name a seed other than the one armed.
 * Client thread. */
std::expected<void, refusal_text> name_seed_files(std::string_view seed_hash,
                                                  std::string_view save_leaf);

/* DllMain: the pre-hook at the top of main(), then the window's thread. On a
 * failure the gate is released unmodified. */
bool install_gate();
bool start_window();
/* A thread that looks for other copies, if not yet done, and names them in a
 * message box. Safe from DllMain. */
void warn_duplicate_client_later();

/* What the status panel shows of the gate, copied whole. */
struct gate_report {
    bool released = false;
    core::fixed_text<300> missing; /* holding a connected seed: the file it lacks */
    core::fixed_text<400> why;     /* a required write was refused, in words a player can act on */
    core::fixed_text<1600>
        duplicate_client; /* another copy is loaded: what to remove; the gate never proceeds */
    core::fixed_text<160>
        startup_hint; /* no first frame yet and the game not in front: what to do */
};
gate_report read_gate_report();
/* The gate has let the engine run. */
bool gate_released();

} // namespace launch

#endif /* NFSU2_AP_LAUNCH_GATE_H */
