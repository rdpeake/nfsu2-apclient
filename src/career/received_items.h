/*
 * received_items.h - what the room has sent (received_items.cpp).
 */
#ifndef NFSU2_AP_RECEIVED_ITEMS_H
#define NFSU2_AP_RECEIVED_ITEMS_H

#include "career/item_list.h"

namespace career {

inline constexpr std::size_t max_items = 4096;
using received_item_list = item_list<max_items>;

/* The slot's items in the room's order. Any thread. */
const received_item_list &items();
/* career::forget_connection's item part. */
void forget_items();

} // namespace career

#endif /* NFSU2_AP_RECEIVED_ITEMS_H */
