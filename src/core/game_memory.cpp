/*
 * game_memory.cpp - see game_memory.h.
 */
#include "core/game_memory.h"
#include "core/log.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>

namespace {

/* The exe's image, once core::prove_image_readable() has walked it: its
 * statics are readable for the life of the process, so a query inside it is
 * answered without asking the system. */
struct image_proof {
    std::atomic<bool> proved{false};
    unsigned begin = 0; /* written before `proved` */
    unsigned end = 0;
};
constinit image_proof g_image;

/* One region's readable bytes from `p` on, as the system reports them. */
unsigned region_readable_bytes(const void *p, MEMORY_BASIC_INFORMATION &m) {
    const DWORD ok = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
                     PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    if (!VirtualQuery(p, &m, sizeof(m))) { return 0; }
    if (m.State != MEM_COMMIT || (m.Protect & (PAGE_GUARD | PAGE_NOACCESS))) { return 0; }
    if (!(m.Protect & ok)) { return 0; }

    const char *const region_end = static_cast<const char *>(m.BaseAddress) + m.RegionSize;
    return static_cast<unsigned>(region_end - static_cast<const char *>(p));
}

/* The bytes readable from `p` to the end of its region (of the image, once
 * proved); 0 when unreadable. */
unsigned readable_bytes(const void *p) {
    MEMORY_BASIC_INFORMATION m;
    const auto va = reinterpret_cast<ULONG_PTR>(p);
    if (!p || va < 0x10000u) { return 0; }
    if (g_image.proved.load(std::memory_order_acquire) && va >= g_image.begin && va < g_image.end) {
        return static_cast<unsigned>(g_image.end - va);
    }
    return region_readable_bytes(p, m);
}

} // namespace

bool core::prove_image_readable() {
    if (g_image.proved.load(std::memory_order_acquire)) { return true; }

    const auto *const base = reinterpret_cast<const unsigned char *>(GetModuleHandleA(nullptr));
    MEMORY_BASIC_INFORMATION m;
    if (!base || region_readable_bytes(base, m) < sizeof(IMAGE_DOS_HEADER)) {
        core::log("memory: ! image-unproved why=no-header");
        return false;
    }
    const auto *const dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
    const auto *const nt = reinterpret_cast<const IMAGE_NT_HEADERS32 *>(base + dos->e_lfanew);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew <= 0 ||
        region_readable_bytes(nt, m) < sizeof(IMAGE_NT_HEADERS32) ||
        nt->Signature != IMAGE_NT_SIGNATURE) {
        core::log("memory: ! image-unproved why=not-pe");
        return false;
    }
    const unsigned begin = core::address_of(base);
    const unsigned end = begin + nt->OptionalHeader.SizeOfImage;
    unsigned regions = 0;
    for (unsigned at = begin; at < end; regions++) {
        const unsigned available = region_readable_bytes(reinterpret_cast<const void *>(at), m);
        if (!available) {
            core::log("memory: ! image-unproved why=unreadable at=0x{:08X}", at);
            return false;
        }
        at += available;
    }
    g_image.begin = begin;
    g_image.end = end;
    g_image.proved.store(true, std::memory_order_release);
    core::log("memory: image-proved base=0x{:08X} size=0x{:X} regions={}", begin, end - begin,
              regions);
    return true;
}

bool core::readable(const void *p, unsigned length) {
    const unsigned available = readable_bytes(p);
    return available && available >= length;
}

std::string_view core::readable_text(unsigned va, unsigned max_length) {
    const unsigned available = readable_bytes(reinterpret_cast<const void *>(va));
    const unsigned limit = available < max_length ? available : max_length;
    const char *const text = text_at(va);
    unsigned length = 0;
    while (length < limit && text[length]) { length++; }
    return {text, length};
}

unsigned core::read_u32(unsigned va) {
    return core::readable(va, 4) ? peek_u32(va) : unreadable_u32;
}
int core::read_u8(unsigned va) { return core::readable(va, 1) ? peek_u8(va) : -1; }

core::code_module core::code_module_at(const void *address) {
    MEMORY_BASIC_INFORMATION region;
    HMODULE owner = nullptr;
    const DWORD executable =
        PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    if (!address || !VirtualQuery(address, &region, sizeof(region))) { return {}; }
    if (region.State != MEM_COMMIT || !(region.Protect & executable)) { return {}; }
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            static_cast<LPCSTR>(address), &owner) ||
        !owner) {
        return {};
    }

    char file[MAX_PATH];
    const DWORD length = GetModuleFileNameA(owner, file, sizeof file);
    code_module found{owner};
    if (length) {
        found.file.assign("{}", std::string_view(file, std::min<DWORD>(length, MAX_PATH - 1)));
    }
    return found;
}

