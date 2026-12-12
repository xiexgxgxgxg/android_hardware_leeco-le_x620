# LeEco X620 HALs and compatibility libraries

Install this repository at `hardware/leeco` in the Android 11 [X620 build](https://github.com/xiexgxgxgxg/android_device_leeco-le_x620/tree/lineage-18.1). It supplies MediaTek HAL code and ABI bridges for the legacy graphics, camera, radio, WLAN and GNSS components used by the device and vendor trees.

The GNSS code currently handles session and NMEA reporting. Satellite acquisition and a hardware position fix still need open-sky verification. Work on SIM recognition and IMS registration continues in the device radio stack.

## X620 VoLTE bring-up

The X620 EUI image with build ID `HEXCNFN6003007118S` contains an IMCB that speaks IMS interface version `0x5a`, matching the phone's active `MOLY.LR11.W1539.MD.MP.V12.2.P1` modem. The archive's system image supplies the IMS daemons, MAL libraries and legacy IMS app. The archive also contains an installer that rewrites bootloader partitions, so the experiment extracts userspace files and keeps the installed modem.

The China Telecom test established the IMS connection on `ccmni4`, received two P-CSCF addresses and returned the assigned network to the IMS stack. The legacy data manager needs the interface's assigned IPv6 prefix. The compatibility library implements the legacy `net.ipv6.ccmni*.prefix` lookup using the interface address and netmask.

Use the matching 32-bit `/system/lib/libmdfx.so` from the same EUI image (SHA-256 `7e399af7fd1a1181c671203120a7cb2d5dd51e337d002755a527955be62df81d`). The previous library caused MAL to crash as it dispatched the active IMS bearer. With the matching library, the carrier accepted SIP registration and the modem reported IMS registration with voice capability. A second run reached the same state using the compatibility library to read the IPv6 prefix automatically, while an external test client still held the IMS data connection. On that run, starting MAL and the IMS daemons early during boot let both SIMs load before the registration test.

An outgoing call to China Telecom's test number reached SIP `180 Ringing` and `200 OK` for INVITE, sent ACK, and completed the BYE exchange while the Android RIL stayed running. The shim retains the Android dial token and applies the EUI IMS call state only when the modem reports LTE voice registration for that slot. A debuggable build with the EUI IMS stack and an active IMS bearer can opt in for an explicit test number through `debug.x620.ims_test_number`. Audio and incoming calls still need verification through Android's regular IMS service. The modem configuration assigned LTE capability to one SIM at a time in tests with both cards installed.

Thanks to **graineeg** for maintaining the LineageOS 14.1 HAL tree, to **LeEco and MediaTek** for the hardware interfaces, and to **Verevka, DeckerSU, AdrianoMartins, divis1969, xen0n and SamarV-121**, credited by the original device project. The **Android Open Source Project, CyanogenMod and LineageOS contributors** provided the platform foundation. [Upstream hardware tree](https://github.com/graineeg/android_hardware_leeco-le_x620/tree/cm-14.1) · [Original device credits](https://github.com/graineeg/android_device_leeco-le_x620/tree/cm-14.1)
