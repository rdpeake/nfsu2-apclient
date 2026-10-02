/*
 * unlock_file.h - the `.APUNLOCK` file: which item opens which race, what
 * each race check is called and where it is sent, and what each shop check
 * holds.
 *
 * At the bundle's path with everything after the last '.' replaced by
 * APUNLOCK, so one file serves the .LZC and the .BUN. Written by the
 * apworld's bundle.unlock_file_bytes. A race is gated iff it has a row.
 *
 * Little-endian throughout:
 *
 *   table (required; the span content_crc covers)
 *     0   char[8]  "NFSU2APU"
 *     8   u16      format version, 1
 *     10  u16      row count
 *     12  rows     u16 career record index, u16 item offset (id - item_base)
 *                  strictly ascending by record
 *
 *   APRN (required) - the gated races' names and locations, in row order
 *     char[4] "APRN", u16 count (== row count), then per row:
 *     u16 record (== that row's record), u16 location offset
 *     (id - location_base, or 0xFFFF for a sponsor race, whose check is its
 *     stage's ordinal slot), u8 n, n bytes name
 *
 *   APRH (optional) - races that are checks without being gated (hidden races
 *     under `hidden_races: vanilla`). Same entry shape, strictly ascending by
 *     record, no record that is also a row, never 0xFFFF.
 *
 *   APNM (optional) - shop labels: what each performance-part check holds
 *     char[4] "APNM", u16 count, then per label, ascending by offset:
 *     u16 location offset, u8 n, n bytes item name, u8 m, m bytes receiving
 *     player (m = 0: this slot's own item)
 *
 * A malformed table or APRN refuses the seed. A malformed APNM is logged and
 * ignored (the shop then shows part names).
 *
 * No platform headers: the host tests compile it, and supply
 * core::log_detail::write_line (core/log.h).
 */
#ifndef NFSU2_AP_UNLOCK_FILE_H
#define NFSU2_AP_UNLOCK_FILE_H

#include "core/fixed_text.h"

#include <array>
#include <expected>
#include <span>
#include <string_view>

namespace career {

/* The engine's race count is always read; this is only the ceiling a file
 * is allowed to describe. */
inline constexpr unsigned max_races = 512;
inline constexpr unsigned max_shop_labels = 512; /* 54 parts x 5 slots = 270 */
inline constexpr unsigned no_location = 0xFFFFu; /* bundle.NO_LOCATION */
/* The largest file this build reads; one that fills the buffer is refused. */
inline constexpr unsigned unlock_file_max_bytes =
    12u + 4u * max_races + 6u + max_races * (5u + 40u) + 6u + max_shop_labels * (4u + 60u + 16u);

/* Why a file was refused, in words the launch gate shows the player. */
using unlock_refusal = core::fixed_text<400>;

struct unlock_file {
    /* A row of the table: a gated race and the item that opens it. */
    struct gated_race {
        unsigned short race = 0;        /* career record index */
        unsigned short item_offset = 0; /* item id - item_base */
    };
    /* What a performance-part check holds, by its location offset. */
    struct shop_label {
        unsigned short location_offset = 0;
        core::fixed_text<61> item;   /* bundle.LABEL_ITEM_MAX */
        core::fixed_text<17> player; /* bundle.LABEL_PLAYER_MAX; empty: this slot's own */
    };

    std::array<gated_race, max_races> gated{}; /* strictly ascending by race */
    int gated_count = 0;
    unsigned table_crc = 0; /* crc32 of the table span; content_crc chains onto it */
    /* Per career record: where its win is sent (offset from location_base,
     * no_location = none) and the name the seed gave it (empty = none). */
    std::array<unsigned short, max_races> location_offset{};
    std::array<core::fixed_text<41>, max_races> names{}; /* bundle.RACE_NAME_MAX */
    int named_count = 0;                                 /* APRN entries */
    int hidden_count = 0;                                /* APRH entries */
    std::array<shop_label, max_shop_labels> labels{};
    int label_count = 0;

    /* The seed's name for record `race`; empty for none. */
    std::string_view seed_name(unsigned race) const;
    /* The label of a location offset, or nullptr. Binary search. */
    const shop_label *find_label(unsigned offset) const;
};

/* Parses a whole file read into memory into `out`. `path` is for messages.
 * A refusal leaves no gated races in `out`. */
std::expected<void, unlock_refusal>
parse_unlock_file(std::string_view path, std::span<const unsigned char> bytes, unlock_file &out);

using unlock_path_text = core::fixed_text<260>;
enum class unlock_path_problem { no_dot, too_long };

/* The .APUNLOCK path for a bundle path: everything after the last '.'
 * replaced by APUNLOCK. */
std::expected<unlock_path_text, unlock_path_problem>
unlock_path_for_bundle(std::string_view bundle);

/* Reflected IEEE crc32 (zlib's), chainable: crc32_add(crc32_add(0, a), b)
 * equals Python's zlib.crc32(b, zlib.crc32(a)). */
unsigned crc32_add(unsigned crc, std::span<const unsigned char> bytes);

/* This seed's file, as the launch gate loaded it before the engine ran:
 * read-only after that. */
const unlock_file &loaded_unlock_file();
/* The gate's load. A refusal leaves nothing gated. */
std::expected<void, unlock_refusal> load_unlock_file(std::string_view path,
                                                     std::span<const unsigned char> bytes);

} // namespace career

#endif /* NFSU2_AP_UNLOCK_FILE_H */
