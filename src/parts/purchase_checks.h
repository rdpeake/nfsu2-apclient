/*
 * purchase_checks.h - what queueing a purchase's checks came to, and the
 * shop's dialog text when it came to a refund. No Win32, host-tested.
 */
#ifndef NFSU2_AP_PURCHASE_CHECKS_H
#define NFSU2_AP_PURCHASE_CHECKS_H

#include "core/fixed_text.h"

#include <string_view>

namespace parts {

/* Every check of a purchase queued, or none: offline (checks cannot be sent
 * now) or queue_full. */
enum class purchase_checks { queued, offline, queue_full };
std::string_view purchase_checks_name(purchase_checks outcome);

/* The one-button dialog after a refund: "<bought>: <reason>, refunded." The
 * dialog uses its text as a format, so `bought` goes through the drawable-text
 * rule and the text holds no '%'. Empty for queued. */
core::fixed_text<96> refund_dialog_text(std::string_view bought, purchase_checks outcome);

} // namespace parts

#endif /* NFSU2_AP_PURCHASE_CHECKS_H */
