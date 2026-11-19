/*
 * network_thread.cpp - the Archipelago half of nfsu2_ap.asi. It touches no
 * game memory: it runs apclientpp on its own thread and hands what it learns
 * to the game side through network_thread.h.
 */
#define _WIN32_WINNT 0x0601
#define ASIO_STANDALONE
#define ASIO_NO_WIN32_LEAN_AND_MEAN
/* WSWRAP_NO_SSL comes from the build script for a --no-tls build. */

#include "network_thread.h"
#include "lookup/timing.h"

#ifndef NFSU2_AP_NO_CLIENT

#include <apclient.hpp>

#include "core/bounded_queue.h"

#include <windows.h>
#include <array>
#include <string>
#include <list>
#include <vector>
#include <map>
#include <set>
#include <span>
#include <thread>
#include <atomic>
#include <memory>
#include <cstdio>

namespace {

using launch::on_slot_data_error;
using launch::on_status;
using launch::seed_level;
using launch::seed_reached;
using network::notice_kind;
using network::status;

const char GAME_NAME[] = "Need for Speed Underground 2";

__attribute__((format(printf, 1, 2))) void log_printf(const char *format, ...) {
    char line[1024];
    va_list arguments;
    va_start(arguments, format);
    vsnprintf(line, sizeof(line), format, arguments);
    va_end(arguments);
    line[sizeof(line) - 1] = 0;
    core::log_line(line);
}

/* ---- files, through Win32 only ------------------------------------------ */
/* The folder holding the game's executable. */
std::string game_dir() {
    const std::string_view folder = core::game_folder();
    return folder.empty() ? std::string(".") : std::string(folder);
}

std::optional<std::string> read_file(const std::string &path) {
    HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) { return std::nullopt; }
    DWORD size = GetFileSize(file, NULL), got = 0;
    std::string text;
    bool read = size != INVALID_FILE_SIZE && size < 64u * 1024 * 1024;
    if (read) {
        text.resize(size);
        read = size == 0 || (ReadFile(file, &text[0], size, &got, NULL) && got == size);
    }
    CloseHandle(file);
    return read ? std::optional<std::string>(std::move(text)) : std::nullopt;
}

/* Written beside the target and moved over it, so a reader never sees half a
 * file. */
bool write_file(const std::string &path, const std::string &data) {
    std::string temporary = path + ".temporary";
    HANDLE file = CreateFileA(temporary.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) { return false; }
    DWORD put = 0;
    bool written = data.empty() ||
                   (WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &put, NULL) &&
                    put == data.size());
    CloseHandle(file);
    if (written) {
        written = MoveFileExA(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
    }
    if (!written) { DeleteFileA(temporary.c_str()); }
    return written;
}

/* ---- the data package cache ----------------------------------------------
 * <game folder>\archipelago\datapackage\<game>_<checksum>.json, one file per
 * game and checksum. A game name or checksum is folded to a safe file name.
 * Without a checksum (a server older than 0.3.2) nothing is cached and the
 * package is fetched each connect. */
class FileDataPackageStore final : public APDataPackageStore {
public:
    bool load(const std::string &game, const std::string &checksum, nlohmann::json &data) override {
        if (checksum.empty()) { return false; }

        const std::optional<std::string> text = read_file(path_for(game, checksum));
        if (!text) { return false; }
        data = nlohmann::json::parse(*text, nullptr, false);
        if (data.is_discarded() || !data.is_object()) { return false; }
        return true;
    }
    bool save(const std::string &game, const nlohmann::json &data) override {
        std::string checksum =
            data.is_object() ? data.value("checksum", std::string()) : std::string();
        if (checksum.empty()) { return false; }
        std::string root = game_dir() + "\\archipelago";
        CreateDirectoryA(root.c_str(), NULL);
        CreateDirectoryA((root + "\\datapackage").c_str(), NULL);
        std::string path = path_for(game, checksum);
        if (!write_file(path, data.dump())) {
            log_printf("datapackage: ! not-cached error=%lu file=\"%s\"", GetLastError(),
                       path.c_str());
            return false;
        }
        log_printf("datapackage: cached file=\"%s\"", path.c_str());
        return true;
    }

private:
    static std::string safe(const std::string &name) {
        std::string folded;
        for (const char ch : name) {
            const auto c = static_cast<unsigned char>(ch);
            folded += (c < 0x20 || strchr("<>:\"/\\|?*", c)) ? '_' : ch;
        }
        return folded;
    }
    static std::string path_for(const std::string &game, const std::string &checksum) {
        return game_dir() + "\\archipelago\\datapackage\\" + safe(game) + "_" + safe(checksum) +
               ".json";
    }
};

