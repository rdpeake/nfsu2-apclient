/*
 * tests/win32/windows.h - the Win32 calls the host-tested units make, faked
 * for the host tests. TEST ONLY: tests/run.sh puts tests/win32 on the
 * include path; the .asi build never sees this file.
 *
 *   clock      GetTickCount, Sleep (advances the clock, never sleeps)
 *   locks      SRWLOCK; taking a lock already held fails the test (SRWLOCK is
 *              not recursive, and the units never nest)
 *   files      CreateFileA, ReadFile, WriteFile, CloseHandle, MoveFileExA,
 *              DeleteFileA, GetFileSize, CreateDirectoryA over an in-memory
 *              folder; a write or a move can be made to fail
 *   process    the ids, clocks and Winsock start network_thread.cpp reads
 *
 * Tests drive it through namespace win32_stub: the clock, the count of lock
 * misuses, the files and the failures.
 */
#ifndef NFSU2_AP_TESTS_WIN32_STUB_H
#define NFSU2_AP_TESTS_WIN32_STUB_H

#include <cstring>
#include <map>
#include <string>

#define WINAPI
#define TRUE     1
#define FALSE    0
#define MAX_PATH 260

typedef int BOOL;
typedef unsigned int DWORD; /* 32-bit, as on Windows */
typedef void *HANDLE;
typedef void *LPVOID;
typedef const void *LPCVOID;
typedef const char *LPCSTR;
typedef DWORD *LPDWORD;

#define INVALID_HANDLE_VALUE      (reinterpret_cast<HANDLE>(-1))
#define INVALID_FILE_SIZE         0xFFFFFFFFu
#define GENERIC_READ              0x80000000u
#define GENERIC_WRITE             0x40000000u
#define FILE_SHARE_READ           0x1u
#define CREATE_ALWAYS             2u
#define OPEN_EXISTING             3u
#define FILE_ATTRIBUTE_NORMAL     0x80u
#define MOVEFILE_REPLACE_EXISTING 0x1u
#define ERROR_FILE_NOT_FOUND      2u
#define ERROR_WRITE_FAULT         29u

typedef struct {
    void *Ptr;
} SRWLOCK;
#define SRWLOCK_INIT \
    { nullptr }

namespace win32_stub {

inline DWORD clock_ms = 1000;
/* Taking a held lock or releasing a free one; a test checks it stays 0. */
inline int lock_misuses = 0;

/* The folder: path -> contents. */
inline std::map<std::string, std::string> files;
/* The next write or move fails when set; each is cleared by the failure. */
inline bool fail_next_write = false;
inline bool fail_next_move = false;
inline DWORD last_error = 0;
/* Handles CreateFileA gave out that CloseHandle has not taken back. */
inline int open_handles = 0;

struct open_file {
    std::string path;
    std::size_t read_at = 0;
};

} /* namespace win32_stub */

inline DWORD GetLastError() { return win32_stub::last_error; }

inline HANDLE CreateFileA(LPCSTR path, DWORD access, DWORD, void *, DWORD creation, DWORD, HANDLE) {
    const bool exists = win32_stub::files.count(path) != 0;
    if (creation == OPEN_EXISTING && !exists) {
        win32_stub::last_error = ERROR_FILE_NOT_FOUND;
        return INVALID_HANDLE_VALUE;
    }
    if (creation == CREATE_ALWAYS && (access & GENERIC_WRITE)) { win32_stub::files[path].clear(); }
    win32_stub::open_handles++;
    return new win32_stub::open_file{path, 0};
}
inline BOOL ReadFile(HANDLE handle, LPVOID out, DWORD size, LPDWORD read, void *) {
    auto *file = static_cast<win32_stub::open_file *>(handle);
    const std::string &data = win32_stub::files[file->path];
    const std::size_t left = data.size() - file->read_at;
    const std::size_t count = left < size ? left : size;
    std::memcpy(out, data.data() + file->read_at, count);
    file->read_at += count;
    *read = static_cast<DWORD>(count);
    return TRUE;
}
inline BOOL WriteFile(HANDLE handle, LPCVOID bytes, DWORD size, LPDWORD written, void *) {
    auto *file = static_cast<win32_stub::open_file *>(handle);
    if (win32_stub::fail_next_write) {
        win32_stub::fail_next_write = false;
        win32_stub::last_error = ERROR_WRITE_FAULT;
        *written = 0;
        return FALSE;
    }
    win32_stub::files[file->path].append(static_cast<const char *>(bytes), size);
    *written = size;
    return TRUE;
}
inline BOOL CloseHandle(HANDLE handle) {
    delete static_cast<win32_stub::open_file *>(handle);
    win32_stub::open_handles--;
    return TRUE;
}
inline BOOL FindClose(HANDLE) { return TRUE; }
inline BOOL MoveFileExA(LPCSTR from, LPCSTR to, DWORD flags) {
    const auto found = win32_stub::files.find(from);
    if (win32_stub::fail_next_move || found == win32_stub::files.end() ||
        (!(flags & MOVEFILE_REPLACE_EXISTING) && win32_stub::files.count(to))) {
        win32_stub::fail_next_move = false;
        win32_stub::last_error = ERROR_WRITE_FAULT;
        return FALSE;
    }
    const std::string moved = found->second;
    win32_stub::files.erase(found);
    win32_stub::files[to] = moved;
    return TRUE;
}
inline BOOL DeleteFileA(LPCSTR path) { return win32_stub::files.erase(path) ? TRUE : FALSE; }
inline DWORD GetFileSize(HANDLE handle, LPDWORD) {
    const auto *file = static_cast<win32_stub::open_file *>(handle);
    return static_cast<DWORD>(win32_stub::files[file->path].size());
}
inline BOOL CreateDirectoryA(LPCSTR, void *) { return TRUE; }

typedef union {
    long long QuadPart;
} LARGE_INTEGER;
typedef struct {
    DWORD dwLowDateTime;
    DWORD dwHighDateTime;
} FILETIME;
typedef struct {
    unsigned short wVersion;
} WSADATA;
#define MAKEWORD(low, high) static_cast<unsigned short>((low) | ((high) << 8))

inline BOOL QueryPerformanceCounter(LARGE_INTEGER *count) {
    count->QuadPart = win32_stub::clock_ms;
    return TRUE;
}
inline void GetSystemTimeAsFileTime(FILETIME *now) {
    now->dwLowDateTime = win32_stub::clock_ms;
    now->dwHighDateTime = 0;
}
inline DWORD GetCurrentProcessId() { return 4; }
inline DWORD GetCurrentThreadId() { return 8; }
inline int WSAStartup(unsigned short version, WSADATA *data) {
    data->wVersion = version;
    return 0;
}

inline DWORD GetTickCount() { return win32_stub::clock_ms; }
inline void Sleep(DWORD ms) { win32_stub::clock_ms += ms; }

inline void AcquireSRWLockExclusive(SRWLOCK *lock) {
    if (lock->Ptr) { win32_stub::lock_misuses++; }
    lock->Ptr = lock;
}
inline BOOL TryAcquireSRWLockExclusive(SRWLOCK *lock) {
    if (lock->Ptr) { return FALSE; }
    lock->Ptr = lock;
    return TRUE;
}
inline void ReleaseSRWLockExclusive(SRWLOCK *lock) {
    if (!lock->Ptr) { win32_stub::lock_misuses++; }
    lock->Ptr = nullptr;
}

#endif /* NFSU2_AP_TESTS_WIN32_STUB_H */
