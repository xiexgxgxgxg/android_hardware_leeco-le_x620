// SPDX-License-Identifier: Apache-2.0

#include <dlfcn.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

int snprintf(char* buffer, size_t length, const char* format, ...) {
    if (format == NULL) {
        Dl_info caller;
        if (dladdr(__builtin_return_address(0), &caller) != 0 && caller.dli_fname != NULL) {
            const char* separator = strrchr(caller.dli_fname, '/');
            const char* library = separator == NULL ? caller.dli_fname : separator + 1;
            // EUI's SIM manager passes NULL for the optional command prefix.
            // The destination field is an empty string when no prefix is supplied.
            if (strcmp(library, "libmal_simmngr.so") == 0) {
                if (length != 0) {
                    buffer[0] = '\0';
                }
                return 0;
            }
        }
    }

    va_list args;
    va_start(args, format);
    int result = vsnprintf(buffer, length, format, args);
    va_end(args);
    return result;
}

// Explicit import for libmal_simmngr when init starts MAL in a new domain.
extern __typeof__(snprintf) x620_sim_snprintf __attribute__((alias("snprintf")));
