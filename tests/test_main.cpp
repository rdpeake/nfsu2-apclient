/*
 * test_main.cpp - host tests for the client's pure code, built with the native
 * compiler (not mingw): crc32_add, the .APUNLOCK parser, and the id
 * encoders/decoder, against vectors generated from the apworld's own Python
 * (tests/gen_vectors.py); the performance-part grant step; the log ring; the
 * layout pass's per-record decision across a reconnect.
 *
 *   tests/run.sh
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string_view>

#include "network_thread.h"
#include "lookup/archipelago_ids.h"
#include "career/unlock_file.h"
#include "career/checks_sent.h"
#include "core/log.h"
#include "career/race_layout.h"
#include "parts/perf_part_grant.h"
#include "core/log_ring.h"

static int g_fail, g_pass;
static char g_dir[512];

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

/* ---- the embedding the parser expects --------------------------------- */
static int g_quiet = 1;
void core::log_detail::write_line(std::string_view format, std::format_args args) noexcept {
    if (g_quiet) { return; }
    printf("%s\n", std::vformat(format, args).c_str());
}

/* ---- helpers ------------------------------------------------------------ */
static FILE *open_vec(const char *name, const char *mode) {
    char p[1024];
    FILE *f;
    snprintf(p, sizeof p, "%s/%s", g_dir, name);
    f = fopen(p, mode);
    if (!f) {
        printf("FAIL cannot open %s\n", p);
        g_fail++;
    }
    return f;
}

static unsigned char *read_bin(const char *name, unsigned *n) {
    static unsigned char buf[career::unlock_file_max_bytes];
    FILE *f = open_vec(name, "rb");
    if (!f) {
        *n = 0;
        return buf;
    }
    *n = static_cast<unsigned>(fread(buf, 1, sizeof buf, f));
    fclose(f);
    return buf;
}

static int hexbytes(const char *h, unsigned char *out) {
    int n = 0;
    if (!strcmp(h, "-")) { return 0; }
    while (h[0] && h[1]) {
        unsigned v;
        sscanf(h, "%2x", &v);
        out[n++] = static_cast<unsigned char>(v);
        h += 2;
    }
    return n;
}

static void chomp(char *s) {
    size_t n = strlen(s);
    while (n && (s[n - 1] == '\n' || s[n - 1] == '\r')) { s[--n] = 0; }
}

/* ---- crc32 -------------------------------------------------------------- */
static void test_crc32(void) {
    char line[2048], kind[16], a[1024], b[1024];
    unsigned char ba[600], bb[600];
    FILE *f = open_vec("crc32.txt", "r");
    if (!f) { return; }
    while (fgets(line, sizeof line, f)) {
        unsigned want, got;
        if (sscanf(line, "%15s", kind) != 1) { continue; }
        if (!strcmp(kind, "one")) {
            int n;
            sscanf(line, "%*s %1023s %x", a, &want);
            n = hexbytes(a, ba);
            got = career::crc32_add(
                0, std::span<const unsigned char>(ba, static_cast<std::size_t>(n)));
            CHECK(got == want, "crc32(%s) = %08x, want %08x", a, got, want);
        }
        else if (!strcmp(kind, "chain")) {
            int na, nb;
            sscanf(line, "%*s %1023s %1023s %x", a, b, &want);
            na = hexbytes(a, ba);
            nb = hexbytes(b, bb);
            got = career::crc32_add(
                career::crc32_add(0,
                                  std::span<const unsigned char>(ba, static_cast<std::size_t>(na))),
                std::span<const unsigned char>(bb, static_cast<std::size_t>(nb)));
            CHECK(got == want, "chained crc32 = %08x, want %08x", got, want);
        }
    }
    fclose(f);
}