/* ---- the uuid ------------------------------------------------------------
 * One per machine, kept in nfsu2_ap.uuid beside the .asi. It needs only to be
 * unlikely to collide, so it is mixed from clocks and ids rather than drawn
 * from a cryptographic source (which would add an import). */
uint64_t mix64(uint64_t state) {
    state += 0x9E3779B97F4A7C15ULL;
    state = (state ^ (state >> 30)) * 0xBF58476D1CE4E5B9ULL;
    state = (state ^ (state >> 27)) * 0x94D049BB133111EBULL;
    return state ^ (state >> 31);
}

std::string machine_uuid() {
    std::string path = std::string(core::asi_folder()) + "\\nfsu2_ap.uuid";
    if (const std::optional<std::string> text = read_file(path)) {
        std::string id;
        for (char c : *text) {
            if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')) { id += c; }
        }
        if (id.size() == 32) { return id; }
    }
    LARGE_INTEGER qpc;
    FILETIME now;
    QueryPerformanceCounter(&qpc);
    GetSystemTimeAsFileTime(&now);
    const uint64_t high = mix64(static_cast<uint64_t>(qpc.QuadPart) ^
                                (static_cast<uint64_t>(GetCurrentProcessId()) << 32));
    const uint64_t low =
        mix64((static_cast<uint64_t>(now.dwHighDateTime) << 32 | now.dwLowDateTime) ^
              static_cast<uint64_t>(reinterpret_cast<uintptr_t>(&path)) ^ GetTickCount());
    char id[33];
    snprintf(id, sizeof(id), "%08x%08x%08x%08x", static_cast<unsigned>(high >> 32),
             static_cast<unsigned>(high), static_cast<unsigned>(low >> 32),
             static_cast<unsigned>(low));
    if (!write_file(path, std::string(id) + "\r\n")) {
        log_printf("client: ! uuid-unsaved uuid=%s file=\"%s\"", id, path.c_str());
    }
    return id;
}

/* ---- the client's state -------------------------------------------------
 * Made by the first network::start(), never under the loader lock, and never
 * destroyed: the process's end runs none of its destructors, so a thread left
 * running cannot terminate the game, and nothing here registers with atexit. */
struct client_state {
    FileDataPackageStore data_package_store;
    std::unique_ptr<APClient> ap;
    std::thread thread;
    std::string uri, slot, password, uuid;
    /* Client thread only: the checks taken off the game side's queue and held
     * until the seed is sending, every location sent in this process, the next
     * item index expected from the room, and the room's locations as the
     * Connected packet listed them. */
    std::array<long long, network::check_queue_capacity> checks_taken{};
    std::set<int64_t> checks_held;
    std::set<int64_t> checks_sent_this_process;
    int next_item_index = 0;
    std::set<int64_t> room_locations;
    /* Client thread only: each tracker key's name on this connection, the
     * version of its value sent on it, and whether the server has it. */
    char stored_name[network::tracker_keys][64] = {};
    unsigned stored_sent_version[network::tracker_keys] = {};
    bool stored_acknowledged[network::tracker_keys] = {};
};

/* Written by the first network::start(), before the client thread exists. */
constinit client_state *g_client = nullptr;

client_state &state() { return *g_client; }

/* Checks from the game side, taken by the client thread on every poll. */
constinit core::bounded_queue<long long, network::check_queue_capacity> g_checks_queued;
constinit std::atomic<bool> g_queue_full_logged{false};

/* Read by any thread; constant-initialised, so they need no code at load. */
constinit std::atomic<bool> g_run{false};
constinit std::atomic<bool> g_started{false};
/* `g_goal_reached` is sticky for the process; `g_goal_pending` means "not yet
 * sent on this connection". */
