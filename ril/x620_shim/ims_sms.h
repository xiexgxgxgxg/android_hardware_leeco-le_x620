// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace x620 {

// EUI passes a terminated ASCII PDU and advertises TPDU bytes * 16.
// Android consumes the exact number of hex digits, including the SMSC.
inline size_t sms_hex_length(const char* pdu, size_t advertised) {
    if (!pdu || !advertised) return 0;
    constexpr size_t max_digits = 512;
    const size_t n = strnlen(pdu, advertised > max_digits ? max_digits + 1 : advertised);
    if (n < 4 || n > max_digits || n % 2) return 0;
    const std::string_view hex(pdu, n);
    return hex.find_first_not_of("0123456789ABCDEFabcdef") == hex.npos ? n : 0;
}

// Android 11 dispatchImsGsmSms reports the serialized size (25 on LP64).
template <typename Message, typename Tech>
inline bool unwrap_sms(const Message* sms, size_t length, Tech gsm) {
    constexpr size_t wire_size = sizeof(Tech) + 1 + sizeof(int32_t) + 2 * sizeof(char*);
    return sms && (length == sizeof(Message) || length == wire_size) && sms->tech == gsm &&
           sms->message.gsmMessage && sms->message.gsmMessage[1] &&
           sms->message.gsmMessage[1][0] != '\0';
}
}  // namespace x620
