/*
 * Compatibility helpers for legacy MediaTek 6.0 RIL, NVRAM, and C2K blobs.
 */

#include <errno.h>
#include <net/if.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cutils/sockets.h>

#ifndef SIOCDEVPRIVATE
#define SIOCDEVPRIVATE 0x89F0
#endif

#define MTK_SIOCSTXQSTATE (SIOCDEVPRIVATE + 0)
#define MTK_SIOCCCMNICFG (SIOCDEVPRIVATE + 1)

static size_t utf16_char_utf8_len(uint16_t ch) {
    if (ch < 0x80) return 1;
    if (ch < 0x800) return 2;
    return 3;
}

size_t strnlen16to8(const uint16_t* utf16Str, size_t len) {
    size_t utf8Len = 0;

    if (utf16Str == NULL) {
        return 0;
    }

    while (len != 0 && *utf16Str != 0) {
        uint16_t ch = *utf16Str++;
        len--;
        if (ch >= 0xD800 && ch <= 0xDBFF && len != 0 &&
            *utf16Str >= 0xDC00 && *utf16Str <= 0xDFFF) {
            utf16Str++;
            len--;
            utf8Len += 4;
        } else {
            utf8Len += utf16_char_utf8_len(ch);
        }
    }

    return utf8Len;
}

char* strncpy16to8(char* utf8Str, const uint16_t* utf16Str, size_t len) {
    char* out = utf8Str;

    if (utf8Str == NULL) {
        return NULL;
    }
    if (utf16Str == NULL) {
        *out = '\0';
        return utf8Str;
    }

    while (len != 0 && *utf16Str != 0) {
        uint32_t cp = *utf16Str++;
        len--;
        if (cp >= 0xD800 && cp <= 0xDBFF && len != 0 &&
            *utf16Str >= 0xDC00 && *utf16Str <= 0xDFFF) {
            uint32_t low = *utf16Str++;
            len--;
            cp = 0x10000 + (((cp - 0xD800) << 10) | (low - 0xDC00));
            *out++ = (char)(0xF0 | (cp >> 18));
            *out++ = (char)(0x80 | ((cp >> 12) & 0x3F));
            *out++ = (char)(0x80 | ((cp >> 6) & 0x3F));
            *out++ = (char)(0x80 | (cp & 0x3F));
        } else if (cp < 0x80) {
            *out++ = (char)cp;
        } else if (cp < 0x800) {
            *out++ = (char)(0xC0 | (cp >> 6));
            *out++ = (char)(0x80 | (cp & 0x3F));
        } else {
            *out++ = (char)(0xE0 | (cp >> 12));
            *out++ = (char)(0x80 | ((cp >> 6) & 0x3F));
            *out++ = (char)(0x80 | (cp & 0x3F));
        }
    }

    *out = '\0';
    return utf8Str;
}

char* strndup16to8(const uint16_t* s, size_t n) {
    if (s == NULL) {
        return NULL;
    }

    size_t utf8Len = strnlen16to8(s, n);
    char* ret = (char*)malloc(utf8Len + 1);
    if (ret == NULL) {
        return NULL;
    }

    strncpy16to8(ret, s, n);
    return ret;
}

char* strdup16to8(const uint16_t* s) {
    if (s == NULL) {
        return NULL;
    }

    size_t len = 0;
    while (s[len] != 0) {
        len++;
    }
    return strndup16to8(s, len);
}

static uint32_t utf8_next_cp(const uint8_t** p) {
    const uint8_t* s = *p;
    uint32_t ch = *s++;

    if ((ch & 0x80) == 0) {
        *p = s;
        return ch;
    }
    if ((ch & 0xE0) == 0xC0 && (s[0] & 0xC0) == 0x80) {
        ch = ((ch & 0x1F) << 6) | (s[0] & 0x3F);
        *p = s + 1;
        return ch;
    }
    if ((ch & 0xF0) == 0xE0 && (s[0] & 0xC0) == 0x80 && (s[1] & 0xC0) == 0x80) {
        ch = ((ch & 0x0F) << 12) | ((s[0] & 0x3F) << 6) | (s[1] & 0x3F);
        *p = s + 2;
        return ch;
    }
    if ((ch & 0xF8) == 0xF0 && (s[0] & 0xC0) == 0x80 &&
        (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
        ch = ((ch & 0x07) << 18) | ((s[0] & 0x3F) << 12) |
             ((s[1] & 0x3F) << 6) | (s[2] & 0x3F);
        *p = s + 3;
        return ch;
    }

    *p = s;
    return 0xFFFD;
}

uint16_t* strdup8to16(const char* s, size_t* out_len) {
    if (s == NULL) {
        if (out_len != NULL) {
            *out_len = 0;
        }
        return NULL;
    }

    size_t utf16Len = 0;
    const uint8_t* p = (const uint8_t*)s;
    while (*p != '\0') {
        uint32_t cp = utf8_next_cp(&p);
        utf16Len += (cp > 0xFFFF) ? 2 : 1;
    }

    uint16_t* ret = (uint16_t*)malloc((utf16Len + 1) * sizeof(uint16_t));
    if (ret == NULL) {
        if (out_len != NULL) {
            *out_len = 0;
        }
        return NULL;
    }

    uint16_t* dst = ret;
    p = (const uint8_t*)s;
    while (*p != '\0') {
        uint32_t cp = utf8_next_cp(&p);
        if (cp > 0xFFFF) {
            cp -= 0x10000;
            *dst++ = (uint16_t)(0xD800 + (cp >> 10));
            *dst++ = (uint16_t)(0xDC00 + (cp & 0x3FF));
        } else {
            *dst++ = (uint16_t)cp;
        }
    }
    *dst = 0;

    if (out_len != NULL) {
        *out_len = utf16Len;
    }
    return ret;
}

int socket_loopback_client(int port, int type) {
    return socket_network_client("127.0.0.1", port, type);
}

static int ccmni_dev_ioctl(const char* ifname, unsigned long cmd, int value) {
    if (ifname == NULL) {
        errno = EINVAL;
        return -1;
    }

    int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        return -1;
    }

    struct ifreq ifr;
    memset(&ifr, 0, sizeof(ifr));
    strlcpy(ifr.ifr_name, ifname, sizeof(ifr.ifr_name));
    ifr.ifr_ifru.ifru_ivalue = value;

    int ret = ioctl(fd, cmd, &ifr);
    int saved_errno = errno;
    close(fd);
    errno = saved_errno;
    return ret;
}

int ifc_set_txq_state(const char* ifname, int state) {
    return ccmni_dev_ioctl(ifname, MTK_SIOCSTXQSTATE, state);
}

int ifc_ccmni_md_cfg(const char* ifname, int md_id) {
    return ccmni_dev_ioctl(ifname, MTK_SIOCCCMNICFG, md_id);
}
