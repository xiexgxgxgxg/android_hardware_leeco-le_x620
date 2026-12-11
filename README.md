# LeEco X620 HALs and compatibility libraries

Install this repository at `hardware/leeco` in the Android 11 [X620 build](https://github.com/xiexgxgxgxg/android_device_leeco-le_x620/tree/lineage-18.1). It supplies MediaTek HAL code and ABI bridges for the legacy graphics, camera, radio, WLAN and GNSS components used by the device and vendor trees.

The GNSS code currently handles session and NMEA reporting. Satellite acquisition and a hardware position fix still need open-sky verification. Work on SIM recognition and IMS registration continues in the device radio stack.

Thanks to **graineeg** for maintaining the LineageOS 14.1 HAL tree, to **LeEco and MediaTek** for the hardware interfaces, and to **Verevka, DeckerSU, AdrianoMartins, divis1969, xen0n and SamarV-121**, credited by the original device project. The **Android Open Source Project, CyanogenMod and LineageOS contributors** provided the platform foundation. [Upstream hardware tree](https://github.com/graineeg/android_hardware_leeco-le_x620/tree/cm-14.1) · [Original device credits](https://github.com/graineeg/android_device_leeco-le_x620/tree/cm-14.1)