constinit std::atomic<bool> g_goal_reached{false};
constinit std::atomic<bool> g_goal_pending{false};
constinit std::atomic<int> g_checked_count{0}, g_location_count{0};
constinit std::atomic<unsigned> g_sets_sent{0}, g_set_replies{0}, g_bounces_sent{0};

size_t checks_queued_count() { return state().checks_held.size() + g_checks_queued.size(); }

/* Client thread: the game side's queue into the held set. */
void take_queued_checks() {
    client_state &client = state();
    const size_t taken = g_checks_queued.take(client.checks_taken);
    for (size_t i = 0; i < taken; i++) { client.checks_held.insert(client.checks_taken[i]); }
}

/* JSON object keys are strings, so numeric keys are parsed explicitly and a
 * non-numeric key is a reported error rather than a skipped one. `largest` is
 * the largest value the key may hold. */
bool key_to_int(const std::string &key, long long &out, long long largest = 0x7FFFFFFFLL) {
    if (key.empty()) { return false; }

    size_t i = 0;
    bool negative = (key[0] == '-');
    if (negative) { i = 1; }
    if (i >= key.size()) { return false; }
    long long value = 0;
    for (; i < key.size(); i++) {
        if (key[i] < '0' || key[i] > '9') { return false; }
        value = value * 10 + (key[i] - '0');
        if (value > largest) { return false; }
    }
    out = negative ? -value : value;
    return true;
}

/* Converts the slot data into network::slot_data and hands it to
 * launch::on_slot_data(). Returns false having reported why. */
bool parse_slot_data(const nlohmann::json &fields) {
    if (!fields.is_object()) {
        on_slot_data_error("The slot data is not a JSON object, is this an NFSU2 slot?");
        return false;
    }

    /* The strings are borrowed by launch::on_slot_data() for the call only. */
    const std::string race_order = fields.value("race_order", std::string());
    const std::string race_sanity = fields.value("race_sanity", std::string());
    const std::string seed_hash = fields.value("seed_hash", std::string());
    const std::string save_leaf = fields.value("save_leaf", std::string());
    const std::string stage_exit = fields.value("stage_exit_checks", std::string());
    const std::string hidden_races = fields.value("hidden_races", std::string());
    const auto perf_sanity = fields.find("perf_sanity");
    const bool has_perf_sanity = perf_sanity != fields.end() && perf_sanity->is_string();
    const std::string perf_sanity_text =
        has_perf_sanity ? perf_sanity->get<std::string>() : std::string();

    network::slot_data slot_data;
    slot_data.version = fields.value("version", 0);
    slot_data.park_tier = fields.value("park_tier", 6);
    slot_data.required_stages = fields.value("required_stages", 0);
    slot_data.perf_progressive = fields.value("perf_progressive", 0);
    slot_data.cash_item_amount = fields.value("cash_item_amount", 0);
    slot_data.race_payout_multiplier = fields.value("race_payout_multiplier", 1);
    slot_data.race_order = race_order;
    slot_data.race_sanity = race_sanity;
    slot_data.seed_hash = seed_hash;
    slot_data.save_leaf = save_leaf;
    slot_data.stage_exit_checks = stage_exit;
    slot_data.hidden_races = hidden_races;
    if (has_perf_sanity) { slot_data.perf_sanity = perf_sanity_text; }

    auto found = fields.find("content_crc");
    const long long crc =
        (found != fields.end() && found->is_number_integer()) ? found->get<long long>() : 0;
    if (crc == 0) {
        on_slot_data_error(
            "The slot data has no content_crc, regenerate the seed with a current apworld.");
        return false;
    }
    if (crc < 0 || crc > 0xFFFFFFFFLL) {
        char why[200];
        snprintf(why, sizeof(why), "content_crc %lld is not a 32-bit crc32.", crc);
        on_slot_data_error(why);
        return false;
    }
    slot_data.content_crc = static_cast<unsigned>(crc);

    /* stage_goals is expected; its absence is reported, not refused. */
    std::vector<int> goals(network::career_stages, -1);
    found = fields.find("stage_goals");
    if (found == fields.end() || !found->is_object()) {
        log_printf("slotdata: stage_goals-absent");
    }
    else {
        for (auto goal = found->begin(); goal != found->end(); ++goal) {
            long long stage;
            if (!key_to_int(goal.key(), stage) || stage < 0 || stage >= network::career_stages) {
                on_slot_data_error("stage_goals has an out-of-range key \"" + goal.key() + "\".");
                return false;
            }
            if (!goal.value().is_number_integer()) {
                on_slot_data_error("stage_goals[" + goal.key() + "] is not an integer.");
                return false;
            }
            goals[static_cast<size_t>(stage)] = goal.value().get<int>();
        }
    }
    slot_data.goals = goals;

    found = fields.find("id_scheme");
    if (found == fields.end() || !found->is_object()) {
        on_slot_data_error("The slot data has no id_scheme, is this an NFSU2 slot?");
        return false;
    }
    const nlohmann::json &ids = *found;
    const int id_version = ids.value("version", -1);
    const std::string id_hash = ids.value("hash", std::string());
    const std::string our_hash(network::id_scheme_hash);
    if (id_version != network::id_scheme_version) {
        char why[300];
        snprintf(
            why, sizeof(why),
            "The seed's id_scheme is version %d and this client's is %d, use the matching client.",
            id_version, network::id_scheme_version);
        on_slot_data_error(why);
        return false;
    }
    if (id_hash != our_hash) {
        char why[400];
        snprintf(why, sizeof(why),
                 "The seed's id_scheme hash %s is not this client's %s, use the matching client.",
                 id_hash.c_str(), our_hash.c_str());
        on_slot_data_error(why);
        return false;
    }
    const auto item_base = ids.find("item_base");
    const auto location_base = ids.find("location_base");
    if (item_base == ids.end() || location_base == ids.end() || !item_base->is_number_integer() ||
        !location_base->is_number_integer()) {
        on_slot_data_error("The id_scheme has no integer item_base or location_base.");
        return false;
    }
    slot_data.id_scheme_version = id_version;
    slot_data.id_scheme_hash = id_hash;
    slot_data.item_base = item_base->get<long long>();
    slot_data.location_base = location_base->get<long long>();

    launch::on_slot_data(slot_data);
    return true;
}

