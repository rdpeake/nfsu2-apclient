/*
 * fixed_text.cpp - see fixed_text.h.
 */
#include "core/fixed_text.h"

namespace {

/* An output iterator into a fixed buffer: what does not fit is dropped. */
struct bounded_writer {
    using difference_type = std::ptrdiff_t;
    char *at = nullptr;
    char *end = nullptr;
    bounded_writer &operator*() { return *this; }
    bounded_writer &operator=(char c) {
        if (at != end) { *at = c; }
        return *this;
    }
    bounded_writer &operator++() {
        if (at != end) { at++; }
        return *this;
    }
    bounded_writer operator++(int) {
        const bounded_writer before = *this;
        ++*this;
        return before;
    }
};

} // namespace

std::size_t core::text_detail::append_formatted(char *out, std::size_t bytes, std::size_t length,
                                                std::string_view format,
                                                std::format_args args) noexcept {
    if (length >= bytes - 1) { return length; }
    const bounded_writer end =
        std::vformat_to(bounded_writer{out + length, out + bytes - 1}, format, args);
    *end.at = 0;
    return static_cast<std::size_t>(end.at - out);
}

std::size_t core::text_detail::append_drawable(char *out, std::size_t bytes, std::size_t length,
                                               std::string_view text, std::size_t kept) noexcept {
    std::size_t at = 0;
    std::size_t added = 0;
    while (at < text.size() && added < kept && length < bytes - 1) {
        const auto c = static_cast<unsigned char>(text[at]);
        at++;
        if (c == 0) { break; }
        if (c >= 0x80) {
            /* One '?' for a whole UTF-8 sequence: skip its continuation bytes. */
            while (at < text.size() && static_cast<unsigned char>(text[at]) >= 0x80 &&
                   static_cast<unsigned char>(text[at]) < 0xC0) {
                at++;
            }
            out[length++] = '?';
        }
        else { out[length++] = drawable_char(c); }
        added++;
    }
    out[length] = 0;
    return length;
}
