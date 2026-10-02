/*
 * fixed_text.h - text in a fixed buffer, formatted or copied in and cut to
 * fit: for the frame path, and for text the game or Win32 is handed a pointer
 * to. It never allocates. The format is core::log's (checked_format.h).
 *
 *   core::fixed_text<96> line;   // at most 95 characters
 *   line.append("{} check{} left", left, left == 1 ? "" : "s");
 *   hud::show_banner(line.view());
 *
 * No platform header: the host tests compile it.
 */
#ifndef NFSU2_AP_CORE_FIXED_TEXT_H
#define NFSU2_AP_CORE_FIXED_TEXT_H

#include "core/checked_format.h"

#include <array>
#include <cstddef>
#include <format>
#include <string_view>

namespace core {

/* A byte as the game's text path is handed it: itself, a space or '?'. '^'
 * is the game's line break, so it and '\n' become a space and a name stays
 * on one line; '$' opens an FE icon token and '%' is a printf conversion
 * (dialog text is used as a format twice), so they become '?'. The apworld
 * already folds the .APUNLOCK names to this set (bundle.label_text); the
 * client folds again rather than trust a file on disk. */
constexpr char drawable_char(unsigned char c) {
    if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
        return static_cast<char>(c);
    }
    if (c == '^' || c == '\n') { return ' '; }
    constexpr std::string_view punctuation = " !\"#&'()*+,-./:;<=>?@[]_";
    return c != 0 && punctuation.find(static_cast<char>(c)) != std::string_view::npos
               ? static_cast<char>(c)
               : '?';
}

namespace text_detail {

/* Formats after the first `length` bytes of `out`, which holds `bytes`
 * (NUL included), cut to fit. Returns the new length (fixed_text.cpp). */
std::size_t append_formatted(char *out, std::size_t bytes, std::size_t length,
                             std::string_view format, std::format_args args) noexcept;
/* Appends at most `kept` characters of `text`, each as the game's text path
 * draws it (drawable_char); a UTF-8 sequence becomes one '?', and a NUL ends
 * the text. The one rule for text the game draws. */
std::size_t append_drawable(char *out, std::size_t bytes, std::size_t length, std::string_view text,
                            std::size_t kept) noexcept;

} // namespace text_detail

/* `Bytes` is the buffer, NUL included: it holds Bytes - 1 characters. */
template <std::size_t Bytes> class fixed_text {
public:
    static_assert(Bytes > 0);
    static constexpr std::size_t max_length = Bytes - 1;

    constexpr fixed_text() = default;
    explicit fixed_text(std::string_view text) noexcept { append("{}", text); }

    template <typename... Args>
    void append(format_for<Args...> format, const Args &...args) noexcept {
        append_values(format.text.get(), format_detail::printable(args)...);
    }
    /* `text` as the banner can draw it, at most `kept` characters of it. */
    void append_drawable(std::string_view text, std::size_t kept = max_length) noexcept {
        length_ = text_detail::append_drawable(text_.data(), Bytes, length_, text, kept);
    }
    /* One character, when it fits. */
    void push_back(char c) noexcept {
        if (length_ >= max_length) { return; }
        text_[length_++] = c;
        text_[length_] = 0;
    }
    template <typename... Args>
    void assign(format_for<Args...> format, const Args &...args) noexcept {
        clear();
        append_values(format.text.get(), format_detail::printable(args)...);
    }
    void clear() noexcept {
        length_ = 0;
        text_[0] = 0;
    }

    std::string_view view() const noexcept { return {text_.data(), length_}; }
    const char *c_str() const noexcept { return text_.data(); }
    std::size_t size() const noexcept { return length_; }
    bool empty() const noexcept { return length_ == 0; }
    friend bool operator==(const fixed_text &a, const fixed_text &b) noexcept {
        return a.view() == b.view();
    }

private:
    template <typename... Values>
    void append_values(std::string_view format, Values... values) noexcept {
        length_ = text_detail::append_formatted(text_.data(), Bytes, length_, format,
                                                std::make_format_args(values...));
    }

    std::size_t length_ = 0;
    std::array<char, Bytes> text_{};
};

} // namespace core

#endif /* NFSU2_AP_CORE_FIXED_TEXT_H */
