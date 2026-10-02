/*
 * exclusive_lock.h - the lock for state that threads share: a Win32 SRWLOCK.
 * It is constant-initialised, so a global one needs no setup and no work in
 * DllMain, and it is not recursive: a thread never takes a lock it holds.
 * Held across short copies, except the launch gate's decision lock: its
 * holder may stop the client thread, a join that blocks until it exits.
 *
 *   constinit core::exclusive_lock g_queue_lock;
 *   std::lock_guard hold(g_queue_lock);
 */
#ifndef NFSU2_AP_CORE_EXCLUSIVE_LOCK_H
#define NFSU2_AP_CORE_EXCLUSIVE_LOCK_H

#include <windows.h>

namespace core {

class exclusive_lock {
public:
    constexpr exclusive_lock() = default;
    exclusive_lock(const exclusive_lock &) = delete;
    exclusive_lock &operator=(const exclusive_lock &) = delete;

    void lock() noexcept { AcquireSRWLockExclusive(&srw); }
    void unlock() noexcept { ReleaseSRWLockExclusive(&srw); }
    bool try_lock() noexcept { return TryAcquireSRWLockExclusive(&srw) != 0; }

    /* For the crash and exit paths, where the holder may never come back:
     * false after `wait_ms` without the lock. */
    bool try_lock_within(unsigned wait_ms) noexcept {
        const DWORD start = GetTickCount();
        while (!try_lock()) {
            if (GetTickCount() - start >= wait_ms) { return false; }
            Sleep(1);
        }
        return true;
    }

private:
    SRWLOCK srw{}; /* all zero is SRWLOCK_INIT */
};

} // namespace core

#endif /* NFSU2_AP_CORE_EXCLUSIVE_LOCK_H */
