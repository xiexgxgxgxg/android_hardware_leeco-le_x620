// SPDX-License-Identifier: Apache-2.0
#include "../ims_voice.h"

#include <cassert>
#include <string>

static void check(std::string line, const char* expected, bool all = true) {
    for (size_t i = 0; i < line.size(); ++i) {
        std::string partial = line.substr(0, i);
        x620::normalize_ims_voice(partial.data(), all, "10000");
    }
    x620::normalize_ims_voice(line.data(), all, "10000");
    assert(strcmp(line.c_str(), expected) == 0);
}

int main() {
    for (const char* number : {"10000", "12345678", "13900000000", "+8613900000000"}) {
        assert(x620::ordinary_number(number));
    }
    for (const char* number : {"", "112", "110", "911", "120", "119", "*#06#", "1234567,8",
                               "+", "+1234567890123456", "*21*12345678#"}) {
        assert(!x620::ordinary_number(number));
    }
    check("+CLCC: 1,0,2,20,0,\"10000;phone-context=ims\",129",
          "+CLCC: 1,0,2,0,0,\"10000\",129", false);
    check("+CLCC: 2,1,4,20,0,\"tel:+8613900000000;phone-context=ims\",145",
          "+CLCC: 2,1,4,0,0,\"+8613900000000\",145");
    check("+CLCC: 1,1,0,20,0,\"sip:12345678@ims.invalid\",129",
          "+CLCC: 1,1,0,0,0,\"12345678\",129");
    check("+CLCC: 1,1,4,20,0", "+CLCC: 1,1,4,0,0");
    check("+CLCC: 1,1,5,20,0,\"\",129", "+CLCC: 1,1,5,0,0,\"\",129");
    check("+CLCC: 1,0,0,20,0,\"12345678\",129", "+CLCC: 1,0,0,20,0,\"12345678\",129", false);
    for (const char* line : {"+CLCC: 1,0,0,0,0", "+CLCC: 1,0,0,21,0", "+CLCC: 8,1,4,20,0",
                             "+CLCC: 1,1,4,20,0,\"partial", "+CLCC: 1,1,6,20,0"}) {
        check(line, line);
    }
    char waiting[] = "+CLCC: 1,1,5,20,0,\"12345678\",129";
    x620::normalize_ims_voice(waiting, true, "", true);
    assert(!strcmp(waiting, "+CLCC: 1,1,4,0,0,\"12345678\",129"));
    const char* fields[] = {"2", "", "129", "20", "42", nullptr};
    int id, seq;
    assert(x620::incoming_voice(fields, sizeof(fields), id, seq) && id == 2 && seq == 42);
    assert(!x620::incoming_voice(fields, 4 * sizeof(char*), id, seq));
    fields[4] = "42a";
    assert(!x620::incoming_voice(fields, sizeof(fields), id, seq));
    fields[4] = "42";
    fields[3] = "0";
    assert(!x620::incoming_voice(fields, sizeof(fields), id, seq));
}
