// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <string_view>

namespace x620 {
// simswitch is one-based. Reject transient SIM states and the old slot
// while the modem is handing over its one LTE protocol.
inline int primary_slot(std::string_view state, int owner) {
    if (owner < 1 || owner > 2) return -1;
    if (state == "LOADED,LOADED") return owner - 1;
    if (owner == 1 && state == "LOADED,ABSENT") return 0;
    if (owner == 2 && state == "ABSENT,LOADED") return 1;
    return -1;
}

inline bool radio_power_command(std::string_view command) {
    return command == "AT+EFUN=0" || command == "AT+EFUN=1" ||
           command == "AT+EFUN=2" || command == "AT+EFUN=3";
}

// Android 11 SET uses TelephonyManager bit positions. These are the two
// families returned by X620's GET after conversion by the framework.
inline int vendor_family(int mask) {
    constexpr int gsm = 1 << 15, umts = 1 << 2, lte = 1 << 12;
    if (mask == gsm) return 1 << 16;
    if (mask == (gsm | umts | lte)) return (1 << 16) | (1 << 3) | (1 << 14);
    return mask;
}
}  // namespace x620
