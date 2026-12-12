// SPDX-License-Identifier: Apache-2.0
#define LOG_TAG "X620Audio"
#include <dlfcn.h>
#include <errno.h>
#include <hardware/audio.h>
#include <log/log.h>
#include <stddef.h>
#include <string.h>

namespace {
using Device = audio_hw_device_t;

// EUI predates get_microphones. Its private data immediately follows the
// old table, so never shift entries in place or pass our copy as 'this'.
struct Adapter {
    Device api;
    Device calls;
    Device* original;
};

template <auto Field, typename Signature> struct Forward;

template <auto Field, typename Result, typename Self, typename... Args>
struct Forward<Field, Result (*)(Self*, Args...)> {
    static Result call(Self* self, Args... args) {
        auto* adapter = reinterpret_cast<const Adapter*>(self);
        return (adapter->calls.*Field)(adapter->original, args...);
    }
};

int close_device(hw_device_t* device) {
    auto* adapter = reinterpret_cast<Adapter*>(device);
    auto* original = &adapter->original->common;
    int result = original->close(original);
    delete adapter;
    return result;
}

int open_device(const hw_module_t* module, const char* name, hw_device_t** result) {
    static void* handle = dlopen("/system/lib/hw/audio.primary.mt6797.so", RTLD_NOW);
    if (!handle) {
        ALOGE("Cannot load EUI audio HAL: %s", dlerror());
        return -ENODEV;
    }
    auto* stock = static_cast<hw_module_t*>(dlsym(handle, HAL_MODULE_INFO_SYM_AS_STR));
    if (!stock || !stock->methods || !stock->methods->open) return -ENODEV;
    stock->dso = handle;
    hw_device_t* device = nullptr;
    int status = stock->methods->open(stock, name, &device);
    if (status != 0 || device == nullptr) return status ? status : -ENODEV;

    auto* adapter = new Adapter{};
    adapter->original = reinterpret_cast<Device*>(device);
    auto& calls = adapter->calls;
    constexpr size_t prefix = offsetof(Device, get_microphones);
    constexpr size_t suffix = offsetof(Device, create_audio_patch) - offsetof(Device, dump);
    memcpy(&calls, device, prefix);
    memcpy(&calls.dump, reinterpret_cast<const char*>(device) + prefix, suffix);
    auto& api = adapter->api;
    api.common = *device;
    // EUI rejects Android 11 audio patches. Use stream routing parameters.
    api.common.version = AUDIO_DEVICE_API_VERSION_2_0;
    api.common.module = const_cast<hw_module_t*>(module);
    api.common.close = close_device;
#define DELEGATE(field) \
    if (calls.field) api.field = Forward<&Device::field, decltype(Device::field)>::call
    DELEGATE(get_supported_devices);
    DELEGATE(init_check);
    DELEGATE(set_voice_volume);
    DELEGATE(set_master_volume);
    DELEGATE(get_master_volume);
    DELEGATE(set_mode);
    DELEGATE(set_mic_mute);
    DELEGATE(get_mic_mute);
    DELEGATE(set_parameters);
    DELEGATE(get_parameters);
    DELEGATE(get_input_buffer_size);
    DELEGATE(open_output_stream);
    DELEGATE(close_output_stream);
    DELEGATE(open_input_stream);
    DELEGATE(close_input_stream);
    DELEGATE(dump);
    DELEGATE(set_master_mute);
    DELEGATE(get_master_mute);
#undef DELEGATE
    ALOGI("Adapted EUI audio device version %#x", api.common.version);
    *result = &api.common;
    return 0;
}

hw_module_methods_t methods = {.open = open_device};
}  // namespace

extern "C" audio_module HAL_MODULE_INFO_SYM = {
    .common = {
        .tag = HARDWARE_MODULE_TAG,
        .module_api_version = AUDIO_MODULE_API_VERSION_0_1,
        .hal_api_version = HARDWARE_HAL_API_VERSION,
        .id = AUDIO_HARDWARE_MODULE_ID,
        .name = "X620 EUI audio adapter",
        .author = "LeEco X620 maintainers",
        .methods = &methods,
    },
};
