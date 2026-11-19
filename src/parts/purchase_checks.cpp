/*
 * purchase_checks.cpp - see purchase_checks.h.
 */
#include "parts/purchase_checks.h"

std::string_view parts::purchase_checks_name(purchase_checks outcome) {
    switch (outcome) {
        case purchase_checks::queued:
            return "queued";
        case purchase_checks::offline:
            return "offline";
        case purchase_checks::queue_full:
            return "queue-full";
    }
    return "?";
}

core::fixed_text<96> parts::refund_dialog_text(std::string_view bought, purchase_checks outcome) {
    core::fixed_text<96> text;
    const std::string_view reason = outcome == purchase_checks::offline      ? "not connected"
                                    : outcome == purchase_checks::queue_full ? "send queue full"
                                                                             : "";
    if (reason.empty()) { return text; }
    text.append_drawable(bought, 60);
    text.append(": {}, refunded.", reason);
    return text;
}
