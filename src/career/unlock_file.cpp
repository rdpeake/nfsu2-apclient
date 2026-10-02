/*
 * unlock_file.cpp - parsing the `.APUNLOCK` file (format in unlock_file.h),
 * looking up its race names and shop labels, and crc32_add. Reading the file
 * from disk is launch/launch_gate.cpp's job; everything here works on bytes
 * already in memory, so the host tests can run it.
 */
#include "career/unlock_file.h"
#include "core/log.h"

#include <algorithm>

namespace career {

using core::fixed_text;
using core::log;

namespace {

constexpr std::string_view magic = "NFSU2APU";
constexpr unsigned format_version = 1u;
constexpr unsigned header_bytes = 12u;

/* The file the gate loaded. */
constinit unlock_file g_unlock;

unsigned read_u16(std::span<const unsigned char> bytes, unsigned at) {
    return static_cast<unsigned>(bytes[at]) | (static_cast<unsigned>(bytes[at + 1]) << 8);
}

bool section_is(std::span<const unsigned char> bytes, std::string_view tag) {
    return bytes.size() >= 6 && bytes[0] == tag[0] && bytes[1] == tag[1] && bytes[2] == tag[2] &&
           bytes[3] == tag[3];
}

/* `length` bytes at `at`, as the game's text path draws them, cut to fit. */
template <std::size_t Bytes>
void copy_drawable(fixed_text<Bytes> &out, std::span<const unsigned char> bytes, unsigned at,
                   unsigned length) {
    const std::span<const unsigned char> text = bytes.subspan(at, length);
    out.clear();
    out.append_drawable(std::string_view(reinterpret_cast<const char *>(text.data()), text.size()));
}

/* The optional APNM section. Never refuses: a problem is logged once and the
 * shop paints part names instead. */
void load_labels(std::string_view path, std::span<const unsigned char> bytes, unlock_file &file) {
    const std::size_t size = bytes.size();
    unsigned at = 6;
    unsigned last = 0;
    unsigned labels_read = 0;

    file.label_count = 0;
    if (!size) {
        log("unlock: labels count=0");
        return;
    }
    if (!section_is(bytes, "APNM")) {
        log("unlock: ! labels-ignored why=not-apnm bytes={} file=\"{}\"", size, path);
        return;
    }
    const unsigned count = read_u16(bytes, 4);
    if (count > max_shop_labels) {
        log("unlock: ! labels-ignored why=too-many count={} max={}", count, max_shop_labels);
        return;
    }
    for (labels_read = 0; labels_read < count; labels_read++) {
        if (at + 4 > size) { break; }
        const unsigned offset = read_u16(bytes, at);
        const unsigned item_length = bytes[at + 2];
        if (at + 3 + item_length + 1 > size) { break; }
        const unsigned player_length = bytes[at + 3 + item_length];
        if (at + 4 + item_length + player_length > size) { break; }
        if (labels_read && offset <= last) { break; }
        last = offset;
        unlock_file::shop_label &label = file.labels[labels_read];
        label.location_offset = static_cast<unsigned short>(offset);
        copy_drawable(label.item, bytes, at + 3, item_length);
        copy_drawable(label.player, bytes, at + 4 + item_length, player_length);
        at += 4 + item_length + player_length;
    }
    if (labels_read < count || at != size) {
        file.label_count = 0;
        log("unlock: ! labels-ignored why=malformed labels_read={}", labels_read);
        return;
    }
    file.label_count = static_cast<int>(count);

    log("unlock: labels count={}", file.label_count);
}

/* The required APRN section: the bytes it used. Without it no race check
 * could be sent. */
std::expected<unsigned, unlock_refusal>
load_names(std::string_view path, std::span<const unsigned char> bytes, unlock_file &file) {
    unlock_refusal why;
    const std::size_t size = bytes.size();
    unsigned at = 6;

    file.named_count = 0;
    file.location_offset.fill(static_cast<unsigned short>(no_location));
    for (fixed_text<41> &name : file.names) { name.clear(); }
    if (!section_is(bytes, "APRN")) {
        why.assign("{} has no APRN race names, re-apply the patch.", path);
        return std::unexpected(why);
    }
    const unsigned count = read_u16(bytes, 4);
    if (count != static_cast<unsigned>(file.gated_count)) {
        why.assign("{} names {} race(s) for {} row(s), re-apply the patch.", path, count,
                   file.gated_count);
        return std::unexpected(why);
    }
    for (unsigned k = 0; k < count; k++) {
        if (at + 5 > size || at + 5 + bytes[at + 4] > size ||
            read_u16(bytes, at) != file.gated[k].race) {
            why.assign("{} race name {} is truncated or out of order, re-apply the patch.", path,
                       k);
            return std::unexpected(why);
        }
        const unsigned race = read_u16(bytes, at);
        const unsigned length = bytes[at + 4];
        file.location_offset[race] = static_cast<unsigned short>(read_u16(bytes, at + 2));
        copy_drawable(file.names[race], bytes, at + 5, length);
        at += 5 + length;
    }
    file.named_count = static_cast<int>(count);
    return at;
}

/* The optional APRH section: the bytes it used, 0 if absent. */
std::expected<unsigned, unlock_refusal>
load_hidden(std::string_view path, std::span<const unsigned char> bytes, unlock_file &file) {
    const std::size_t size = bytes.size();
    unsigned at = 6;
    unsigned last = 0;

    file.hidden_count = 0;
    if (!section_is(bytes, "APRH")) { return 0; }
    const unsigned count = read_u16(bytes, 4);
    for (unsigned k = 0; k < count; k++) {
        bool bad = at + 5 > size;
        const unsigned race = bad ? 0 : read_u16(bytes, at);
        const unsigned location = bad ? 0 : read_u16(bytes, at + 2);
        const unsigned length = bad ? 0 : bytes[at + 4];
        bad = bad || at + 5 + length > size || race >= max_races || location == no_location;
        bad = bad || (k && race <= last);
        for (int gated = 0; !bad && gated < file.gated_count; gated++) {
            bad = file.gated[static_cast<std::size_t>(gated)].race == race;
        }
        if (bad) {
            unlock_refusal why;
            why.assign("{} hidden race {} is truncated, out of order, has no location or names a "
                       "gated race.",
                       path, k);
            return std::unexpected(why);
        }
        last = race;
        file.location_offset[race] = static_cast<unsigned short>(location);
        copy_drawable(file.names[race], bytes, at + 5, length);
        at += 5 + length;
    }
    file.hidden_count = static_cast<int>(count);
    return at;
}

} // namespace
} // namespace career

