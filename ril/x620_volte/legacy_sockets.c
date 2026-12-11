// SPDX-License-Identifier: Apache-2.0

#include <dlfcn.h>
#include <string.h>

// Android 11 init replaces hyphens in socket names when exporting their FDs.
// The EUI MAL library looks up the original environment name directly.
char* getenv(const char* name) {
    char* (*getenv_from_libc)(const char*) = dlsym(RTLD_NEXT, "getenv");
    if (getenv_from_libc == NULL) {
        return NULL;
    }
    if (strcmp(name, "ANDROID_SOCKET_mal-mfi") == 0) {
        name = "ANDROID_SOCKET_mal_mfi";
    }
    return getenv_from_libc(name);
}
