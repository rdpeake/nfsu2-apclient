/*
 * pending_part_checks.cpp - the pending part-check file; see
 * pending_part_checks.h. Nothing here allocates: the file's text is built
 * and read in fixed buffers.
 */
#include "career/pending_part_checks.h"
#include "core/log.h"
#include "network_thread.h"
#include "core/unique_handle.h"

#include <charconv>
#include <optional>
#include <mutex>

namespace career {

using core::log;

namespace {

/* One id per line: at most 19 digits and "\r\n". */
using file_text = core::fixed_text<pending_part_checks::capacity * 21 + 1>;

constinit pending_part_checks g_pending;

/* The file read whole into `text`, its length; none when it is absent,
 * unreadable or too large. */
std::optional<std::size_t> read_file(const char *path,
                                     std::array<char, file_text::max_length + 1> &text) {
    const core::unique_handle file(CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr,
                                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    DWORD read = 0;
    const bool whole =
        file &&
        ReadFile(file.get(), text.data(), static_cast<DWORD>(text.size()), &read, nullptr) &&
        read < text.size();
    return whole ? std::optional<std::size_t>(read) : std::nullopt;
}

/* `text` written to `path` beside it, then moved over it: a reader sees the
 * old file or the new one, never half of one. */
bool replace_file(const char *path, std::string_view text) {
    core::fixed_text<MAX_PATH + 4> temporary;
    temporary.append("{}.tmp", path);
    bool written = false;
    {
        const core::unique_handle file(CreateFileA(temporary.c_str(), GENERIC_WRITE, 0, nullptr,
                                                   CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
        DWORD put = 0;
        written =
            file && (text.empty() || (WriteFile(file.get(), text.data(),
                                                static_cast<DWORD>(text.size()), &put, nullptr) &&
                                      put == text.size()));
    }
    const bool moved =
        written && MoveFileExA(temporary.c_str(), path, MOVEFILE_REPLACE_EXISTING) != 0;
    if (!moved) { DeleteFileA(temporary.c_str()); }
    return moved;
}

} // namespace
} // namespace career

career::pending_part_checks &career::pending_checks() { return g_pending; }

std::size_t career::pending_part_locations(std::span<long long> out) noexcept {
    return g_pending.copy(out);
}

std::size_t career::pending_part_checks::load(std::string_view seed_folder) {
    static std::array<char, file_text::max_length + 1> text; /* not on the stack */
    std::lock_guard hold(lock_);
    file_.clear();
    /* Room for the name and the temporary's ".tmp". */
    if (seed_folder.size() + 1 + file_name.size() + 4 > path_text::max_length) {
        log("pending: ! no-file why=too-long folder=\"{}\"", seed_folder);
        return 0;
    }
    file_.append("{}\\{}", seed_folder, file_name);

    std::size_t read = 0;
    std::size_t refused = 0;
    const std::optional<std::size_t> length = read_file(file_.c_str(), text);
    if (length) {
        const char *at = text.data();
        const char *const end = text.data() + *length;
        while (at < end) {
            long long location = 0;
            const std::from_chars_result parsed = std::from_chars(at, end, location);
            const bool usable = parsed.ec == std::errc() && location > 0;
            if (usable && count_ < capacity && !holds(location)) {
                locations_[count_++] = location;
            }
            if (usable) { read++; }
            else { refused++; }
            at = parsed.ptr;
            while (at < end && *at != '\n') { at++; }
            if (at < end) { at++; }
            while (at < end && (*at == '\r' || *at == '\n')) { at++; }
        }
    }

    const bool saved = save();
    log("pending: loaded count={} refused={} held={} saved={:d} file=\"{}\"", read, refused, count_,
        saved, file_);
    return read;
}

bool career::pending_part_checks::add(std::span<const long long> locations) {
    std::lock_guard hold(lock_);
    bool all_held = true;
    std::size_t added = 0;
    for (const long long location : locations) {
        if (holds(location)) { continue; }
        if (count_ >= capacity) {
            all_held = false;
            continue;
        }
        locations_[count_++] = location;
        added++;
    }

    if (!all_held) { log("pending: ! full capacity={}", capacity); }
    const bool saved = added && save();
    log("pending: added count={} held={} saved={:d}", added, count_, saved);
    return all_held;
}

std::size_t career::pending_part_checks::confirm(std::span<const long long> checked) {
    std::lock_guard hold(lock_);
    std::size_t dropped = 0;
    for (const long long location : checked) {
        for (std::size_t i = 0; i < count_; i++) {
            if (locations_[i] != location) { continue; }
            locations_[i] = locations_[count_ - 1];
            count_--;
            dropped++;
            break;
        }
    }
    if (!dropped) { return 0; }

    const bool saved = save();
    log("pending: confirmed count={} held={} saved={:d}", dropped, count_, saved);
    return dropped;
}

bool career::pending_part_checks::contains(long long location) const {
    std::lock_guard hold(lock_);
    return holds(location);
}

std::size_t career::pending_part_checks::copy(std::span<long long> out) const {
    std::lock_guard hold(lock_);
    const std::size_t count = count_ < out.size() ? count_ : out.size();
    for (std::size_t i = 0; i < count; i++) { out[i] = locations_[i]; }
    return count;
}

bool career::pending_part_checks::holds(long long location) const {
    for (std::size_t i = 0; i < count_; i++) {
        if (locations_[i] == location) { return true; }
    }
    return false;
}

bool career::pending_part_checks::save() {
    static file_text text; /* not on the stack; under the lock */
    if (file_.empty()) { return false; }

    text.clear();
    for (std::size_t i = 0; i < count_; i++) { text.append("{}\r\n", locations_[i]); }
    if (replace_file(file_.c_str(), text.view())) { return true; }

    log("pending: ! not-saved error={} file=\"{}\"", GetLastError(), file_);
    return false;
}