/* Bit at a time, no lookup table: the input is one file of under 1 KB plus
 * four bytes per row, once per profile load. The complement is internal,
 * which is what makes it chainable exactly like zlib.crc32(data, seed). */
unsigned career::crc32_add(unsigned crc, std::span<const unsigned char> bytes) {
    crc = ~crc;
    for (const unsigned char byte : bytes) {
        crc ^= byte;
        for (int bit = 0; bit < 8; bit++) { crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u))); }
    }
    return ~crc;
}

std::expected<career::unlock_path_text, career::unlock_path_problem>
career::unlock_path_for_bundle(std::string_view bundle) {
    /* The bound is tested first: the configured paths are fixed-size
     * buffers. */
    const std::string_view scanned = bundle.substr(0, std::min<std::size_t>(bundle.size(), 260));
    const std::size_t dot = scanned.rfind('.');
    if (dot == std::string_view::npos) { return std::unexpected(unlock_path_problem::no_dot); }
    if (dot + 9 >= 260) { return std::unexpected(unlock_path_problem::too_long); }

    unlock_path_text path;
    path.assign("{}APUNLOCK", scanned.substr(0, dot + 1));
    return path;
}

std::expected<void, career::unlock_refusal>
career::parse_unlock_file(std::string_view path, std::span<const unsigned char> bytes,
                          unlock_file &out) {
    const std::size_t size = bytes.size();
    unlock_refusal why;
    out.gated_count = 0;
    out.label_count = 0;
    out.table_crc = 0;

    if (size < header_bytes) {
        why.assign("{} is {} bytes, shorter than its {}-byte header.", path, size, header_bytes);
        return std::unexpected(why);
    }
    for (std::size_t i = 0; i < magic.size(); i++) {
        if (bytes[i] != static_cast<unsigned char>(magic[i])) {
            why.assign("{} does not start with {}, re-apply the patch.", path, magic);
            return std::unexpected(why);
        }
    }
    const unsigned version = read_u16(bytes, 8);
    if (version != format_version) {
        why.assign("{} is format version {} and this client reads version {}.", path, version,
                   format_version);
        return std::unexpected(why);
    }
    const unsigned count = read_u16(bytes, 10);
    if (!count) {
        why.assign("{} has no rows, re-apply the patch.", path);
        return std::unexpected(why);
    }
    if (count > max_races) {
        why.assign("{} claims {} rows, more than this client's {}.", path, count, max_races);
        return std::unexpected(why);
    }
    const unsigned table_bytes = header_bytes + 4u * count;
    if (table_bytes > size) {
        why.assign("{} is truncated at {} of {} bytes, re-apply the patch.", path, size,
                   table_bytes);
        return std::unexpected(why);
    }

    for (unsigned k = 0; k < count; k++) {
        const unsigned race = read_u16(bytes, header_bytes + 4u * k);
        const unsigned offset = read_u16(bytes, header_bytes + 4u * k + 2);
        if (race >= max_races) {
            why.assign("{} row {} names career record {}, past this client's {}.", path, k, race,
                       max_races);
            return std::unexpected(why);
        }
        /* Strictly ascending proves uniqueness in the same pass, and the
         * layout pass merges against this order. */
        if (k && race <= out.gated[k - 1].race) {
            why.assign(
                "{} row {} is not strictly ascending (record {} after {}), re-apply the patch.",
                path, k, race, static_cast<unsigned>(out.gated[k - 1].race));
            return std::unexpected(why);
        }
        out.gated[k].race = static_cast<unsigned short>(race);
        out.gated[k].item_offset = static_cast<unsigned short>(offset);
    }

    /* The table span only: the sections after it are outside content_crc on
     * both sides. */
    out.table_crc = crc32_add(0u, bytes.first(table_bytes));
    out.gated_count = static_cast<int>(count);
    log("unlock: read file=\"{}\" gated={} bytes={} crc=0x{:08X}", path, out.gated_count, size,
        out.table_crc);
    unsigned at = table_bytes;
    const std::expected<unsigned, unlock_refusal> names = load_names(path, bytes.subspan(at), out);
    const std::expected<unsigned, unlock_refusal> hidden =
        names ? load_hidden(path, bytes.subspan(at + *names), out) : names;
    if (!hidden) {
        out.gated_count = 0;
        return std::unexpected(hidden.error());
    }
    at += *names + *hidden;
    if (out.hidden_count) { log("unlock: hidden-checks count={}", out.hidden_count); }
    int with_location = 0;
    for (unsigned k = 0; k < count; k++) {
        if (out.location_offset[out.gated[k].race] != no_location) { with_location++; }
    }
    log("unlock: names count={} with_location={} sponsor={}", out.named_count, with_location,
        out.named_count - with_location);
    load_labels(path, bytes.subspan(at), out);
    return {};
}

std::string_view career::unlock_file::seed_name(unsigned race) const {
    return race < max_races ? names[race].view() : std::string_view();
}

const career::unlock_file::shop_label *career::unlock_file::find_label(unsigned offset) const {
    int low = 0;
    int high = label_count - 1;
    while (low <= high) {
        const int middle = (low + high) / 2;
        const shop_label &label = labels[static_cast<std::size_t>(middle)];
        if (label.location_offset == offset) { return &label; }
        if (label.location_offset < offset) { low = middle + 1; }
        else { high = middle - 1; }
    }
    return nullptr;
}

const career::unlock_file &career::loaded_unlock_file() { return g_unlock; }

std::expected<void, career::unlock_refusal>
career::load_unlock_file(std::string_view path, std::span<const unsigned char> bytes) {
    return parse_unlock_file(path, bytes, g_unlock);
}
