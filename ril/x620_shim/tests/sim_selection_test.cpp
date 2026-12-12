// SPDX-License-Identifier: Apache-2.0
#include "../sim_selection.h"

#include <cassert>
#include <initializer_list>

int main() {
    assert(x620::primary_slot("LOADED,ABSENT", 1) == 0);
    assert(x620::primary_slot("ABSENT,LOADED", 2) == 1);
    assert(x620::primary_slot("ABSENT,LOADED", 1) == -1);
    assert(x620::primary_slot("LOADED,ABSENT", 2) == -1);
    for (int owner : {1, 2}) assert(x620::primary_slot("LOADED,LOADED", owner) == owner - 1);
    for (int owner : {-1, 0, 3}) assert(x620::primary_slot("LOADED,LOADED", owner) == -1);
    for (const char* state : {"", "ABSENT,ABSENT", "UNKNOWN,LOADED",
                              "LOADED,READY", "LOADED", "ABSENT,NOT_READY"}) {
        for (int owner : {1, 2}) assert(x620::primary_slot(state, owner) == -1);
    }
    for (const char* command : {"AT+EFUN=0", "AT+EFUN=1", "AT+EFUN=2", "AT+EFUN=3"}) {
        assert(x620::radio_power_command(command));
    }
    for (const char* command : {"", "AT+EFUN?", "AT+EFUN=30", "AT+CGATT=0"}) {
        assert(!x620::radio_power_command(command));
    }
    assert(x620::vendor_family(32768) == 65536);
    assert(x620::vendor_family(36868) == 81928);
    assert(x620::vendor_family(81928) == 81928);
    assert(x620::vendor_family(65536) == 65536);
    assert(x620::vendor_family(0) == 0);
}