/* ---- ids ------------------------------------------------------------------ */
static void test_ids(void) {
    char line[512], kind[32];
    FILE *f = open_vec("ids.txt", "r");
    int n_none = 0, n_keyed = 0, n_items = 0;
    if (!f) { return; }
    while (fgets(line, sizeof line, f)) {
        long long off;
        int version;
        unsigned a, b, c;
        ids::location_key k;
        if (sscanf(line, "%31s", kind) != 1) { continue; }
        if (!strcmp(kind, "scheme")) {
            char hash[64];
            sscanf(line, "%*s %d %63s", &version, hash);
            CHECK(version == network::id_scheme_version, "id scheme version %d, apworld %d",
                  network::id_scheme_version, version);
            CHECK(hash == network::id_scheme_hash, "id scheme hash %s, apworld %s",
                  std::string(network::id_scheme_hash).c_str(), hash);
        }
        else if (!strcmp(kind, "slot_data_version")) {
            sscanf(line, "%*s %d", &version);
            CHECK(version == network::slot_data_version, "slot data version %d, apworld %d",
                  network::slot_data_version, version);
        }
        else if (!strcmp(kind, "sponsor")) {
            sscanf(line, "%*s %u %u %lld", &a, &b, &off);
            CHECK(ids::sponsor_slot_location(a, b) == off, "sponsor %u/%u encodes wrong", a, b);
            CHECK((k = ids::classify_location(off)).kind == ids::location_kind::sponsor &&
                      k.stage == a && k.ordinal == b,
                  "sponsor %lld decodes wrong", off);
            n_keyed++;
        }
        else if (!strcmp(kind, "win")) {
            sscanf(line, "%*s %u %u %u %lld", &a, &b, &c, &off);
            CHECK(ids::win_location(a, b, c) == off, "win %u/%u/%u encodes wrong", a, b, c);
            CHECK((k = ids::classify_location(off)).kind == ids::location_kind::win &&
                      k.stage == a && k.counter == b && k.win == c,
                  "win %lld decodes wrong", off);
            n_keyed++;
        }
        else if (!strcmp(kind, "perf")) {
            sscanf(line, "%*s %u %lld", &a, &off);
            CHECK(ids::perf_part_location(a) == off, "perf %u encodes wrong", a);
            CHECK((k = ids::classify_location(off)).kind == ids::location_kind::perf && k.part == a,
                  "perf %lld decodes wrong", off);
            n_keyed++;
        }
        else if (!strcmp(kind, "perfcar")) {
            sscanf(line, "%*s %u %u %lld", &a, &b, &off);
            CHECK(ids::perf_part_car_location(a, b) == off, "perfcar %u/%u encodes wrong", a, b);
            CHECK((k = ids::classify_location(off)).kind == ids::location_kind::perf_car &&
                      k.slot == a && k.part == b,
                  "perfcar %lld decodes wrong", off);
            n_keyed++;
        }
        else if (!strcmp(kind, "item_perf")) {
            ids::item_key ik;
            sscanf(line, "%*s %u %lld", &a, &off);
            CHECK(ids::perf_part_item(a) == off, "item perf %u wrong", a);
            CHECK((ik = ids::classify_item(off)).kind == ids::item_kind::part && !ik.slot &&
                      ik.part == a,
                  "item perf %lld decodes wrong", off);
        }
        else if (!strcmp(kind, "item_prog")) {
            ids::item_key ik;
            sscanf(line, "%*s %u %lld", &a, &off);
            CHECK(ids::perf_progressive_item(a) == off, "item prog %u wrong", a);
            CHECK((ik = ids::classify_item(off)).kind == ids::item_kind::progressive && !ik.slot &&
                      ik.category == a,
                  "item prog %lld decodes wrong", off);
        }
        else if (!strcmp(kind, "item_perf_slot")) {
            ids::item_key ik;
            sscanf(line, "%*s %u %u %lld", &a, &b, &off);
            CHECK(ids::perf_part_slot_item(a, b) == off, "item perf slot %u/%u wrong", a, b);
            CHECK((ik = ids::classify_item(off)).kind == ids::item_kind::part && ik.slot == a &&
                      ik.part == b,
                  "item perf slot %lld decodes wrong", off);
            n_items++;
        }
        else if (!strcmp(kind, "item_prog_slot")) {
            ids::item_key ik;
            sscanf(line, "%*s %u %u %lld", &a, &b, &off);
            CHECK(ids::perf_progressive_slot_item(a, b) == off, "item prog slot %u/%u wrong", a, b);
            CHECK((ik = ids::classify_item(off)).kind == ids::item_kind::progressive &&
                      ik.slot == a && ik.category == b,
                  "item prog slot %lld decodes wrong", off);
            n_items++;
        }
        else if (!strcmp(kind, "item_none")) {
            ids::item_key ik;
            sscanf(line, "%*s %lld", &off);
            CHECK((ik = ids::classify_item(off)).kind == ids::item_kind::none,
                  "item %lld is not a part item but decodes as kind %d", off,
                  static_cast<int>(ik.kind));
            n_items++;
        }
        else if (!strcmp(kind, "item_cash")) {
            sscanf(line, "%*s %lld", &off);
            CHECK(ids::cash_item == off, "Cash item offset %lld, apworld %lld", ids::cash_item,
                  off);
        }
        else if (!strcmp(kind, "none")) {
            sscanf(line, "%*s %lld", &off);
            CHECK((k = ids::classify_location(off)).kind == ids::location_kind::none,
                  "location %lld is not a fixed-block id but decodes as kind %d", off,
                  static_cast<int>(k.kind));
            n_none++;
        }
    }
    fclose(f);
    CHECK(n_keyed >= 500 && n_none >= 100, "ids.txt looks incomplete (%d keyed, %d other)", n_keyed,
          n_none);
    CHECK(n_items >= 1000, "ids.txt has only %d item decoder vectors", n_items);

    /* Inside a block's span but not a key of it. */
    {
        ids::location_key k;
        CHECK((k = ids::classify_location(ids::sponsor_location_block + 3)).kind ==
                  ids::location_kind::bad,
              "sponsor ordinal 3");
        CHECK((k = ids::classify_location(ids::win_location_block + 100)).kind ==
                  ids::location_kind::bad,
              "win n = 0");
        CHECK((k = ids::classify_location(ids::win_location_block + 136)).kind ==
                  ids::location_kind::bad,
              "win n = 36");
        CHECK((k = ids::classify_location(ids::perf_part_car_location_block + 68)).kind ==
                  ids::location_kind::bad,
              "perfcar idx 68");
        CHECK((k = ids::classify_location(ids::perf_part_location_block + 68)).kind ==
                  ids::location_kind::none,
              "perf idx 68");
        CHECK((k = ids::classify_location(ids::perf_part_car_location_block + 500)).kind ==
                  ids::location_kind::none,
              "perfcar slot 5");
        CHECK((k = ids::classify_location(-1)).kind == ids::location_kind::none, "negative offset");
    }
    {
        ids::item_key ik;
        CHECK((ik = ids::classify_item(ids::perf_slot_item_block + 70)).kind == ids::item_kind::bad,
              "slot item 70");
        CHECK((ik = ids::classify_item(ids::perf_slot_item_block + 500)).kind ==
                  ids::item_kind::none,
              "slot item slot 5");
        CHECK((ik = ids::classify_item(ids::perf_part_item_block + 68)).kind ==
                  ids::item_kind::none,
              "part item idx 68");
        CHECK((ik = ids::classify_item(ids::cash_item)).kind == ids::item_kind::none, "Cash");
    }
}

