/*
 * game_memory.h - reading game memory, writing it with verification, and
 * patching code.
 *
 * Nothing writes game memory without reading it back, except the direct
 * stores (poke_u8, poke_u32) on the game thread; a file that makes them names
 * them in its glossary: grep -rn "using core::poke_" src.
 * Every code patch first checks that the site holds exactly the bytes this
 * client was written against, so a different SPEED2.EXE, or a site another
 * mod already owns, is refused and logged rather than overwritten.
 */
#ifndef NFSU2_AP_CORE_GAME_MEMORY_H
#define NFSU2_AP_CORE_GAME_MEMORY_H

#include "core/fixed_text.h"

#include <windows.h>

#include <string_view>

namespace core {

/* What read_u32() answers when the address is not readable. */
inline constexpr unsigned unreadable_u32 = 0xFFFFFFFFu;

/* `length` bytes at `p` are committed and readable now. Inside the exe's
 * image, once proved, it asks the system nothing. */
bool readable(const void *p, unsigned length);
/* Walks the exe's image once: when every region is readable, its statics
 * are taken as readable for the life of the process. The launch gate, before
 * the first frame. */
bool prove_image_readable();
/* The NUL-terminated text at `va`: at most `max_length` characters, never
 * past the readable memory it starts in; empty when `va` is unreadable. */
std::string_view readable_text(unsigned va, unsigned max_length);
/* The 4 bytes at `va`, or unreadable_u32. */
unsigned read_u32(unsigned va);
/* The byte at `va`, or -1. */
int read_u8(unsigned va);
/* A pointer read_u32() gave: neither null nor unreadable. */
inline bool pointer_ok(unsigned p) { return p && p != unreadable_u32; }
/* The pointer at `va`, or 0 when it is null or unreadable. */
inline unsigned read_pointer(unsigned va) {
    const unsigned p = read_u32(va);
    return pointer_ok(p) ? p : 0;
}
/* The 4 bytes at base + offset, or 0 when base is not a pointer or the field
 * is unreadable. */
inline unsigned read_field_u32(unsigned base, unsigned offset) {
    return pointer_ok(base) && readable(reinterpret_cast<const void *>(base + offset), 4)
               ? *reinterpret_cast<const volatile unsigned *>(base + offset)
               : 0;
}
inline bool readable(unsigned va, unsigned length) {
    return readable(reinterpret_cast<const void *>(va), length);
}
/* Unchecked reads, for memory the caller has already found readable. */
inline unsigned peek_u32(unsigned va) { return *reinterpret_cast<const volatile unsigned *>(va); }
inline unsigned char peek_u8(unsigned va) {
    return *reinterpret_cast<const volatile unsigned char *>(va);
}
inline signed char peek_s8(unsigned va) {
    return *reinterpret_cast<const volatile signed char *>(va);
}
inline unsigned short peek_u16(unsigned va) {
    return *reinterpret_cast<const volatile unsigned short *>(va);
}
inline short peek_s16(unsigned va) { return *reinterpret_cast<const volatile short *>(va); }
inline float peek_f32(unsigned va) { return *reinterpret_cast<const volatile float *>(va); }
/* Unchecked stores: the direct writes listed above, on the game thread. */
inline void poke_u32(unsigned va, unsigned value) {
    *reinterpret_cast<volatile unsigned *>(va) = value;
}
inline void poke_u8(unsigned va, unsigned char value) {
    *reinterpret_cast<volatile unsigned char *>(va) = value;
}

/* The game's function at `va`, as type `Function` (with its calling
 * convention): core::game_function<void __cdecl(int)>(va)(id). */
template <typename Function> Function *game_function(unsigned va) {
    return reinterpret_cast<Function *>(va);
}
/* The address of one of our objects, as the game stores a pointer. */
inline unsigned address_of(const void *object) { return reinterpret_cast<unsigned>(object); }
/* Text at `va` the caller has proved readable. */
inline const char *text_at(unsigned va) { return reinterpret_cast<const char *>(va); }

/* A loaded module and its file. */
struct code_module {
    HMODULE handle = nullptr;
    fixed_text<MAX_PATH> file{"?"};
};
/* The loaded module whose executable code holds `address`; no handle and
 * file "?" for anything else. */
code_module code_module_at(const void *address);

/* Whether a verified write that succeeds logs a line; a failure always does. */
enum class write_log { done_line, failures_only };

/* The verified write: unprotect, write, restore, read back. False on any failure. */
bool write_u8(const char *what, unsigned va, unsigned char value, write_log logging);
bool write_u32(const char *what, unsigned va, unsigned value, write_log logging);

/* A pre-hook at `site`: `want_length` bytes verified against `want`, replaced by a
 * jmp to a stub that runs `fn` with all registers saved and then the stolen
 * bytes. `atomic` writes the 5-byte jmp with one 8-byte compare-exchange, for
 * a site another thread may be executing. */
bool install_prehook(const char *tag, unsigned site, const unsigned char *want, int want_length,
                     void *fn, bool atomic);

/* A detour: the original is reached through a trampoline of its own stolen
 * bytes, so the replacement can change the answer. */
struct detour {
    const char *tag;
    unsigned va;
    const unsigned char *want; /* the bytes the site must hold */
    int length;                /* of `want`: whole instructions, >= 5 */
    void *replacement;
    void **original; /* receives the trampoline, which runs the original */
    unsigned char *trampoline;
    bool patched;
};
bool install_detour(detour &site);
/* Puts the stolen bytes back. False if the restore did not verify. */
bool remove_detour(detour &site);

} // namespace core

#endif /* NFSU2_AP_CORE_GAME_MEMORY_H */
