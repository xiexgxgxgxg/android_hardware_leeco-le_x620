// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <string_view>

namespace x620 {
inline int single_slot(std::string_view state) {
    if (state == "LOADED,ABSENT") return 0;
    if (state == "ABSENT,LOADED") return 1;
    return -1;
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