/* The window's "checks sent checked/locations". Client thread only. Counted
 * against the room's own locations, so a check the room does not have cannot
 * push the first past the second. */
void publish_counts() {
    client_state &client = state();
    const std::set<int64_t> &done = client.ap->get_checked_locations();
    if (client.room_locations.empty()) {
        g_checked_count.store(static_cast<int>(done.size()));
        g_location_count.store(
            static_cast<int>(done.size() + client.ap->get_missing_locations().size()));
        return;
    }
    int checked = 0;
    for (int64_t location : done) {
        checked += static_cast<int>(client.room_locations.count(location));
    }
    g_checked_count.store(checked);
    g_location_count.store(static_cast<int>(client.room_locations.size()));
}

/* Sends `locations` now. Client thread only. The server lists the new ones back
 * in a RoomUpdate, and the location-checked handler takes them from there
 * (make_client asks apclientpp for our own locations). */
void send_locations(const std::set<int64_t> &locations, const char *why) {
    client_state &client = state();
    if (locations.empty() || !client.ap) { return; }
    std::list<int64_t> sending(locations.begin(), locations.end());
    log_printf("client: sending count=%lu why=%s", static_cast<unsigned long>(sending.size()), why);
    client.ap->LocationChecks(sending);
}

/* ---- the trackers' state ------------------------------------------------ */
/* Bounces go to our own slot only; while the room cannot take them they are
 * dropped, since a position or a split is stale by the next connect. */
