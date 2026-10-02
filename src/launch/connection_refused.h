/*
 * connection_refused.h - the connection window's plain-English text for the
 * room's ConnectionRefused packet. No Win32, host-tested.
 */
#ifndef NFSU2_AP_CONNECTION_REFUSED_H
#define NFSU2_AP_CONNECTION_REFUSED_H

#include "core/fixed_text.h"

#include <string_view>

namespace launch {

/* The room's ConnectionRefused error codes (comma-separated, as the client
 * reports them) in plain English, for slot `slot`. */
core::fixed_text<600> connection_refused_text(std::string_view codes, std::string_view slot);

} // namespace launch

#endif /* NFSU2_AP_CONNECTION_REFUSED_H */
