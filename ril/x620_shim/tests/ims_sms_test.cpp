// SPDX-License-Identifier: Apache-2.0
#include "../ims_sms.h"

#include <cassert>
#include <string>

enum Family { GSM = 1, CDMA = 2 };
struct Message {
    Family tech;
    unsigned char retry;
    int messageRef;
    union { char** gsmMessage; void* cdmaMessage; } message;
};

int main() {
    // 9-byte SMSC plus its length byte, 20-byte TPDU.
    std::string hex = "09" + std::string(58, 'a');
    assert(x620::sms_hex_length(hex.c_str(), 20 * 16) == 60);
    assert(x620::sms_hex_length(hex.c_str(), 60) == 60);
    assert(!x620::sms_hex_length(nullptr, 320));
    assert(!x620::sms_hex_length("01G0", 64));
    assert(!x620::sms_hex_length("0000A", 80));
    char pdu[] = "0100";
    char* pair[] = {nullptr, pdu};
    Message sms = {GSM, 0, 0, {pair}};
    assert(x620::unwrap_sms(&sms, 25, GSM));
    assert(x620::unwrap_sms(&sms, sizeof(sms), GSM));
    assert(!x620::unwrap_sms(&sms, 8, GSM));
    sms.tech = CDMA;
    assert(!x620::unwrap_sms(&sms, 25, GSM));
    sms.tech = GSM;
    pair[1] = nullptr;
    assert(!x620::unwrap_sms(&sms, 25, GSM));
}