void publish_tracker_state(bool room_is_ours) {
    client_state &client = state();
    static char text[network::tracker_text_max];
    while (trackers::take_bounce(text)) {
        if (!room_is_ours) { continue; }
        const nlohmann::json data = nlohmann::json::parse(text, nullptr, false);
        if (data.is_discarded()) {
            log_printf("bounce: ! refused why=not-json text=%.200s", text);
            continue;
        }
        client.ap->Bounce(data, {}, {client.ap->get_player_number()});
        g_bounces_sent++;
    }
    if (!room_is_ours) { return; }
    for (int key = 0; key < network::tracker_keys; key++) {
        if (!trackers::take_stored(key, client.stored_sent_version[key], text)) { continue; }
        const nlohmann::json value = nlohmann::json::parse(text, nullptr, false);
        if (value.is_discarded()) {
            log_printf("publish: ! refused key=%s why=not-json text=%.300s",
                       client.stored_name[key], text);
            continue;
        }
        client.ap->Set(client.stored_name[key], nlohmann::json::object(), true,
                       {{"replace", value}});
        g_sets_sent++;
    }
}

/* Logged once per key per connection: the server has the value. */
void on_set_reply(const nlohmann::json &reply) {
    client_state &client = state();
    g_set_replies++;
    const std::string key = reply.value("key", std::string());
    for (int stored = 0; stored < network::tracker_keys; stored++) {
        if (key != client.stored_name[stored] || client.stored_acknowledged[stored]) { continue; }
        client.stored_acknowledged[stored] = true;
        log_printf("publish: set key=%s ack=1", client.stored_name[stored]);
    }
}

/* Our own bounces come back to every client of the slot, this one too. */
void on_bounced(const nlohmann::json &packet) {
    static unsigned ignored;
    const auto data = packet.find("data");
    if (data == packet.end() || !data->is_object()) { return; }
    const auto type = data->find("type");
    if (type == data->end() || !type->is_string() ||
        type->get<std::string>().compare(0, 6, "nfsu2_") != 0) {
        return;
    }
    ignored++;
    if (ignored == 1) { log_printf("bounce: echo-ignored"); }
}

/* ---- PrintJSON -> banner notices ------------------------------------------
 * Only what involves this slot, and never chat: items received and sent,
 * unfound hints, goals, releases/collects and server announcements. Join,
 * Part, Chat, Countdown, TagsChanged, Tutorial and command results are only
 * logged. */
void on_print(const APClient::PrintJSONArgs &print) {
    client_state &client = state();
    const int me = client.ap->get_player_number();
    const std::string &type = print.type;
    std::string line;
    try {
        line = client.ap->render_json(print.data);
    }
    catch (...) {
        line = "(unrenderable)";
    }
    log_printf("print: type=%s text=\"%s\"", type.empty() ? "none" : type.c_str(), line.c_str());

    if ((type == "ItemSend" || type == "ItemCheat") && print.item && print.receiving) {
        const int receiver = *print.receiving;
        const APClient::NetworkItem &sent_item = *print.item;
        const std::string item =
            client.ap->get_item_name(sent_item.item, client.ap->get_player_game(receiver));
        if (receiver == me) {
            std::string who;
            if (type == "ItemCheat") { who = "the server"; }
            else if (sent_item.player != me) {
                who = client.ap->get_player_alias(sent_item.player);
            }
            hud::on_notice(notice_kind::received, item, who,
                           static_cast<long long>(sent_item.item));
        }
        else if (sent_item.player == me) {
            const std::string who = client.ap->get_player_alias(receiver);
            hud::on_notice(notice_kind::sent, item, who, 0);
        }
        return;
    }
    if (type == "Hint" && print.item && print.receiving) {
        if (print.found && *print.found) { return; }
        const int receiver = *print.receiving;
        const APClient::NetworkItem &sent_item = *print.item;
        if (receiver != me && sent_item.player != me) { return; }
        const std::string item =
            client.ap->get_item_name(sent_item.item, client.ap->get_player_game(receiver));
        const std::string location = client.ap->get_location_name(
            sent_item.location, client.ap->get_player_game(sent_item.player));
        std::string hint = "Hint: ";
        hint +=
            receiver == me ? "your " + item : client.ap->get_player_alias(receiver) + "'s " + item;
        hint += " is at ";
        hint += sent_item.player == me
                    ? "your " + location
                    : client.ap->get_player_alias(sent_item.player) + "'s " + location;
        hud::on_notice(notice_kind::hint, hint, "", 0);
        return;
    }
    if (type == "Goal") {
        std::string goal = (print.slot && *print.slot == me)
                               ? std::string("You have completed your goal!")
                               : (print.slot ? client.ap->get_player_alias(*print.slot)
                                             : std::string("A player")) +
                                     " has completed their goal";
        hud::on_notice(notice_kind::goal, goal, "", 0);
        return;
    }
    if (type == "Release" || type == "Collect") {
        hud::on_notice(notice_kind::server, line, "", 0);
        return;
    }
    if (type == "ServerChat" && print.message) {
        std::string message = "Server: " + *print.message;
        hud::on_notice(notice_kind::server, message, "", 0);
        return;
    }
}

