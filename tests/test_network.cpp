/*
 * test_network.cpp - tests for network_thread.cpp, built as the .asi builds it (32-bit
 * Windows, C++20, exceptions, apclientpp), run under Wine, and included whole, so its
 * file-local client is reachable. The game side's seams are recorded here; the server's packets
 * go in through apclientpp's own message handler, so the checked locations take the path a
 * room's packets take.
 *
 *   tests/run.sh
 */
#include "network_thread.cpp"

#include <cstdio>
#include <string>
#include <vector>

static int g_fail, g_pass;

#define CHECK(cond, ...)                                \
    do {                                                \
        if (cond) g_pass++;                             \
        else {                                          \
            g_fail++;                                   \
            printf("FAIL %s:%d: ", __FILE__, __LINE__); \
            printf(__VA_ARGS__);                        \
            printf("\n");                               \
        }                                               \
    } while (0)

/* ---- the game side's seams, recorded ---------------------------------------------------- */
static std::vector<std::vector<long long>> g_checked_calls;
static std::vector<std::string> g_log;

void core::log_line(std::string_view line) noexcept { g_log.emplace_back(line); }
std::string_view core::asi_folder() noexcept { return "C:\\game\\scripts"; }
std::string_view core::game_folder() noexcept { return "C:\\game"; }
bool launch::seed_reached(seed_level) noexcept { return true; }
void launch::on_status(network::status, std::string_view) noexcept {}
void launch::on_slot_data(const network::slot_data &) noexcept {}
void launch::on_slot_data_error(std::string_view) noexcept {}
void career::on_items(std::span<const long long>, int) noexcept {}
void career::on_checked_locations(std::span<const long long> location_ids) noexcept {
    g_checked_calls.emplace_back(location_ids.begin(), location_ids.end());
}
void career::on_room_locations(std::span<const long long>) noexcept {}
std::size_t career::pending_part_locations(std::span<long long>) noexcept { return 0; }
void hud::on_notice(network::notice_kind, std::string_view, std::string_view, long long) noexcept {}
std::size_t trackers::stored_key_name(int, int, int, std::span<char>) noexcept { return 0; }
bool trackers::take_stored(int, unsigned &, std::span<char>) noexcept { return false; }
bool trackers::take_bounce(std::span<char>) noexcept { return false; }

/* ---- the server's side -------------------------------------------------------------------
 * APClient::onmessage is private; an explicit instantiation may name it, and hands it out
 * through a friend. */
using message_handler = void (APClient::*)(const std::string &);
struct message_handler_tag {
    friend message_handler apclient_message_handler(message_handler_tag);
};
template <message_handler Handler> struct message_handler_access {
    friend message_handler apclient_message_handler(message_handler_tag) { return Handler; }
};
template struct message_handler_access<&APClient::onmessage>;

/* One packet from the room, as the socket would hand it over. */
static void server_says(const std::string &packet) {
    (state().ap.get()->*apclient_message_handler(message_handler_tag{}))(packet);
}

static std::string room_update(const std::vector<long long> &checked) {
    std::string list;
    for (const long long location : checked) {
        if (!list.empty()) { list += ","; }
        list += std::to_string(location);
    }
    return R"([{"cmd":"RoomUpdate","hint_points":0,"checked_locations":[)" + list + "]}]";
}

static bool logged(const std::string &start) {
    for (const std::string &line : g_log) {
        if (line.rfind(start, 0) == 0) { return true; }
    }
    return false;
}

/* MultiServer's register_location_checks lists a slot's new checks back to that slot's clients
 * in a RoomUpdate; release and collect list the whole set the same way. */
static void test_room_update_lists_our_checks(void) {
    constexpr long long base = 0x4E46550000LL;
    const std::vector<long long> sent = {base + 700, base + 701};
    g_client = new client_state;
    state().uuid = "00000000000000000000000000000000";
    state().uri = "ws://localhost:1";
    CHECK(make_client(), "client made");

    send_locations({sent.begin(), sent.end()}, "test");
    CHECK(logged("client: sending count=2 why=test"), "send logged");
    CHECK(state().ap->get_checked_locations().empty(), "a send is not checked before the server");
    CHECK(network::counts().checked == 0, "count before the echo: %d", network::counts().checked);

    server_says(room_update(sent));
    CHECK(g_checked_calls.size() == 1, "the echo reached the game side: %zu calls",
          g_checked_calls.size());
    CHECK(!g_checked_calls.empty() && g_checked_calls[0] == sent, "the echo's locations");
    CHECK(state().ap->get_checked_locations().size() == 2, "checked after the echo");
    CHECK(network::counts().checked == 2, "count after the echo: %d", network::counts().checked);

    /* A second listing of the same checks is nothing new. */
    server_says(room_update(sent));
    CHECK(g_checked_calls.size() == 1, "a repeat is dropped: %zu calls", g_checked_calls.size());

    /* A collect lists the whole set: only the new one goes on. */
    server_says(room_update({base + 700, base + 701, base + 702}));
    CHECK(g_checked_calls.size() == 2 && g_checked_calls[1] == std::vector<long long>{base + 702},
          "a collect's new location");

    /* Control: apclientpp's default marks a send checked as it goes out and drops the echo. */
    CHECK(make_client(), "client remade");
    state().ap->set_receive_own_locations(false);
    g_checked_calls.clear();
    send_locations({sent.begin(), sent.end()}, "control");
    server_says(room_update(sent));
    CHECK(g_checked_calls.empty(), "control: the default drops the echo: %zu calls",
          g_checked_calls.size());
    state().ap.reset();
}

int main(void) {
    test_room_update_lists_our_checks();
    printf("network: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