/* The progressive order the shop layer applies: rank within category in
 * ascending catalogue order (perf_shop.cpp perf_map_build). */
static void test_prog_order(void) {
    char line[512], kind[32];
    int rank[16] = {0};
    FILE *f = open_vec("ids.txt", "r");
    if (!f) { return; }
    while (fgets(line, sizeof line, f)) {
        int idx, cat, ord;
        if (sscanf(line, "%31s", kind) != 1 || strcmp(kind, "prog_order")) { continue; }
        sscanf(line, "%*s %d %d %d", &idx, &cat, &ord);
        CHECK(cat >= 0 && cat < 16, "category %d", cat);
        if (cat < 0 || cat >= 16) { continue; }
        CHECK(++rank[cat] == ord, "part %d: apworld copy %d, client rank %d", idx, ord, rank[cat]);
    }
    fclose(f);
}

/* ---- .APUNLOCK --------------------------------------------------------- */
static void test_apunlock(const char *base) {
    char name[256], line[512], kind[32];
    unsigned n;
    unsigned char *buf;
    FILE *f;
    int ok, want_ok = -1, row = 0, lbl = 0, i;
    unsigned crc = 0;

    static career::unlock_file file;
    snprintf(name, sizeof name, "%s.bin", base);
    buf = read_bin(name, &n);
    const std::expected<void, career::unlock_refusal> parsed =
        career::parse_unlock_file(name, std::span<const unsigned char>(buf, n), file);
    ok = parsed.has_value();
    const char *why = parsed ? "" : parsed.error().c_str();

    snprintf(name, sizeof name, "%s.expect", base);
    f = open_vec(name, "r");
    if (!f) { return; }
    while (fgets(line, sizeof line, f)) {
        int a, b, c, d, e;
        unsigned x;
        chomp(line);
        if (sscanf(line, "%31s", kind) != 1) { continue; }
        if (!strcmp(kind, "ok")) {
            sscanf(line, "%*s %d", &want_ok);
            CHECK(ok == want_ok, "%s: parse returned %d, want %d (%s)", base, ok, want_ok, why);
            if (!ok) { CHECK(file.gated_count == 0, "%s: refused but rows remain", base); }
        }
        else if (!strcmp(kind, "why")) {
            const char *w = line + 4;
            CHECK(strstr(why, w) != NULL, "%s: refusal \"%s\" lacks \"%s\"", base, why, w);
        }
        else if (!strcmp(kind, "rows")) {
            sscanf(line, "%*s %d", &a);
            CHECK(file.gated_count == a, "%s: %d rows, want %d", base, file.gated_count, a);
        }
        else if (!strcmp(kind, "row")) {
            sscanf(line, "%*s %d %d", &a, &b);
            CHECK(row < file.gated_count && file.gated[static_cast<std::size_t>(row)].race == a &&
                      file.gated[static_cast<std::size_t>(row)].item_offset == b,
                  "%s: row %d", base, row);
            row++;
        }
        else if (!strcmp(kind, "table_crc")) {
            sscanf(line, "%*s %x", &x);
            CHECK(file.table_crc == x, "%s: table crc %08x, want %08x", base, file.table_crc, x);
            crc = file.table_crc;
        }
        else if (!strcmp(kind, "col")) {
            unsigned char col[4];
            sscanf(line, "%*s %d %d %d %d %d", &a, &b, &c, &d, &e);
            col[0] = static_cast<unsigned char>(b);
            col[1] = static_cast<unsigned char>(c);
            col[2] = static_cast<unsigned char>(d);
            col[3] = static_cast<unsigned char>(e);
            crc = career::crc32_add(crc, col);
        }
        else if (!strcmp(kind, "content_crc")) {
            sscanf(line, "%*s %x", &x);
            CHECK(crc == x, "%s: content crc %08x, want %08x (bundle.unlock_content_crc)", base,
                  crc, x);
        }
        else if (!strcmp(kind, "name")) {
            int pos = 0;
            sscanf(line, "%*s %d %d %n", &a, &b, &pos);
            CHECK(a >= 0 && a < static_cast<int>(career::max_races) &&
                      file.location_offset[static_cast<std::size_t>(a)] == static_cast<unsigned>(b),
                  "%s: record %d location %u, want %d", base, a,
                  a >= 0 && a < static_cast<int>(career::max_races)
                      ? file.location_offset[static_cast<std::size_t>(a)]
                      : 0,
                  b);
            CHECK(file.seed_name(static_cast<unsigned>(a)) == line + pos,
                  "%s: record %d name \"%s\", want \"%s\"", base, a,
                  file.names[static_cast<std::size_t>(a)].c_str(), line + pos);
        }
        else if (!strcmp(kind, "names")) {
            sscanf(line, "%*s %d", &a);
            CHECK(file.named_count + file.hidden_count == a, "%s: %d names, want %d", base,
                  file.named_count + file.hidden_count, a);
        }
        else if (!strcmp(kind, "labels")) {
            sscanf(line, "%*s %d", &a);
            CHECK(file.label_count == a, "%s: %d labels, want %d", base, file.label_count, a);
        }
        else if (!strcmp(kind, "label")) {
            char want[256], got[256];
            int pos = 0;
            sscanf(line, "%*s %d %n", &a, &pos);
            snprintf(want, sizeof want, "%s", line + pos);
            const career::unlock_file::shop_label *label =
                file.find_label(static_cast<unsigned>(a));
            i = label ? static_cast<int>(label - file.labels.data()) : -1;
            CHECK(i == lbl, "%s: label %d found at %d, want %d", base, a, i, lbl);
            if (label) {
                snprintf(got, sizeof got, "%s|%s", label->item.c_str(), label->player.c_str());
                CHECK(!strcmp(got, want), "%s: label %d \"%s\", want \"%s\"", base, a, got, want);
            }
            lbl++;
        }
        else if (!strcmp(kind, "drawn")) {
            int pos = 0;
            sscanf(line, "%*s %d %n", &a, &pos);
            CHECK(file.seed_name(static_cast<unsigned>(a)) == line + pos,
                  "%s: record %d drawn as \"%s\", want \"%s\"", base, a,
                  file.names[static_cast<std::size_t>(a)].c_str(), line + pos);
        }
    }
    fclose(f);
    CHECK(want_ok >= 0, "%s: no ok line", base);
}