/* Builds the APClient and wires its handlers. Returns false having reported
 * why. Client thread only. */
bool make_client() {
    client_state &client = state();
    client.ap.reset();
    client.next_item_index = 0;
    try {
        /* The game name must match the apworld's `game` exactly or the room
         * refuses the slot with InvalidGame. */
        client.ap.reset(
            new APClient(client.uuid, GAME_NAME, client.uri, "", &client.data_package_store));
    }
    catch (const std::exception &e) {
        on_status(status::error, e.what());
        return false;
    }
    catch (...) {
        on_status(status::error, "The Archipelago client could not be created.");
        return false;
    }

    /* A location is checked once the server lists it: Connected's list, then each RoomUpdate,
     * which lists our own sends back, so a pending part check is confirmed as soon as the server
     * has it. */
    client.ap->set_receive_own_locations(true);
    client.ap->set_socket_connected_handler([] { on_status(status::connecting, "socket-open"); });
    client.ap->set_socket_error_handler([](const std::string &e) {
        /* The wording names the layer:
         *   'refused'/'connect'   TCP - nothing is listening there;
         *   'handshake'/'cert'    TLS - the socket opened, crypto failed;
         *   'TLS handshake failed' on a --no-tls build: the wrong .asi. */
        on_status(status::error, e);
    });
    client.ap->set_socket_disconnected_handler(
        [] { on_status(status::disconnected, "The connection to the room dropped."); });
    client.ap->set_room_info_handler([&client] {
        on_status(status::room_info, "");
        std::list<std::string> tags{"NFSU2"};
        /* items_handling 0b111: remote items, remote starting inventory and
         * our own items echoed back, so a reconnect replays the full list. */
        client.ap->ConnectSlot(client.slot, client.password, 0b111, tags, {0, 6, 0});
    });
    client.ap->set_slot_refused_handler([](const std::list<std::string> &errors) {
        /* The connection is left as it is; the window's Connect button
         * rebuilds the client with corrected fields. */
        std::string reasons;
        for (const std::string &reason : errors) {
            if (!reasons.empty()) { reasons += ", "; }
            reasons += reason;
        }
        on_status(status::refused, reasons);
    });
    client.ap->set_slot_connected_handler([&client](const nlohmann::json &slotdata) {
        log_printf("client: slot-connected player=%d", client.ap->get_player_number());
        if (!parse_slot_data(slotdata)) { return; }
        if (!seed_reached(seed_level::accepted)) {
            /* The game side refused this room (it reported why): nothing
             * this process sent or queued belongs to it. */
            log_printf("client: held why=seed-refused queued=%lu",
                       static_cast<unsigned long>(checks_queued_count()));
            return;
        }

        /* apclientpp fills its checked set from Connected before this runs. */
        std::set<int64_t> done = client.ap->get_checked_locations();
        {
            std::set<int64_t> all = client.ap->get_missing_locations();
            all.insert(done.begin(), done.end());
            client.room_locations = all;
            const std::vector<long long> ids(all.begin(), all.end());
            career::on_room_locations(ids);
        }
        publish_counts();

        /* Checks this process sent that the server lacks: the first send may
         * have died with the socket. */
        {
            size_t requeued = 0;
            for (int64_t location : client.checks_sent_this_process) {
                if (!done.count(location) && client.checks_held.insert(location).second) {
                    requeued++;
                }
            }
            /* Part checks a previous process queued that the server never listed. */
            std::array<long long, career::pending_part_locations_max> pending{};
            const size_t pending_count = career::pending_part_locations(pending);
            size_t pending_requeued = 0;
            for (size_t i = 0; i < pending_count; i++) {
                if (!done.count(pending[i]) && client.checks_held.insert(pending[i]).second) {
                    pending_requeued++;
                }
            }
            log_printf("client: requeued count=%lu pending=%lu",
                       static_cast<unsigned long>(requeued),
                       static_cast<unsigned long>(pending_requeued));
        }

        client.ap->StatusUpdate(APClient::ClientStatus::PLAYING);
        for (int key = 0; key < network::tracker_keys; key++) {
            trackers::stored_key_name(client.ap->get_team_number(), client.ap->get_player_number(),
                                      key, client.stored_name[key]);
            client.stored_sent_version[key] = 0;
            client.stored_acknowledged[key] = false;
        }
        log_printf("publish: reset keys=%d", network::tracker_keys);
        /* The room may be fresh, or the first send died with the socket. */
        if (g_goal_reached.load()) { g_goal_pending.store(true); }
    });
    client.ap->set_location_checked_handler([](const std::list<int64_t> &locations) {
        const std::vector<long long> ids(locations.begin(), locations.end());
        if (!ids.empty()) { career::on_checked_locations(ids); }
        publish_counts();
    });
    client.ap->set_items_received_handler([&client](const std::list<APClient::NetworkItem> &items) {
        std::vector<long long> ids;
        ids.reserve(items.size());
        for (const APClient::NetworkItem &item : items) {
            ids.push_back(static_cast<long long>(item.item));
        }
        /* NetworkItem::index is the absolute position in the slot's item
         * list; the game side needs the first one. */
        const int first = items.empty() ? -1 : items.front().index;
        log_printf("client: items count=%lu index=%d", static_cast<unsigned long>(ids.size()),
                   first);
        if (first > client.next_item_index) {
            /* Items were missed: ask for the whole list again, and re-send
             * every check in case ours were missed too. */
            log_printf("client: ! item-gap index=%d expected=%d", first, client.next_item_index);
            client.ap->Sync();
            if (seed_reached(seed_level::sending)) {
                send_locations(client.checks_sent_this_process, "item-gap");
            }
        }
        if (first == 0) { client.next_item_index = 0; }
        if (first >= 0 && first + static_cast<int>(ids.size()) > client.next_item_index) {
            client.next_item_index = first + static_cast<int>(ids.size());
        }
        if (!ids.empty()) { career::on_items(ids, first); }
    });
    client.ap->set_print_json_handler(
        std::function<void(const APClient::PrintJSONArgs &)>(on_print));
    client.ap->set_set_reply_handler(std::function<void(const nlohmann::json &)>(on_set_reply));
    client.ap->set_bounced_handler(on_bounced);
    return true;
}

