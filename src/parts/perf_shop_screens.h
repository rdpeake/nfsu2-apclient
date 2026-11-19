/*
 * perf_shop_screens.h - the shop's vtable slots that perf_shop_hooks.cpp
 * takes over, with the replacements perf_shop_screens.cpp defines.
 */
#ifndef NFSU2_AP_PERF_SHOP_SCREENS_H
#define NFSU2_AP_PERF_SHOP_SCREENS_H

#include <array>

namespace parts {

/* One .rdata vtable slot. */
struct vtable_takeover {
    const char *tag;
    unsigned va;        /* the slot */
    unsigned shipped;   /* the shipped function it must hold */
    void *replacement;  /* ours */
    void **original;    /* receives what the slot held, which ours chains to */
    bool allow_foreign; /* may chain to NFSU2Unlimiter's painter instead */
};
using vtable_takeovers = std::array<vtable_takeover, 8>;
vtable_takeovers screen_takeovers();

} // namespace parts

#endif /* NFSU2_AP_PERF_SHOP_SCREENS_H */
