// SPDX-License-Identifier: Apache-2.0

#include <arpa/inet.h>
#include <cutils/properties.h>
#include <dlfcn.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <string.h>

static int get_ccmni_prefix(const char* key, char* value) {
    static const char key_prefix[] = "net.ipv6.";
    static const char key_suffix[] = ".prefix";
    if (strncmp(key, "net.ipv6.ccmni", sizeof("net.ipv6.ccmni") - 1) != 0) {
        return 0;
    }
    const char* name_start = key + sizeof(key_prefix) - 1;
    const char* name_end = strchr(name_start, '.');
    if (name_end == NULL || strcmp(name_end, key_suffix) != 0 ||
        name_end - name_start >= IFNAMSIZ) {
        return 0;
    }
    const size_t name_length = name_end - name_start;
    struct ifaddrs* interfaces;
    if (getifaddrs(&interfaces) != 0) {
        return 0;
    }

    int length = 0;
    for (const struct ifaddrs* entry = interfaces; entry != NULL; entry = entry->ifa_next) {
        if (entry->ifa_addr == NULL || entry->ifa_addr->sa_family != AF_INET6 ||
            entry->ifa_netmask == NULL || !(entry->ifa_flags & IFF_UP) ||
            strlen(entry->ifa_name) != name_length ||
            strncmp(entry->ifa_name, name_start, name_length) != 0) {
            continue;
        }
        struct in6_addr address = ((const struct sockaddr_in6*)entry->ifa_addr)->sin6_addr;
        const struct in6_addr* mask = &((const struct sockaddr_in6*)entry->ifa_netmask)->sin6_addr;
        if (IN6_IS_ADDR_LINKLOCAL(&address) || IN6_IS_ADDR_UNSPECIFIED(&address) ||
            IN6_IS_ADDR_LOOPBACK(&address)) {
            continue;
        }
        for (size_t byte = 0; byte < sizeof(address.s6_addr); ++byte) {
            address.s6_addr[byte] &= mask->s6_addr[byte];
        }
        if (inet_ntop(AF_INET6, &address, value, PROPERTY_VALUE_MAX) != NULL) {
            length = strlen(value);
            break;
        }
    }
    freeifaddrs(interfaces);
    return length;
}

// MAL predates LinkProperties and looks up the IMS interface's IPv6 prefix
// in a net.* property that Android 11 no longer publishes.
int property_get(const char* key, char* value, const char* default_value) {
    int (*get_property)(const char*, char*, const char*) = dlsym(RTLD_NEXT, "property_get");
    const int prefix_length = get_ccmni_prefix(key, value);
    if (prefix_length != 0) {
        return prefix_length;
    }
    if (get_property != NULL) {
        return get_property(key, value, default_value);
    }
    value[0] = '\0';
    return 0;
}

// The EUI data manager must use the interface-aware lookup even when
// libcutils is already loaded before the compatibility library.
extern __typeof__(property_get) x620_ims_property_get __attribute__((alias("property_get")));
