// SPDX-License-Identifier: Apache-2.0

#include <stddef.h>
#include <string.h>

// The 32-bit EUI volte_stack imports these Android 6 libc symbols.
void bzero(void* destination, size_t length) {
    memset(destination, 0, length);
}

void bcopy(const void* source, void* destination, size_t length) {
    memmove(destination, source, length);
}