void client_main() {
    client_state &client = state();
    WSADATA wsa;
    int started = WSAStartup(MAKEWORD(2, 2), &wsa);
    if (started) {
        char text[80];
        snprintf(text, sizeof(text), "Winsock is unavailable (WSAStartup error %d).", started);
        on_status(status::error, text);
        return;
    }
    if (client.uuid.empty()) { client.uuid = machine_uuid(); }
    if (!make_client()) { return; }

    log_printf("client: polling uri=%s slot=\"%s\"", client.uri.c_str(), client.slot.c_str());
    int throws = 0;
    while (g_run.load()) {
        try {
            /* Every outgoing check is sent from this thread, immediately
             * before poll(): apclientpp's connection is not safe to use from
             * two threads, so other threads only queue. */
            const bool room_is_ours = client.ap->get_state() == APClient::State::SLOT_CONNECTED &&
                                      seed_reached(seed_level::sending);
            take_queued_checks();
            if (room_is_ours && !client.checks_held.empty()) {
                std::set<int64_t> outgoing;
                outgoing.swap(client.checks_held);
                client.checks_sent_this_process.insert(outgoing.begin(), outgoing.end());
                send_locations(outgoing, "queued");
            }
            if (g_goal_pending.load() && room_is_ours) {
                g_goal_pending.store(false);
                log_printf("client: sending goal status=30");
                client.ap->StatusUpdate(APClient::ClientStatus::GOAL);
            }
            publish_tracker_state(room_is_ours);
            client.ap->poll();
            throws = 0;
        }
        catch (const std::exception &e) {
            log_printf("client: ! poll-threw what=\"%s\"", e.what());
            throws++;
        }
        catch (...) {
            log_printf("client: ! poll-threw what=unknown");
            throws++;
        }
        if (throws) {
            /* A burst of failures rebuilds the client; fewer are retried. */
            if (throws >= timing::throws_before_rebuild) {
                log_printf("client: rebuild failures=%d", throws);
                throws = 0;
                if (!make_client()) {
                    Sleep(timing::rebuild_fail_sleep_ms);
                    continue;
                }
            }
            Sleep(timing::retry_sleep_ms);
            continue;
        }
        Sleep(timing::poll_sleep_ms);
    }
    client.ap.reset();
    log_printf("client: stopped");
}