namespace {

void *code_at(unsigned va) { return reinterpret_cast<void *>(va); }

/* Makes `length` bytes at `va` writable, copies `bytes` over them and
 * restores the protection. A 1- or 4-byte write is a single store, so a
 * reader on another thread never sees half of it. True if the bytes were
 * written. */
bool write_bytes(unsigned va, const unsigned char *bytes, unsigned length) {
    DWORD protection;
    if (!core::readable(va, length)) { return false; }
    if (!VirtualProtect(code_at(va), length, PAGE_EXECUTE_READWRITE, &protection)) { return false; }
    if (length == 4) {
        unsigned value;
        std::memcpy(&value, bytes, 4);
        core::poke_u32(va, value);
    }
    else if (length == 1) { core::poke_u8(va, bytes[0]); }
    else {
        for (unsigned i = 0; i < length; i++) { core::poke_u8(va + i, bytes[i]); }
    }
    VirtualProtect(code_at(va), length, protection, &protection);
    return true;
}

} // namespace

bool core::write_u8(const char *what, unsigned va, unsigned char value, write_log logging) {
    const int before = read_u8(va);
    const bool written = write_bytes(va, &value, 1);
    const int after = read_u8(va);
    if (!written) {
        core::log("write: ! failed what=\"{}\" at=0x{:08X} reads={}", what, va, after);
        return false;
    }
    if (after != value) {
        core::log("write: ! unverified what=\"{}\" at=0x{:08X} value={}->{} reads={}", what, va,
                  before, value, after);
        return false;
    }

    if (logging == write_log::done_line) {
        core::log("write: done what=\"{}\" at=0x{:08X} value={}->{}", what, va, before, after);
    }
    return true;
}

bool core::write_u32(const char *what, unsigned va, unsigned value, write_log logging) {
    const unsigned before = read_u32(va);
    std::array<unsigned char, 4> bytes;
    std::memcpy(bytes.data(), &value, 4);
    const bool written = write_bytes(va, bytes.data(), 4);
    const unsigned after = read_u32(va);
    if (!written) {
        core::log("write: ! failed what=\"{}\" at=0x{:08X} reads=0x{:08X}", what, va, after);
        return false;
    }
    if (after != value) {
        core::log(
            "write: ! unverified what=\"{}\" at=0x{:08X} value=0x{:08X}->0x{:08X} reads=0x{:08X}",
            what, va, before, value, after);
        return false;
    }
    if (logging == write_log::done_line) {
        core::log("write: done what=\"{}\" at=0x{:08X} value=0x{:08X}->0x{:08X}", what, va, before,
                  after);
    }
    return true;
}

namespace {

/* Code bytes: the verified write plus an instruction-cache flush. */
bool code_write(unsigned va, const unsigned char *bytes, unsigned length) {
    if (!write_bytes(va, bytes, length)) { return false; }

    FlushInstructionCache(GetCurrentProcess(), code_at(va), length);
    for (unsigned i = 0; i < length; i++) {
        if (core::peek_u8(va + i) != bytes[i]) { return false; }
    }
    return true;
}

/* The `length` bytes at `va` are readable and equal `bytes`. */
bool site_holds(unsigned va, const unsigned char *bytes, unsigned length) {
    if (!core::readable(va, length)) { return false; }
    for (unsigned i = 0; i < length; i++) {
        if (core::peek_u8(va + i) != bytes[i]) { return false; }
    }
    return true;
}

/* The site must hold exactly `want`. */
bool verify_site(const char *tag, unsigned site, const unsigned char *want, int length) {
    if (!core::readable(site, static_cast<unsigned>(length))) {
        core::log("hook: ! refused site={} why=unreadable at=0x{:08X}", tag, site);
        return false;
    }
    for (int i = 0; i < length; i++) {
        const unsigned char has = core::peek_u8(site + static_cast<unsigned>(i));
        if (has == want[i]) { continue; }
        core::log("hook: ! refused site={} why=site-bytes at=0x{:08X}+{} has={:02X} want={:02X}",
                  tag, site, i, has, want[i]);
        return false;
    }
    return true;
}

/* rel32 at `at`, from the end of those 4 bytes to `target`. */
void put_rel32(unsigned char *at, unsigned target) {
    const int rel = static_cast<int>(target - (core::address_of(at) + 4));
    std::memcpy(at, &rel, 4);
}

/* `E9 rel32` to `target`, then NOPs out to `length` bytes. */
void jmp_bytes(unsigned char *out, unsigned site, unsigned target, int length) {
    const int rel = static_cast<int>(target - (site + 5));
    out[0] = 0xE9;
    std::memcpy(out + 1, &rel, 4);
    for (int i = 5; i < length; i++) { out[i] = 0x90; }
}

/*   stub: pushad; pushfd; call fn; popfd; popad; <the stolen bytes>;
 *         jmp site+length
 *   site: E9 <rel32 to stub>, then 0x90 out to `length`.
 *
 * The stolen bytes are the verified `want`, so they exist once.
 *
 * `atomic` is required for a site that executes while it is patched: two
 * separate stores would let another core run a half-written instruction. The
 * 5 bytes must sit inside one aligned qword, and go in as one lock cmpxchg8b;
 * that they fit is checked, not assumed. */
} // namespace

