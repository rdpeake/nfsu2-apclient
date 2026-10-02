/*
 * seed_paths.cpp - the names a seed's files go by. See seed_paths.h.
 */
#include "launch/seed_paths.h"

namespace launch {
namespace {

constexpr std::string_view bundle_folder = "GLOBAL";
constexpr std::string_view bundle_stem = "GLOBALB_AP_";

bool is_hex(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

char upper_hex(char c) { return (c >= 'a' && c <= 'f') ? static_cast<char>(c - 'a' + 'A') : c; }

bool is_separator(char c) { return c == '\\' || c == '/'; }

} // namespace
} // namespace launch

std::optional<launch::seed_stem_text> launch::seed_stem(std::string_view seed_hash) {
    if (seed_hash.size() < seed_hash_digits) { return std::nullopt; }

    seed_stem_text stem;
    stem.append("{}", bundle_stem);
    for (std::size_t i = 0; i < seed_hash_digits; i++) {
        if (!is_hex(seed_hash[i])) { return std::nullopt; }
        stem.append("{:c}", upper_hex(seed_hash[i]));
    }
    return stem;
}

std::optional<launch::bundle_path_text>
launch::seed_bundle_path(std::string_view seed_hash, std::string_view suffix, std::size_t limit) {
    const std::optional<seed_stem_text> stem = seed_stem(seed_hash);
    if (!stem) { return std::nullopt; }
    const std::size_t length = bundle_folder.size() + 1 + stem->size() + suffix.size();
    if (length > limit || length > bundle_path_text::max_length) { return std::nullopt; }

    bundle_path_text path;
    path.append("{}\\{}{}", bundle_folder, stem->view(), suffix);
    return path;
}

bool launch::seed_leaf_ok(std::string_view leaf, std::size_t max_length) {
    if (leaf.empty() || leaf.size() > max_length) { return false; }
    if (leaf == "." || leaf == "..") { return false; }

    for (const char ch : leaf) {
        const auto c = static_cast<unsigned char>(ch);
        if (c < 0x20) { return false; }
        switch (c) {
            case '\\':
            case '/':
            case ':':
            case '*':
            case '?':
            case '"':
            case '<':
            case '>':
            case '|':
                return false;
        }
    }
    return true;
}

std::optional<std::string_view> launch::widescreenfix_folder_value(std::string_view raw) {
    std::string_view value = raw.substr(0, raw.find(';'));
    while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) {
        value.remove_prefix(1);
    }
    while (!value.empty() && (value.back() == ' ' || value.back() == '\t' || value.back() == '\r' ||
                              value.back() == '\n')) {
        value.remove_suffix(1);
    }
    if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
        value = value.substr(1, value.size() - 2);
    }
    if (value.empty() || value == "0") { return std::nullopt; }
    return value;
}

std::optional<launch::path_text> launch::path_join(std::string_view folder, std::string_view name) {
    const bool absolute =
        (!name.empty() && is_separator(name[0])) || (name.size() > 1 && name[1] == ':');
    const bool separator = !absolute && !folder.empty() && !is_separator(folder.back());
    const std::size_t length = (absolute ? 0 : folder.size() + (separator ? 1 : 0)) + name.size();
    if (length > path_text::max_length) { return std::nullopt; }

    path_text joined;
    if (!absolute) { joined.append("{}{}", folder, separator ? "\\" : ""); }
    joined.append("{}", name);
    return joined;
}