/* The server's checked list arrives before the .APUNLOCK is parsed; its race
 * locations still map once it is. */
static void test_checked_before_parse(void) {
    unsigned n;
    unsigned char *buf = read_bin("apunlock_full.bin", &n);
    static career::checks_sent checks;
    static career::unlock_file file;
    checks.forget();
    checks.mark_checked_on_server(20101);
    checks.mark_checked_on_server(20203);
    checks.mark_checked_on_server(20203);
    checks.mark_checked_on_server(career::no_location);
    const unsigned marks = checks.server_marks();
    const std::expected<void, career::unlock_refusal> parsed = career::parse_unlock_file(
        "apunlock_full.bin", std::span<const unsigned char>(buf, n), file);
    CHECK(parsed.has_value(), "parse: %s", parsed ? "" : parsed.error().c_str());
    auto checked = [&](unsigned race) {
        return race < career::max_races && checks.checked_on_server(file.location_offset[race]);
    };
    CHECK(checked(3) && checked(40), "races 3 and 40 checked on the server");
    CHECK(!checked(12) && !checked(5), "races 12 and 5 not checked");
    CHECK(!checked(7), "a sponsor race has no location of its own");
    CHECK(!checked(career::max_races), "out of range");
    checks.mark_checked_on_server(20203);
    CHECK(checks.server_marks() == marks, "a repeated mark does not wake the game thread");
    checks.mark_checked_on_server(21000);
    CHECK(checks.server_marks() != marks && checked(12), "a new mark wakes it");
    checks.forget();
    CHECK(!checked(3), "forgotten on a new session");

    /* The send latches: set once, forgotten on Connect. */
    CHECK(checks.mark_race_sent(9) && !checks.mark_race_sent(9) && checks.race_sent(9),
          "race latch");
    CHECK(checks.mark_win_sent(2, 1, 35) && checks.wins_sent(2, 1)[34] &&
              !checks.wins_sent(2, 0)[34],
          "win latch");
    CHECK(checks.mark_perf_car_sent(4, 67) && checks.perf_car_sent(4, 67) && !checks.perf_sent(67),
          "perf latches");
    CHECK(checks.mark_sponsor_slot_sent(7, 2) && checks.sponsor_slot_sent(7, 2), "sponsor latch");
    checks.forget();
    CHECK(!checks.race_sent(9) && !checks.win_sent(2, 1, 35) && !checks.perf_car_sent(4, 67) &&
              !checks.sponsor_slot_sent(7, 2),
          "forget clears every latch");

    /* The room's list: nothing until it is listed. */
    static career::room_locations room;
    constexpr long long base = 1000000;
    CHECK(!room.known(), "not known before a listing");
    const std::array<long long, 3> listed_ids = {base + ids::win_location(3, 0, 5),
                                                 base + ids::sponsor_slot_location(1, 0),
                                                 base + ids::perf_part_location(4)};
    career::room_locations::listing listed = room.replace(listed_ids, base);
    CHECK(room.known() && room.has_win(3, 0, 5) && !room.has_win(3, 0, 6) && room.wins(3, 0)[4] &&
              room.has_sponsor_slot(1, 0) && !room.has_sponsor_slot(1, 1),
          "listed locations");
    CHECK(listed.sponsor_slots == 1 && listed.wins == 1 && !listed.unchanged,
          "a new list is written: %u sponsor slots, %u wins", listed.sponsor_slots, listed.wins);

    /* A reconnect to the same room: the same set, in any order, is kept. */
    const std::array<long long, 3> same_ids = {listed_ids[2], listed_ids[1], listed_ids[0]};
    listed = room.replace(same_ids, base);
    CHECK(listed.unchanged && room.known() && room.has_win(3, 0, 5), "the same set is kept");

    /* One more, one fewer or one other location is a new set. */
    const std::array<long long, 4> more_ids = {listed_ids[0], listed_ids[1],
                                               base + ids::win_location(3, 0, 6), listed_ids[2]};
    listed = room.replace(more_ids, base);
    CHECK(!listed.unchanged && listed.wins == 2 && room.has_win(3, 0, 6), "a larger set is new");
    listed = room.replace(std::span(listed_ids).first(2), base);
    CHECK(!listed.unchanged && listed.wins == 1 && !room.has_win(3, 0, 6), "a smaller set is new");
    const std::array<long long, 2> other_ids = {base + ids::win_location(3, 1, 5), listed_ids[1]};
    listed = room.replace(other_ids, base);
    CHECK(!listed.unchanged && room.has_win(3, 1, 5) && !room.has_win(3, 0, 5),
          "another set of the same size is new");

    /* After a Connect nothing is known, so even the same set is written again. */
    room.forget();
    CHECK(!room.known(), "forgotten on Connect");
    listed = room.replace(other_ids, base);
    CHECK(!listed.unchanged && room.known(), "the first listing after a Connect is written");
}

