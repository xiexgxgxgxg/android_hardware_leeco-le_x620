// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <charconv>
#include <cstring>
#include <string_view>

namespace x620 {

inline bool ordinary_number(std::string_view address) {
    if (address == "10000") return true;
    if (!address.empty() && address.front() == '+') address.remove_prefix(1);
    return address.size() >= 7 && address.size() <= 15 &&
           address.find_first_not_of("0123456789") == address.npos;
}

inline bool parse_decimal(std::string_view text, int& value) {
    if (text.empty() || text.front() < '0' || text.front() > '9') return false;
    const char* end = text.data() + text.size();
    auto result = std::from_chars(text.data(), end, value);
    return result.ec == std::errc{} && result.ptr == end;
}

inline bool incoming_voice(const char* const* fields, size_t bytes, int& id, int& seq) {
    return fields && bytes >= 5 * sizeof(*fields) && fields[0] && fields[3] && fields[4] &&
           std::string_view(fields[3]) == "20" && parse_decimal(fields[0], id) &&
           id >= 1 && id <= 7 && parse_decimal(fields[4], seq);
}

// MTK excludes mode 20 calls from the CS list. Translate only voice and
// preserve index, direction, state, multiparty flag and number presentation.
inline void normalize_ims_voice(char* line, bool full_voice, std::string_view test_number,
                                bool only_call = false) {
    if (!line) return;
    std::string_view row(line);
    if (row.substr(0, 6) != "+CLCC:") return;
    row.remove_prefix(6);
    const auto first = row.find_first_not_of(' ');
    if (first == row.npos) return;
    row.remove_prefix(first);
    const auto index_end = row.find(',');
    int index;
    if (index_end == row.npos || !parse_decimal(row.substr(0, index_end), index) ||
        index < 1 || index > 7) return;
    row.remove_prefix(index_end);
    if (row.size() < 9 || (row[1] != '0' && row[1] != '1') || row[2] != ',' ||
        row[3] < '0' || row[3] > '5' || row.substr(4, 4) != ",20," ||
        (row[8] != '0' && row[8] != '1')) return;
    char* mode = line + (row.data() - line) + 5;
    if (row.size() > 9 && row[9] != ',') return;
    if (row.substr(9, 2) == ",\"") {
        auto number = row.substr(11);
        auto end = number.find('"');
        if (end == number.npos) return;
        auto address = number.substr(0, end);
        if (address.substr(0, 4) == "tel:" || address.substr(0, 4) == "sip:") {
            address.remove_prefix(4);
        }
        address = address.substr(0, address.find_first_of(";@"));
        if (!full_voice && (test_number.empty() || row[1] != '0' || address != test_number)) return;
        if (address.find_first_not_of("+0123456789") == address.npos) {
            char* dest = mode + 6;
            memmove(dest, address.data(), address.size());
            memmove(dest + address.size(), number.data() + end, number.size() - end + 1);
        }
    } else if (!full_voice) {
        return;
    }
    // Without a foreground or held call, MTK state 5 needs ATA, not CHLD=2.
    if (only_call && full_voice && row[1] == '1' && row[3] == '5') mode[-2] = '4';
    memmove(mode, mode + 1, strlen(mode + 1) + 1);
}
}  // namespace x620
