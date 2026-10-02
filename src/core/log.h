/*
 * log.h - nfsu2_ap.log, next to the .asi: one line per event, in the form
 * `area: event key=value`.
 *
 *   core::log("hook: hooked site={} at=0x{:08X}", tag, site);
 *
 * The format is checked when the call compiles (checked_format.h). A line is
 * formatted into a fixed buffer and cut at 1023 characters, so logging never
 * allocates: any thread may log, in a frame or in the crash filter.
 *
 * No platform header: the host tests compile the units that log, and supply
 * log_detail::write_line themselves.
 */
#ifndef NFSU2_AP_CORE_LOG_H
#define NFSU2_AP_CORE_LOG_H

#include "core/checked_format.h"

#include <format>
#include <string_view>

namespace core {

namespace log_detail {

/* Formats and writes one line (log.cpp). */
void write_line(std::string_view format, std::format_args args) noexcept;
template <typename... Values> void write_values(std::string_view format, Values... values) {
    write_line(format, std::make_format_args(values...));
}

} // namespace log_detail

template <typename... Args> void log(format_for<Args...> format, const Args &...args) {
    log_detail::write_values(format.text.get(), format_detail::printable(args)...);
}

/* Starts the writer thread and the crash filter. DllMain, after
 * record_module(); until then a line goes straight to the file. */
void start_log();
/* The process's last line, `detach: <why>`, and the last drain, under bounded
 * waits: the writer may be gone. */
void log_detach(std::string_view why);
/* Puts the crash filter back in front, if another module replaced it. */
void retake_crash_filter();

} // namespace core

#endif /* NFSU2_AP_CORE_LOG_H */