/* The thread's entry: an exception that escapes the poll loop's own catches
 * (the uuid, the handlers' setup) ends the client, not the game. */
void client_thread() noexcept {
    try {
        client_main();
    }
    catch (const std::exception &e) {
        log_printf("client: ! thread-threw what=\"%s\"", e.what());
        on_status(status::error, "The Archipelago client stopped on an internal error.");
    }
}

} /* namespace */

bool network::available() noexcept { return true; }

network::publish_counts network::tracker_publish_counts() noexcept {
    publish_counts counts;
    counts.sets = g_sets_sent.load();
    counts.acknowledged = g_set_replies.load();
    counts.bounces = g_bounces_sent.load();
    return counts;
}

bool network::start(std::string_view uri, std::string_view slot,
                    std::string_view password) noexcept {
    if (g_started.load()) {
        /* The fields may have changed: replaced, not retried. */
        core::log_line("client: restart why=connect");
        stop();
    }
    try {
        if (!g_client) {
            g_client = new client_state;
            log_printf("client: state-made thread=%lu", GetCurrentThreadId());
        }
        client_state &client = state();
        client.uri = uri;
        client.slot = slot;
        client.password = password;
        client.checks_sent_this_process.clear();
        client.room_locations.clear();
        client.checks_held.clear();
        g_checks_queued.clear();
        g_checked_count.store(0);
        g_location_count.store(0);
        g_run.store(true);
        client.thread = std::thread(client_thread);
    }
    catch (const std::exception &e) {
        g_run.store(false);
        log_printf("client: ! no-thread what=\"%s\"", e.what());
        return false;
    }
    g_started.store(true);
    return true;
}

bool network::queue_checks(std::span<const long long> location_ids) noexcept {
    if (location_ids.empty()) { return true; }
    if (g_checks_queued.push(location_ids)) {
        g_queue_full_logged.store(false);
        return true;
    }

    if (!g_queue_full_logged.exchange(true)) {
        log_printf("client: ! queue-full capacity=%d count=%d",
                   static_cast<int>(check_queue_capacity), static_cast<int>(location_ids.size()));
    }
    return false;
}

void network::queue_goal() noexcept {
    g_goal_reached.store(true);
    g_goal_pending.store(true);
}

void network::stop() noexcept {
    g_run.store(false);
    if (!g_started.load()) { return; }
    client_state &client = state();
    try {
        if (client.thread.joinable()) { client.thread.join(); }
    }
    catch (const std::exception &e) {
        /* The thread still runs and owns the client. */
        log_printf("client: ! join-failed what=\"%s\"", e.what());
        return;
    }
    client.ap.reset();
    g_started.store(false);
}

network::check_counts network::counts() noexcept {
    check_counts counts;
    counts.checked = g_checked_count.load();
    counts.locations = g_location_count.load();
    return counts;
}

#else /* NFSU2_AP_NO_CLIENT */

/* The stub, built when third_party/apclientpp is missing so the game side
 * still builds. It connects to nothing and says so; status::disabled never
 * releases the launch gate. */
bool network::available() noexcept { return false; }
bool network::start(std::string_view, std::string_view, std::string_view) noexcept {
    launch::on_status(status::disabled, client_missing_text);
    return false;
}
bool network::queue_checks(std::span<const long long>) noexcept { return false; }
void network::queue_goal() noexcept {}
void network::stop() noexcept {}
network::check_counts network::counts() noexcept { return {}; }
network::publish_counts network::tracker_publish_counts() noexcept { return {}; }

#endif
