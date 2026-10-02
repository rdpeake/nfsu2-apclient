/*
 * checked_format.h - the format string core::log and core::fixed_text take:
 * std::format's, checked when the call compiles. On top of std::format's own
 * checks, a format here must print
 *   - a bool with {:d}, as 1 or 0;
 *   - a char with {:c} or {:d};
 *   - in hex ({:x}, {:X}) only an unsigned value;
 *   - no floating-point value and no locale (L) spec: std::format's paths for
 *     those are the only ones that allocate;
 * and a null const char * prints "(null)", an enum its value, and a
 * core::fixed_text its text.
 */
#ifndef NFSU2_AP_CORE_CHECKED_FORMAT_H
#define NFSU2_AP_CORE_CHECKED_FORMAT_H

#include <concepts>
#include <cstddef>
#include <format>
#include <string_view>
#include <type_traits>
#include <utility>

namespace core {

namespace format_detail {

inline const char *printable(const char *text) { return text ? text : "(null)"; }
inline const char *printable(char *text) { return text ? text : "(null)"; }
template <typename T> constexpr auto printable(const T &value) {
    if constexpr (std::is_enum_v<T>) { return std::to_underlying(value); }
    else if constexpr (requires { std::string_view(value.view()); }) {
        return std::string_view(value.view());
    }
    else { return value; }
}
template <typename T> using printable_t = decltype(printable(std::declval<const T &>()));

enum class kind { other, boolean, character, signed_integer, floating };
template <typename T> consteval kind kind_of() {
    if constexpr (std::is_same_v<T, bool>) { return kind::boolean; }
    else if constexpr (std::is_same_v<T, char>) { return kind::character; }
    else if constexpr (std::is_integral_v<T> && std::is_signed_v<T>) {
        return kind::signed_integer;
    }
    else if constexpr (std::is_floating_point_v<T>) { return kind::floating; }
    else { return kind::other; }
}

/* Never defined, and not constexpr: a check that fails calls one, which stops
 * the build at the format with the rule's name. */
void bool_needs_d_spec();
void char_needs_c_or_d_spec();
void hex_needs_an_unsigned_value();
void floats_are_not_logged();
void locale_specs_are_not_used();
void numbered_fields_are_not_used();

consteval void check_fields(std::string_view text, const kind *kinds, std::size_t count) {
    std::size_t field = 0;
    for (std::size_t i = 0; i < text.size(); i++) {
        if (text[i] != '{') { continue; }
        if (i + 1 < text.size() && text[i + 1] == '{') {
            i++;
            continue;
        }
        const std::size_t close = text.find('}', i);
        const std::string_view inside = text.substr(i + 1, close - i - 1);
        const std::size_t colon = inside.find(':');
        if (!inside.empty() && colon != 0) { numbered_fields_are_not_used(); }
        if (inside.find('L') != std::string_view::npos) { locale_specs_are_not_used(); }
        const char type = inside.empty() ? 0 : inside.back();
        if (field < count) {
            if (kinds[field] == kind::boolean && type != 'd') { bool_needs_d_spec(); }
            if (kinds[field] == kind::character && type != 'c' && type != 'd') {
                char_needs_c_or_d_spec();
            }
            if (kinds[field] == kind::signed_integer && (type == 'x' || type == 'X')) {
                hex_needs_an_unsigned_value();
            }
            if (kinds[field] == kind::floating) { floats_are_not_logged(); }
        }
        field++;
        i = close;
    }
}

} // namespace format_detail

/* A format string checked by std::format and by the rules above. */
template <typename... Args> struct checked_format {
    std::format_string<Args...> text;
    template <typename Text>
        requires std::convertible_to<const Text &, std::string_view>
    consteval checked_format(const Text &literal) : text(literal) {
        constexpr format_detail::kind kinds[] = {format_detail::kind_of<Args>()...,
                                                 format_detail::kind::other};
        format_detail::check_fields(std::string_view(literal), kinds, sizeof...(Args));
    }
};

/* The checked format for arguments `Args` as they are passed. */
template <typename... Args> using format_for = checked_format<format_detail::printable_t<Args>...>;

} // namespace core

#endif /* NFSU2_AP_CORE_CHECKED_FORMAT_H */