/* ---- the performance-part grant step ------------------------------------ */
static int mask_eq(const parts::part_mask &m, unsigned a, unsigned b, unsigned c, unsigned d) {
    return m[0] == a && m[1] == b && m[2] == c && m[3] == d;
}

/* An every-car grant (`career`): the bit in every slot's granted mask. */
static void grant_all(std::array<parts::part_mask, 5> &owned, std::size_t word, unsigned bit) {
    for (parts::part_mask &slot : owned) { slot[word] |= bit; }
}

/* The fit rule: a part is left off when the car owns a better grade of its
 * conflict group, so arrival order never downgrades a car. Turbo 26/27/28
 * clear each other, as the shipped catalogue does. */
static void test_perf_fit_order(void) {
    parts::part_mask owned{};
    int t26[5] = {27, 28, -1, 0, 0};
    int t27[5] = {26, 28, -1, 0, 0};
    int t28[5] = {26, 27, -1, 0, 0};
    int free_part[5] = {-1, 0, 0, 0, 0};

    owned = {};
    owned[0] = 1u << 28;
    CHECK(parts::fit_ok(28, owned, t28), "the best grade fits");
    owned[0] |= 1u << 26;
    CHECK(!parts::fit_ok(26, owned, t26), "a lower grade after a better one is left off");
    owned[0] |= 1u << 27;
    CHECK(!parts::fit_ok(27, owned, t27), "a middle grade after the best is left off");
    owned = {};
    owned[0] = (1u << 26) | (1u << 27);
    CHECK(!parts::fit_ok(26, owned, t26) && parts::fit_ok(27, owned, t27),
          "one batch fits only its best grade");
    owned[0] |= 1u << 28;
    CHECK(parts::fit_ok(28, owned, t28), "a better grade arriving later fits");
    CHECK(parts::fit_ok(30, owned, free_part), "a part with no group always fits");
}

