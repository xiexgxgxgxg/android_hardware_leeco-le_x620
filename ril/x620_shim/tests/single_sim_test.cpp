// SPDX-License-Identifier: Apache-2.0
#include "../single_sim.h"

#include <cassert>
#include <initializer_list>

int main() {
    assert(x620::single_slot("LOADED,ABSENT") == 0);
    assert(x620::single_slot("ABSENT,LOADED") == 1);
    for (const char* state : {"", "ABSENT,ABSENT", "LOADED,LOADED", "UNKNOWN,LOADED",
                              "LOADED,READY", "LOADED", "ABSENT,NOT_READY"}) {
        assert(x620::single_slot(state) == -1);
    }
    assert(x620::vendor_family(32768) == 65536);
    assert(x620::vendor_family(36868) == 81928);
    assert(x620::vendor_family(81928) == 81928);
    assert(x620::vendor_family(65536) == 65536);
    assert(x620::vendor_family(0) == 0);
}
