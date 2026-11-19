/*
 * network_thread.h - the network thread (network_thread.cpp: apclientpp on its own thread) and the
 * game side, and what each calls on the other. The network thread never touches game memory; the
 * game side does every write, on the game thread, from the frame hook.
 *
 * Both kinds of translation unit include it: the game side (C++23, no exceptions) and
 * network_thread.cpp (C++20, exceptions), so it holds only standard types that need no library code
 * and never allocate. Every function is noexcept: an exception that reaches the seam ends the
 * process there, before it can unwind frames built without exceptions, which would run no
 * destructors and leave their locks held.
 */
#ifndef NFSU2_AP_NETWORK_THREAD_H
#define NFSU2_AP_NETWORK_THREAD_H

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace network {

/* The connection's status: every state but connected carries a reason. Its value is the guest
 * export's (nfsu2_ap_status_text). */
enum class status : int {
    idle,          /* nothing has been asked for yet */
    connecting,    /* socket opening */
    room_info,     /* the server spoke AP; Connect sent */
    connected,     /* slot connected and slot data accepted */
    refused,       /* the room said no; the detail carries its words */
    bad_slot_data, /* connected, but the slot data is unusable */
    error,         /* socket, TLS or DNS; the detail names the layer */
    disconnected,  /* we were connected and the socket went away */
    disabled,      /* built without the client half (see build_ap.sh) */
};

/* The game's career stages; both sides bound arrays by it, and the game side checks it against
 * nfsu2.h. */
inline constexpr int career_stages = 8;
/* Must equal the apworld's ids.scheme(); a mismatch is refused. */
inline constexpr int id_scheme_version = 1;
inline constexpr std::string_view id_scheme_hash = "86795670c2fc315c";
/* Must equal the apworld's output.SLOT_DATA_VERSION; a mismatch is refused. */
inline constexpr int slot_data_version = 3;

/* The seed's slot data, flattened. network_thread.cpp refuses what it cannot convert, a zero
 * content_crc and a foreign id scheme; launch::on_slot_data() refuses every other bad value. The
 * race layout and the item map are on disk (unlock_file.h), bound by content_crc. Every view is
 * borrowed for the call only. */
struct slot_data {
    int version = 0;
    int park_tier = 0; /* the tier the patch hoisted races to */
    int required_stages = 0;
    std::string_view race_order;  /* logged */
    std::string_view race_sanity; /* logged; nothing branches on it */
    /* seed_hash names the seed's files (seed_paths.h); save_leaf is the per-seed save folder, one
     * path component. */
    std::string_view seed_hash;
    std::string_view save_leaf;
    unsigned content_crc = 0; /* = bundle.unlock_content_crc(); compared by the layout pass */
    /* goals[s] = the career race that completes stage s, or -1; all -1 when stage_goals is absent
     * (logged). */
    std::span<const int> goals;
    /* "auto_send": leaving a stage sends its unsent races, sponsor-race slots and win-count checks.
     * Anything else is off, an unknown value logged; empty when absent. */
    std::string_view stage_exit_checks;
    /* "off", "career" (per part) or "per_car" (per part per garage slot); absent or unknown is
     * refused. */
    std::optional<std::string_view> perf_sanity;
    int perf_progressive = 0; /* 1 = progressive items per category, 0 = one item per part */
    int cash_item_amount = 0; /* cash per Cash item; 0 grants nothing */
    /* Applied on disk by the patch; logged only. hidden_races is empty when absent. */
    int race_payout_multiplier = 0;
    std::string_view hidden_races;
    /* Checked by network_thread.cpp against id_scheme_version and id_scheme_hash. */
    int id_scheme_version = 0;
    std::string_view id_scheme_hash;
    long long item_base = 0;
    long long location_base = 0;
};

/* A notice for the HUD banner. The network thread resolves every name through the data package.
 *   received  this slot received an item: text = the item's name, who = the sender, empty when
 *             it came from this slot's own world
 *   sent      an item from this slot's world went to another player: text = the item's name,
 *             who = the receiver
 *   hint, goal, server
 *             text = the whole line, who empty
 *   game      the mod's own notice; the network thread never passes it
 * Chat is never passed. The game side queues and condenses them (notice_queue.h). */
enum class notice_kind { received = 1, sent, hint, goal, server, game };

/* The most location ids the check queue holds: more than one seed can have (the game side checks
 * this at compile time), so a caller that queues each location once per connection never finds it
 * full. */
inline constexpr std::size_t check_queue_capacity = 2048;

/* The trackers' stored keys, numbered 0..tracker_keys-1, and the most one key's JSON or one bounce
 * holds, NUL included. */
inline constexpr int tracker_keys = 3;
inline constexpr std::size_t tracker_text_max = 2048;

/* The window's "checks sent n/m": the server's checked and total locations for this slot; 0/0 until
 * connected. */
struct check_counts {
    int checked = 0;
    int locations = 0;
};
/* Set packets sent, Set replies seen, Bounce packets sent. */
struct publish_counts {
    unsigned sets = 0;
    unsigned acknowledged = 0;
    unsigned bounces = 0;
};

/* The status detail of a build without the client half. */
inline constexpr std::string_view client_missing_text =
    "it was built without third_party/apclientpp, run ./fetch_ap_deps.sh and rebuild.";

/* ---- defined in network_thread.cpp, called from the game side ------------------------------- */

/* Starts the network thread and returns at once; false = it would not start. Calling it again
 * restarts it with the new fields. `uri` is "host[:port]" or ws:// / wss://. Connect only (the
 * window procedure). */
bool start(std::string_view uri, std::string_view slot, std::string_view password) noexcept;
/* Stops the network thread and drops the connection. Connect only, never in a frame. */
void stop() noexcept;
/* Queues every one of `location_ids`, or none: false when the queue is full. Sent once the seed
 * reaches launch::seed_level::sending. Any thread; never allocates. The server ignores a
 * duplicate. */
bool queue_checks(std::span<const long long> location_ids) noexcept;
/* StatusUpdate(CLIENT_GOAL), queued like a check and sent again on every later (re)connect of this
 * process. */
void queue_goal() noexcept;
/* Any thread. */
check_counts counts() noexcept;
publish_counts tracker_publish_counts() noexcept;
/* This binary contains the client half; false for the stub build. */
bool available() noexcept;

} // namespace network

