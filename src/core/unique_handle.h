/*
 * unique_handle.h - a Win32 handle closed when its owner goes out of scope:
 * unique_handle with CloseHandle, unique_find_handle (FindFirstFileA's) with
 * FindClose. INVALID_HANDLE_VALUE, which both return on failure, holds
 * nothing, as NULL does.
 */
#ifndef NFSU2_AP_CORE_UNIQUE_HANDLE_H
#define NFSU2_AP_CORE_UNIQUE_HANDLE_H

#include <windows.h>

namespace core {

template <typename Closer> class basic_unique_handle {
public:
    explicit basic_unique_handle(HANDLE handle) noexcept
        : held(handle == INVALID_HANDLE_VALUE ? nullptr : handle) {}
    ~basic_unique_handle() {
        if (held) { Closer::close(held); }
    }
    basic_unique_handle(const basic_unique_handle &) = delete;
    basic_unique_handle &operator=(const basic_unique_handle &) = delete;

    HANDLE get() const noexcept { return held; }
    explicit operator bool() const noexcept { return held != nullptr; }

private:
    HANDLE held;
};

struct close_handle {
    static void close(HANDLE handle) noexcept { CloseHandle(handle); }
};
struct close_find_handle {
    static void close(HANDLE handle) noexcept { FindClose(handle); }
};

using unique_handle = basic_unique_handle<close_handle>;
using unique_find_handle = basic_unique_handle<close_find_handle>;

} // namespace core

#endif /* NFSU2_AP_CORE_UNIQUE_HANDLE_H */
