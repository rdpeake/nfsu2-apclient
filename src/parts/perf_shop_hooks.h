/*
 * perf_shop_hooks.h - installing and removing the performance shop's hooks
 * (perf_shop_hooks.cpp).
 */
#ifndef NFSU2_AP_PERF_SHOP_HOOKS_H
#define NFSU2_AP_PERF_SHOP_HOOKS_H

namespace parts {

/* All or nothing; false having said why and put back what it wrote. */
bool arm();
void disarm();
/* The shop's vtable slots are ours. Any thread. */
bool shop_taken();

} // namespace parts

#endif /* NFSU2_AP_PERF_SHOP_HOOKS_H */