/* ---- defined on the game side, called on the network thread --------------------------------
 * Non-blocking, no game-memory write: blocking stalls the network thread's poll loop, and an
 * unserviced socket can lose the slot. Each function lives in the folder its namespace names. */

namespace core {
/* One already-formatted line into nfsu2_ap.log (core/log.cpp). */
void log_line(std::string_view line) noexcept;
/* The folder holding this .asi, without a trailing backslash; set before the network thread starts
 * (core/module.cpp). */
std::string_view asi_folder() noexcept;
/* The folder holding the game's executable; empty if unknown (core/module.cpp). */
std::string_view game_folder() noexcept;
} // namespace core

namespace launch {
/* How far this connection's seed has got; each level implies the ones before it
 * (launch/connection.cpp).
 *   named     the slot data passed: the seed's settings and files are known; the files may
 *             since have refused it
 *   accepted  ...and the files have not refused it: the room's locations are this seed's
 *   verified  ...and the layout pass matched the files to the room's seed: race items apply,
 *             checks queue
 *   sending   ...and the room is connected: the network thread sends queued checks, so another
 *             room never receives them */
enum class seed_level { none, named, accepted, verified, sending };
/* The seed has reached `level` now. Any thread. */
bool seed_reached(seed_level level) noexcept;
/* The status, with `detail` empty for the happy states. Also from the game and window threads. */
void on_status(network::status status, std::string_view detail) noexcept;
void on_slot_data(const network::slot_data &slot_data) noexcept;
/* A missing or malformed key: bad_slot_data, which does not release the launch gate. */
void on_slot_data_error(std::string_view why) noexcept;
} // namespace launch

namespace career {
/* One ReceivedItems packet, applied together on the game thread with one career refresh.
 * `first_index` is the packet's `index` (item_list.h); -1 means the sender could not say, and
 * appends (career/received_items.cpp). */
void on_items(std::span<const long long> item_ids, int first_index) noexcept;
/* Locations the server has as checked (Connected, then each RoomUpdate, our own sends included).
 * Sets the send latches and confirms the pending part checks; a race's latch is set on the game
 * thread once the .APUNLOCK is loaded. Never changes the career: a new profile in the same seed
 * sends each check again. After on_slot_data() (career/location_checks.cpp). */
void on_checked_locations(std::span<const long long> location_ids) noexcept;
/* Every location the room has for this slot (missing plus checked), so the finale banner and the
 * stage-exit sweep touch only checks that exist. After on_slot_data()
 * (career/location_checks.cpp). */
void on_room_locations(std::span<const long long> location_ids) noexcept;
/* The part checks queued but not yet on the server's checked list, into `out` (as many as fit);
 * how many. Queued again on every connect (career/pending_part_checks.cpp). */
std::size_t pending_part_locations(std::span<long long> out) noexcept;
/* The most pending_part_locations() can hold: one per part per garage slot. */
inline constexpr std::size_t pending_part_locations_max = 68 * 5;
} // namespace career

namespace hud {
/* A notice for the banner (hud/notices.cpp). */
void on_notice(network::notice_kind kind, std::string_view text, std::string_view who,
               long long item_id) noexcept;
} // namespace hud

namespace trackers {
/* The room's data storage name of tracker key `key`, NUL-terminated into `out`; its length, 0 for
 * an unknown key (trackers/tracker_publish.cpp). */
std::size_t stored_key_name(int team, int slot, int key, std::span<char> out) noexcept;
/* The latest JSON of tracker key `key` into `out` when its version differs from `sent_version`,
 * which it updates; false when it does not. A connection starts at 0, so every value is set
 * again. */
bool take_stored(int key, unsigned &sent_version, std::span<char> out) noexcept;
/* The oldest waiting bounce's JSON into `out`; false when none waits. */
bool take_bounce(std::span<char> out) noexcept;
} // namespace trackers

#endif /* NFSU2_AP_NETWORK_THREAD_H */