static void test_perf_grant(void) {
    std::array<parts::part_mask, 5> owned{};
    std::array<parts::part_mask, 5> car{}, added{};
    std::array<unsigned char, 5> occ = {1, 1, 0, 1, 0};
    parts::grant_outcome step;

    /* Nothing granted: nothing moves. */
    step = parts::grant_step(owned, car, occ, 0, added);
    CHECK(!step.any_added && !parts::any_part(step.frontend), "empty grant adds nothing");

    /* One every-car part arrives: it is added to every occupied car, and
     * only it. */
    grant_all(owned, 0, 1u << 3);
    step = parts::grant_step(owned, car, occ, 1, added);
    CHECK(step.any_added, "a new part is added");
    for (std::size_t slot = 0; slot < 5; slot++) {
        CHECK(occ[slot] ? mask_eq(added[slot], 8, 0, 0, 0) : mask_eq(added[slot], 0, 0, 0, 0),
              "slot %zu added %08x", slot, added[slot][0]);
    }
    CHECK(mask_eq(step.frontend, 8, 0, 0, 0), "frontend fits the new part");

    /* The next frame: nothing new, nothing fitted. A part the player took
     * off keeps its owned bit, so this is also the "removed part" case. */
    step = parts::grant_step(owned, car, occ, 1, added);
    CHECK(!step.any_added && !parts::any_part(step.frontend),
          "a part already owned is never re-added");

    /* A second part: only it is added; the first is not re-fitted. */
    grant_all(owned, 2, 1u << 1);
    step = parts::grant_step(owned, car, occ, 0, added);
    CHECK(step.any_added && mask_eq(added[0], 0, 0, 2, 0) && mask_eq(added[3], 0, 0, 2, 0),
          "second grant adds only the second part");
    CHECK(mask_eq(step.frontend, 0, 0, 2, 0), "frontend fits only the second part");

    /* A trade-in in slot 3 wipes its record; the active car is slot 0. The
     * new car gets every granted part; the frontend (slot 0) gets nothing. */
    car[3][0] = car[3][1] = car[3][2] = car[3][3] = 0;
    step = parts::grant_step(owned, car, occ, 0, added);
    CHECK(step.any_added && mask_eq(added[3], 8, 0, 2, 0) && mask_eq(added[0], 0, 0, 0, 0),
          "trade-in: only the new car gains");
    CHECK(!parts::any_part(step.frontend), "trade-in on another slot leaves the frontend alone");

    /* The same with the trade-in car active: its parts go to the frontend. */
    car[3][0] = car[3][2] = 0;
    step = parts::grant_step(owned, car, occ, 3, added);
    CHECK(mask_eq(step.frontend, 8, 0, 2, 0), "trade-in on the active slot fits the frontend");

    /* Active slot unknown: only what EVERY occupied car gained. */
    car[1][0] = 0;                /* one car lost part 3 */
    grant_all(owned, 1, 1u << 7); /* and a new part */
    step = parts::grant_step(owned, car, occ, -1, added);
    CHECK(mask_eq(added[1], 8, 0x80, 0, 0) && mask_eq(added[0], 0, 0x80, 0, 0),
          "unknown active: per-car adds");
    CHECK(mask_eq(step.frontend, 0, 0x80, 0, 0),
          "unknown active: frontend gets the common part only");

    /* An empty slot has granted bits withdrawn and gains nothing. */
    car[2][0] = 8 | 1;
    car[2][1] = 0x80;
    step = parts::grant_step(owned, car, occ, 2, added);
    CHECK(mask_eq(car[2], 1, 0, 0, 0) && mask_eq(added[2], 0, 0, 0, 0),
          "empty slot: granted bits withdrawn, others kept");
    CHECK(!parts::any_part(step.frontend), "empty active slot: frontend gets nothing");
}

