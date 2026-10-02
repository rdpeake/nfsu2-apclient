/*
 * seed_paths.h - the names a seed's files go by, derived from its slot data
 * as the apworld's installer writes them (installer.bundle_keys,
 * patch.build_payload), plus the WidescreenFix save-folder value and the
 * path join the save root is found with. No Win32, host-tested.
 */
#ifndef NFSU2_AP_SEED_PATHS_H
#define NFSU2_AP_SEED_PATHS_H

#include "core/fixed_text.h"

#include <cstddef>
#include <optional>
#include <string_view>

namespace launch {

inline constexpr std::size_t seed_hash_digits = 8; /* hex digits of seed_hash used */

/* "GLOBALB_AP_<H8>": no directory, no suffix. */
using seed_stem_text = core::fixed_text<32>;
/* "GLOBAL\GLOBALB_AP_<H8><suffix>". */
using bundle_path_text = core::fixed_text<64>;
/* A Win32 path: MAX_PATH bytes. */
using path_text = core::fixed_text<260>;

/* None when seed_hash does not start with 8 hex digits. */
std::optional<seed_stem_text> seed_stem(std::string_view seed_hash);

/* None for a bad seed_hash, or when the path is longer than `limit`
 * characters. */
std::optional<bundle_path_text> seed_bundle_path(std::string_view seed_hash,
                                                 std::string_view suffix, std::size_t limit);

/* `leaf` is usable as the save folder: non-empty, at most `max_length`
 * characters, one path component (no \ / : * ? " < > |, no control byte),
 * and not "." or "..". The game creates it with a single-level
 * CreateDirectoryA. */
bool seed_leaf_ok(std::string_view leaf, std::size_t max_length);

/* WidescreenFix's CustomUserFilesDirectoryInGameDir as read raw from its
 * ini: whitespace trimmed, a ';' comment and surrounding quotes removed.
 * None when it is empty or "0" (the redirect off). */
std::optional<std::string_view> widescreenfix_folder_value(std::string_view raw);

/* `folder` + '\' + `name`; `name` alone when it is absolute ("X:..." or
 * starts with a separator). None when it does not fit in a path. */
std::optional<path_text> path_join(std::string_view folder, std::string_view name);

} // namespace launch

#endif /* NFSU2_AP_SEED_PATHS_H */
