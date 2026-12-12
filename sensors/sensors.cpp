// SPDX-License-Identifier: Apache-2.0
#define LOG_TAG "X620Sensors"
#include <dlfcn.h>
#include <errno.h>
#include <hardware/sensors.h>
#include <log/log.h>
#include <vector>

namespace {
sensors_module_t* stock;
std::vector<sensor_t> sensors;

int open_device(const hw_module_t*, const char* name, hw_device_t** result) {
    static void* lib = dlopen("/system/lib64/hw/sensors.mt6797.so", RTLD_NOW);
    if (!lib) {
        ALOGE("Cannot load EUI sensors: %s", dlerror());
        return -ENODEV;
    }
    stock = static_cast<sensors_module_t*>(dlsym(lib, HAL_MODULE_INFO_SYM_AS_STR));
    if (!stock || !stock->get_sensors_list || !stock->common.methods) return -ENODEV;
    stock->common.dso = lib;
    int status = stock->common.methods->open(&stock->common, name, result);
    if (status) return status;
    auto* device = reinterpret_cast<sensors_poll_device_1_t*>(*result);
    if (!device || !device->batch || !device->flush || !device->poll || !device->activate) {
        if (device) device->common.close(*result);
        return -ENODEV;
    }
    // EUI implements batch and flush, but advertises 1.1 and omits
    // reporting modes. Keep the vendor poll context and adapt its metadata.
    device->common.version = SENSORS_DEVICE_API_VERSION_1_3;
    device->register_direct_channel = nullptr;
    device->config_direct_report = nullptr;
    return 0;
}

int list_sensors(sensors_module_t*, const sensor_t** result) {
    if (sensors.empty() && stock) {
        const sensor_t* entries = nullptr;
        int count = stock->get_sensors_list(stock, &entries);
        for (int i = 0; i < count; i++) {
            sensor_t sensor = entries[i];
            if (!sensor.name || !sensor.vendor || sensor.type <= 0) continue;
            if (!sensor.requiredPermission) sensor.requiredPermission = "";
            if (!sensor.stringType) sensor.stringType = "";
            if (sensor.type == SENSOR_TYPE_LIGHT) {
                sensor.stringType = SENSOR_STRING_TYPE_LIGHT;
                sensor.flags = SENSOR_FLAG_ON_CHANGE_MODE;
                sensor.minDelay = 0;
            } else if (sensor.type == SENSOR_TYPE_PROXIMITY) {
                sensor.stringType = SENSOR_STRING_TYPE_PROXIMITY;
                sensor.flags = SENSOR_FLAG_ON_CHANGE_MODE | SENSOR_FLAG_WAKE_UP;
                sensor.minDelay = 0;
            }
            if (sensor.maxDelay == 0 && sensor.minDelay > 0) sensor.maxDelay = 1000000;
            sensors.push_back(sensor);
        }
    }
    *result = sensors.data();
    return sensors.size();
}
hw_module_methods_t methods = {.open = open_device};
}  // namespace

extern "C" sensors_module_t HAL_MODULE_INFO_SYM = {
    .common = {
        .tag = HARDWARE_MODULE_TAG,
        .module_api_version = SENSORS_MODULE_API_VERSION_0_1,
        .hal_api_version = HARDWARE_HAL_API_VERSION,
        .id = SENSORS_HARDWARE_MODULE_ID,
        .name = "X620 EUI sensors",
        .author = "LeEco X620 maintainers",
        .methods = &methods,
    },
    .get_sensors_list = list_sensors,
};