/* `per_car`: each slot has its own granted mask. */
static void test_perf_grant_slots(void) {
    std::array<parts::part_mask, 5> owned{};
    std::array<parts::part_mask, 5> car{}, added{};
    std::array<unsigned char, 5> occ = {1, 1, 0, 0, 0};
    parts::grant_outcome step;

    /* A part for slot 1 goes to slot 1's car only. */
    owned[1][0] |= 1u << 5;
    step = parts::grant_step(owned, car, occ, 0, added);
    CHECK(step.any_added && mask_eq(added[1], 0x20, 0, 0, 0) && mask_eq(added[0], 0, 0, 0, 0),
          "slot item: only its slot gains");
    CHECK(mask_eq(car[0], 0, 0, 0, 0), "slot item: other cars untouched");
    CHECK(!parts::any_part(step.frontend),
          "slot item for another slot: the frontend (slot 0) gets nothing");

    /* A part for slot 2, which has no car yet: held, nothing written. */
    owned[2][1] |= 1u << 2;
    step = parts::grant_step(owned, car, occ, 0, added);
    CHECK(!step.any_added && mask_eq(car[2], 0, 0, 0, 0) && mask_eq(added[2], 0, 0, 0, 0),
          "empty slot: its part is held");

    /* A car arrives in slot 2, and is driven: it gets the held part, and the
     * frontend fits it. */
    occ[2] = 1;
    step = parts::grant_step(owned, car, occ, 2, added);
    CHECK(step.any_added && mask_eq(added[2], 0, 4, 0, 0) && mask_eq(car[2], 0, 4, 0, 0),
          "held part applied when a car occupies the slot");
    CHECK(mask_eq(step.frontend, 0, 4, 0, 0),
          "held part fitted on the frontend for the active slot");
    CHECK(mask_eq(added[0], 0, 0, 0, 0) && mask_eq(added[1], 0, 0, 0, 0),
          "held part goes nowhere else");

    /* A trade-in in slot 1 rebuilds the record: the slot's parts go to the
     * new car, because they belong to the slot. */
    car[1][0] = car[1][1] = car[1][2] = car[1][3] = 0;
    step = parts::grant_step(owned, car, occ, 0, added);
    CHECK(step.any_added && mask_eq(added[1], 0x20, 0, 0, 0) && mask_eq(car[1], 0x20, 0, 0, 0),
          "trade-in keeps the slot's parts");
    CHECK(mask_eq(added[2], 0, 0, 0, 0), "trade-in: other slots unchanged");

    /* An every-car grant on top reaches every occupied slot, and each slot
     * keeps its own parts. */
    for (parts::part_mask &slot : owned) { slot[3] |= 1u; }
    step = parts::grant_step(owned, car, occ, -1, added);
    CHECK(mask_eq(added[0], 0, 0, 0, 1) && mask_eq(added[1], 0, 0, 0, 1) &&
              mask_eq(added[2], 0, 0, 0, 1),
          "every-car grant reaches every occupied slot");
    CHECK(mask_eq(car[0], 0, 0, 0, 1) && mask_eq(car[1], 0x20, 0, 0, 1) &&
              mask_eq(car[2], 0, 4, 0, 1),
          "each slot keeps its own parts");
    CHECK(mask_eq(step.frontend, 0, 0, 0, 1), "unknown active: the frontend gets the common part");
    CHECK(mask_eq(car[3], 0, 0, 0, 0) && mask_eq(car[4], 0, 0, 0, 0), "empty slots hold nothing");
}

/* ---- the layout pass's per-record decision ------------------------------
 * One gated record through a session: read at its assigned tier and parked,
 * re-read parked, granted by its item, then read again by a second layout
 * pass (a reconnect), which must leave the granted race alone. */
static void test_layout_decide(void) {
    using career::layout_action;
    using career::layout_decide;
    CHECK(layout_decide(3, -1, false, 6) == layout_action::park,
          "first pass: learn the disk's 3 and park");
    CHECK(layout_decide(6, 3, false, 6) == layout_action::parked,
          "second pass, unapplied: already parked");
    CHECK(layout_decide(3, 3, true, 6) == layout_action::granted,
          "second pass, applied and at its tier: keep, do not park");
    CHECK(layout_decide(6, 3, true, 6) == layout_action::reapply,
          "applied but back at park: apply again");
    CHECK(layout_decide(1, 3, true, 6) == layout_action::reapply,
          "applied but at a foreign tier: apply again");
    CHECK(layout_decide(6, -1, false, 6) == layout_action::stale,
          "never seen unparked: no layout to read");
    CHECK(layout_decide(7, -1, false, 6) == layout_action::odd &&
              layout_decide(-1, -1, false, 6) == layout_action::odd,
          "neither a tier nor park: not gated");
    /* A seed that parks at 9: a record at 9 is parked, one at 6 is odd. */
    CHECK(layout_decide(9, 2, false, 9) == layout_action::parked &&
              layout_decide(6, 2, false, 9) == layout_action::odd,
          "park_tier 9");
    /* The tiers an item can restore are the stage range. */
    CHECK(layout_decide(5, -1, false, 6) == layout_action::park &&
              layout_decide(6, -1, false, 7) == layout_action::odd,
          "tier 5 is the last assigned tier");
    static_assert(layout_decide(3, -1, false, 6) == layout_action::park);
}

