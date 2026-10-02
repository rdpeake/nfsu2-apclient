/*
 * connection_refused.cpp - see connection_refused.h.
 */
#include "launch/connection_refused.h"

#include <algorithm>

namespace launch {

using core::fixed_text;

namespace {

std::string_view refusal_reason(std::string_view code) {
    if (code == "InvalidSlot") {
        return "The room has no slot by that name, is it spelled exactly as in the room?";
    }
    if (code == "InvalidGame") { return "That slot belongs to a different game."; }
    if (code == "IncompatibleVersion") {
        return "The server needs a newer Archipelago client than this mod, update the NFSU2 "
               "apworld.";
    }
    if (code == "InvalidPassword") { return "The password is wrong, or the room needs one."; }
    if (code == "InvalidItemsHandling") {
        return "The server will not accept how this mod receives items, update the NFSU2 apworld.";
    }
    return {};
}

} // namespace
} // namespace launch

core::fixed_text<600> launch::connection_refused_text(std::string_view codes,
                                                      std::string_view slot) {
    fixed_text<600> text;
    fixed_text<64> slot_text;
    slot_text.append_drawable(slot);
    text.append("The room refused slot \"{}\".", slot_text.view());
    bool any = false;
    while (!codes.empty()) {
        while (!codes.empty() && (codes.front() == ',' || codes.front() == ' ')) {
            codes.remove_prefix(1);
        }
        const std::size_t end = codes.find(',');
        /* One code: at most 63 characters of it. */
        const std::string_view code(codes.data(), std::min<std::size_t>({end, codes.size(), 63}));
        codes.remove_prefix(std::min(end, codes.size()));
        if (code.empty()) { continue; }
        const std::string_view reason = refusal_reason(code);
        if (!reason.empty()) { text.append(" {}", reason); }
        else { text.append(" Reason given: {}.", code); }
        any = true;
    }
    if (!any) { text.append(" The room gave no reason."); }
    return text;
}
