# LeEco X620 HALs and compatibility libraries

Install this repository at `hardware/leeco` in the Android 11 [X620 build](https://github.com/xiexgxgxgxg/android_device_leeco-le_x620/tree/lineage-18.1). It supplies MediaTek HAL code and ABI bridges for the legacy graphics, camera, radio, WLAN and GNSS components used by the device and vendor trees.

The GNSS code currently handles session and NMEA reporting. Satellite acquisition and a hardware position fix still need open-sky verification. Work on SIM recognition and IMS registration continues in the device radio stack.

## X620 VoLTE bring-up

The X620 EUI image with build ID `HEXCNFN6003007118S` contains an IMCB that speaks IMS interface version `0x5a`, matching the phone's active `MOLY.LR11.W1539.MD.MP.V12.2.P1` modem. The archive's system image supplies the IMS daemons, MAL libraries and legacy IMS app. The archive also contains an installer that rewrites bootloader partitions, so the experiment extracts userspace files and keeps the installed modem.

On China Telecom, this IMS stack requests an IMS data connection from Android. The test established the connection on `ccmni4`, received two P-CSCF addresses and returned the assigned network to the IMS stack. The legacy data manager needs Android to expose the assigned IPv6 prefix through `net.ipv6.ccmni4.prefix`. The IMS stack processed the bearer indication after the prefix was supplied, but MAL subsequently exited and IMS registration remained unverified. The current modem continues to assign LTE capability to one SIM at a time.

Thanks to **graineeg** for maintaining the LineageOS 14.1 HAL tree, to **LeEco and MediaTek** for the hardware interfaces, and to **Verevka, DeckerSU, AdrianoMartins, divis1969, xen0n and SamarV-121**, credited by the original device project. The **Android Open Source Project, CyanogenMod and LineageOS contributors** provided the platform foundation. [Upstream hardware tree](https://github.com/graineeg/android_hardware_leeco-le_x620/tree/cm-14.1) · [Original device credits](https://github.com/graineeg/android_device_leeco-le_x620/tree/cm-14.1)