/* ---- the log ring ----------------------------------------------------------- */
static void test_logring(void) {
    static char storage[16];
    char out[64];
    core::log_ring ring{storage};
    std::size_t taken;

    CHECK(ring.put(std::string_view("abcdef")) && ring.put(std::string_view("ghij")), "puts fit");
    CHECK(!ring.put(std::string_view("0123456789")) && ring.take_dropped_lines() == 1,
          "overflow drops whole line");
    CHECK(ring.used() == 10, "used %zu", ring.used());
    taken = ring.take({out, 3});
    CHECK(taken == 3 && !memcmp(out, "abc", 3), "partial take");
    /* Wraps: 7 used, 9 free. */
    CHECK(ring.put(std::string_view("KLMNOPQRS")), "fills to capacity across the wrap");
    CHECK(!ring.put(std::string_view("x")) && ring.take_dropped_lines() == 1, "full ring refuses");
    CHECK(ring.take_dropped_lines() == 0, "the dropped count restarts");
    taken = ring.take(out);
    CHECK(taken == 16 && !memcmp(out, "defghijKLMNOPQRS", 16), "order kept across wrap");
    CHECK(ring.used() == 0 && ring.take(out) == 0, "empty after take");
}

static void test_path_and_charset(void) {
    char longp[300];
    int i;
    auto path = career::unlock_path_for_bundle("GLOBAL\\SEED_X.LZC");
    CHECK(path && path->view() == "GLOBAL\\SEED_X.APUNLOCK", "path");
    path = career::unlock_path_for_bundle("a.b\\GLOBALB.BUN");
    CHECK(path && path->view() == "a.b\\GLOBALB.APUNLOCK", "last dot");
    path = career::unlock_path_for_bundle("GLOBAL\\NODOT");
    CHECK(!path && path.error() == career::unlock_path_problem::no_dot, "no dot");
    for (i = 0; i < 255; i++) { longp[i] = 'x'; }
    longp[250] = '.';
    longp[255] = 0;
    path = career::unlock_path_for_bundle(longp);
    CHECK(path && path->size() == 259, "fits exactly");
    longp[250] = 'x';
    longp[252] = '.';
    path = career::unlock_path_for_bundle(longp);
    CHECK(!path && path.error() == career::unlock_path_problem::too_long, "too long");
    /* Every byte: letters, digits and these pass; '^' and '\n' are a space; the rest is '?'. */
    const std::string_view passes = " !\"#&'()*+,-./:;<=>?@[]_";
    int folded = 0;
    for (int c = 0; c < 256; c++) {
        const bool alphanumeric =
            (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        const bool kept =
            alphanumeric || (c && passes.find(static_cast<char>(c)) != std::string_view::npos);
        const bool line_break = c == '^' || c == '\n';
        const char want = line_break ? ' ' : kept ? static_cast<char>(c) : '?';
        if (core::drawable_char(static_cast<unsigned char>(c)) != want) { folded++; }
    }
    CHECK(folded == 0, "charset: %d bytes differ", folded);
    static_assert(core::drawable_char('$') == '?' && core::drawable_char('%') == '?' &&
                  core::drawable_char('^') == ' ');
}

int main(int argc, char **argv) {
    static const char *files[] = {
        "apunlock_full",     "apunlock_nolabels", "apunlock_badlabels", "apunlock_dollar",
        "apunlock_badmagic", "apunlock_version",  "apunlock_norows",    "apunlock_truncated",
        "apunlock_unsorted", "apunlock_noaprn",   "apunlock_aprncount", "apunlock_hiddenrow",
    };
    size_t i;
    snprintf(g_dir, sizeof g_dir, "%s", argc > 1 ? argv[1] : "tests/vectors");
    if (getenv("APU_VERBOSE")) { g_quiet = 0; }

    test_crc32();
    test_ids();
    test_prog_order();
    test_path_and_charset();
    test_perf_grant();
    test_perf_fit_order();
    test_perf_grant_slots();
    test_layout_decide();
    test_logring();
    for (i = 0; i < sizeof files / sizeof files[0]; i++) { test_apunlock(files[i]); }
    test_checked_before_parse();

    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
