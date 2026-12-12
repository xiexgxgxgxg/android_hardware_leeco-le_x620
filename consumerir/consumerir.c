// SPDX-License-Identifier: Apache-2.0
#include <errno.h>
#include <fcntl.h>
#include <hardware/consumerir.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static const consumerir_freq_range_t carriers[] = {
    {30000, 30000}, {33000, 33000}, {36000, 36000},
    {38000, 38000}, {40000, 40000}, {56000, 56000}
};

static int count_freqs(consumerir_device_t *dev) {
    (void)dev;
    return sizeof(carriers) / sizeof(carriers[0]);
}

static int get_freqs(consumerir_device_t *dev, size_t len, consumerir_freq_range_t *out) {
    size_t count = count_freqs(dev);
    if (len < count) count = len;
    if (!out) return -EINVAL;
    memcpy(out, carriers, count * sizeof(*out));
    return (int)count;
}

static int transmit(consumerir_device_t *dev, int freq, const int *pattern, int len) {
    (void)dev;
    if (freq < 30000 || freq > 56000 || !pattern || len <= 0 || len > 2000000)
        return -EINVAL;
    int total = 0;
    for (int i = 0; i < len; ++i) {
        if (pattern[i] <= 0 || pattern[i] > 2000000 - total) return -EINVAL;
        total += pattern[i];
    }

    // MT6797 memory PWM takes 32-bit words, LSB first, one bit per us.
    // Zero padding leaves the emitter off after an odd final pulse.
    size_t bytes = ((total + 31) / 32) * sizeof(uint32_t);
    uint32_t *wave = calloc(1, bytes);
    if (!wave) return -ENOMEM;
    int at = 0;
    for (int i = 0; i < len; ++i) {
        int end = at + pattern[i];
        if (!(i & 1)) {
            for (; at < end; ++at) wave[at / 32] |= 1u << (at % 32);
        }
        at = end;
    }

    int fd = open("/dev/irtx", O_RDWR | O_CLOEXEC);
    int rc = 0;
    if (fd < 0 || ioctl(fd, _IOW('R', 0, unsigned int), &freq) < 0) {
        rc = -errno;
    } else {
        // The driver starts one transmission per write. Never resend a short write.
        ssize_t n = write(fd, wave, bytes);
        if (n < 0) rc = -errno;
        else if ((size_t)n != bytes) rc = -EIO;
    }
    if (fd >= 0) close(fd);
    free(wave);
    return rc;
}

static int close_ir(hw_device_t *device) {
    free(device);
    return 0;
}

static int open_ir(const hw_module_t *module, const char *id, hw_device_t **out) {
    if (!id || strcmp(id, CONSUMERIR_TRANSMITTER) || !out) return -EINVAL;
    consumerir_device_t *dev = calloc(1, sizeof(*dev));
    if (!dev) return -ENOMEM;
    dev->common.tag = HARDWARE_DEVICE_TAG;
    dev->common.version = HARDWARE_DEVICE_API_VERSION(1, 0);
    dev->common.module = (hw_module_t *)module;
    dev->common.close = close_ir;
    dev->transmit = transmit;
    dev->get_num_carrier_freqs = count_freqs;
    dev->get_carrier_freqs = get_freqs;
    *out = &dev->common;
    return 0;
}

static hw_module_methods_t methods = { .open = open_ir };
consumerir_module_t HAL_MODULE_INFO_SYM = {
    .common = {
        .tag = HARDWARE_MODULE_TAG,
        .module_api_version = CONSUMERIR_MODULE_API_VERSION_1_0,
        .hal_api_version = HARDWARE_HAL_API_VERSION,
        .id = CONSUMERIR_HARDWARE_MODULE_ID,
        .name = "X620 Consumer IR",
        .author = "X620 contributors",
        .methods = &methods,
    }
};