bool core::install_prehook(const char *tag, unsigned site, const unsigned char *want,
                           int want_length, void *fn, bool atomic) {
    std::array<unsigned char, 16> jmp;
    unsigned written = 0;

    if (want_length < 5 || want_length > static_cast<int>(jmp.size())) { return false; }
    if (!verify_site(tag, site, want, want_length)) { return false; }
    const unsigned length = static_cast<unsigned>(want_length);
    const unsigned qword_va = site & ~7u;
    const unsigned in_qword = site - qword_va;
    if (atomic && (length != 5 || in_qword + 5 > 8)) {
        core::log("hook: ! refused site={} why=straddles-qword", tag);
        return false;
    }

    auto *const stub = static_cast<unsigned char *>(
        VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!stub) {
        core::log("hook: ! refused site={} why=no-memory", tag);
        return false;
    }
    stub[written++] = 0x60; /* pushad */
    stub[written++] = 0x9C; /* pushfd */
    stub[written++] = 0xE8;
    put_rel32(stub + written, core::address_of(fn));
    written += 4;
    stub[written++] = 0x9D; /* popfd */
    stub[written++] = 0x61; /* popad */
    /* The stolen tail. */
    for (unsigned i = 0; i < length; i++) { stub[written++] = want[i]; }
    stub[written++] = 0xE9;
    put_rel32(stub + written, site + length);
    written += 4;

    jmp_bytes(jmp.data(), site, core::address_of(stub), want_length);
    if (atomic) {
        DWORD old;
        /* Both refusals write nothing, so the stub is unused. */
        if (!VirtualProtect(code_at(qword_va), 8, PAGE_EXECUTE_READWRITE, &old)) {
            VirtualFree(stub, 0, MEM_RELEASE);
            core::log("hook: ! refused site={} why=protect-failed at=0x{:08X}", tag, qword_va);
            return false;
        }
        auto *const qword = reinterpret_cast<volatile unsigned long long *>(qword_va);
        const unsigned long long old_qword = *qword;
        unsigned long long new_qword = old_qword;
        auto *const new_bytes = reinterpret_cast<unsigned char *>(&new_qword);
        for (unsigned i = 0; i < 5; i++) { new_bytes[in_qword + i] = jmp[i]; }
        if (!__sync_bool_compare_and_swap(qword, old_qword, new_qword)) {
            VirtualProtect(code_at(qword_va), 8, old, &old);
            VirtualFree(stub, 0, MEM_RELEASE);
            core::log("hook: ! refused site={} why=site-changed", tag);
            return false;
        }
        VirtualProtect(code_at(qword_va), 8, old, &old);
        FlushInstructionCache(GetCurrentProcess(), code_at(qword_va), 8);
    }
    else if (!code_write(site, jmp.data(), length)) {
        /* The site may jump into the stub: it is freed only once the site
         * holds its own bytes again. */
        if (site_holds(site, want, length) || code_write(site, want, length)) {
            VirtualFree(stub, 0, MEM_RELEASE);
        }
        core::log("hook: ! refused site={} why=unverified at=0x{:08X}", tag, site);
        return false;
    }
    core::log("hook: hooked site={} at=0x{:08X} stub=0x{:08X} resume=0x{:08X}", tag, site,
              core::address_of(stub), site + length);
    return true;
}

/* The trampoline is the stolen bytes and a jmp back, and it is
 * stack-transparent: every stolen run establishes the frame the original
 * would have, so calling it through the original's type lands each argument where the original
 * expects it. That property is per site and is checked against the
 * disassembly when a site is added. */
bool core::install_detour(detour &site) {
    std::array<unsigned char, 16> jmp;
    unsigned written = 0;

    if (site.length < 5 || site.length > static_cast<int>(jmp.size())) { return false; }
    if (!verify_site(site.tag, site.va, site.want, site.length)) { return false; }
    const unsigned length = static_cast<unsigned>(site.length);
    auto *const trampoline = static_cast<unsigned char *>(
        VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!trampoline) {
        core::log("hook: ! refused site={} why=no-memory", site.tag);
        return false;
    }
    for (unsigned i = 0; i < length; i++) { trampoline[written++] = site.want[i]; }
    trampoline[written++] = 0xE9;
    put_rel32(trampoline + written, site.va + length);
    written += 4;

    jmp_bytes(jmp.data(), site.va, core::address_of(site.replacement), site.length);
    if (!code_write(site.va, jmp.data(), length)) {
        /* Restore whatever landed, then drop the unused trampoline. */
        code_write(site.va, site.want, length);
        VirtualFree(trampoline, 0, MEM_RELEASE);
        core::log("hook: ! refused site={} why=unverified at=0x{:08X}", site.tag, site.va);
        return false;
    }
    site.trampoline = trampoline;
    site.patched = true;
    *site.original = trampoline;
    core::log("hook: detoured site={} at=0x{:08X} to=0x{:08X} original=0x{:08X}", site.tag, site.va,
              core::address_of(site.replacement), core::address_of(trampoline));
    return true;
}

bool core::remove_detour(detour &site) {
    if (!site.patched) { return true; }
    if (!code_write(site.va, site.want, static_cast<unsigned>(site.length))) { return false; }

    site.patched = false;
    return true;
}
