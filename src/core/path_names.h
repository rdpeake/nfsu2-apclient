/*
 * path_names.h - file names inside paths, compared as Windows compares them
 * (ASCII letters without case). No Win32, no copies, nothing that throws.
 */
#ifndef NFSU2_AP_CORE_PATH_NAMES_H
#define NFSU2_AP_CORE_PATH_NAMES_H

#include <cstddef>
#include <string_view>

namespace core {

constexpr char ascii_lower(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

constexpr bool equals_ignoring_case(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) { return false; }
    for (std::size_t i = 0; i < a.size(); i++) {
        if (ascii_lower(a[i]) != ascii_lower(b[i])) { return false; }
    }
    return true;
}

/* `part` (lower case) appears in `text`, ignoring the case of `text`. */
constexpr bool contains_ignoring_case(std::string_view text, std::string_view part) {
    for (std::size_t at = 0; at + part.size() <= text.size(); at++) {
        if (equals_ignoring_case(std::string_view(text.data() + at, part.size()), part)) {
            return true;
        }
    }
    return false;
}

/* The name after the last separator ('\\' or '/'); the whole path when there is none. */
constexpr std::string_view file_name_of(std::string_view path) {
    const std::size_t separator = path.find_last_of("\\/");
    if (separator != std::string_view::npos) { path.remove_prefix(separator + 1); }
    return path;
}

/* The path before the last separator; empty when there is none. */
constexpr std::string_view folder_of(std::string_view path) {
    const std::size_t separator = path.find_last_of("\\/");
    return separator == std::string_view::npos ? std::string_view()
                                               : std::string_view(path.data(), separator);
}

} // namespace core

#endif /* NFSU2_AP_CORE_PATH_NAMES_H */
