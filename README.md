# LeEco X620 HALs and compatibility libraries

Install this repository at `hardware/leeco` in the Android 11 [X620 build](https://github.com/xiexgxgxgxg/android_device_leeco-le_x620/tree/lineage-18.1). It supplies MediaTek HAL code and ABI bridges for the legacy graphics, camera, radio, WLAN and GNSS components used by the device and vendor trees.

The GNSS code currently handles session and NMEA reporting. Satellite acquisition and a hardware position fix still need open-sky verification. Work on SIM recognition and IMS registration continues in the device radio stack.

## X620 VoLTE bring-up

The X620 EUI image with build ID `HEXCNFN6003007118S` contains an IMCB that speaks IMS interface version `0x5a`, matching the phone's active `MOLY.LR11.W1539.MD.MP.V12.2.P1` modem. The archive's system image supplies the IMS daemons, MAL libraries and legacy IMS app. The archive also contains an installer that rewrites bootloader partitions, so the experiment extracts userspace files and keeps the installed modem.

The China Telecom test established the IMS connection on `ccmni4`, received two P-CSCF addresses and returned the assigned network to the IMS stack. The legacy data manager needs the interface's assigned IPv6 prefix. The compatibility library implements the legacy `net.ipv6.ccmni*.prefix` lookup using the interface address and netmask.

Use the matching 32-bit `/system/lib/libmdfx.so` from the same EUI image (SHA-256 `7e399af7fd1a1181c671203120a7cb2d5dd51e337d002755a527955be62df81d`). The previous library caused MAL to crash as it dispatched the active IMS bearer. With the matching library, the carrier accepted SIP registration and the modem reported IMS registration with voice capability. A second run reached the same state using the compatibility library to read the IPv6 prefix automatically, while an external test client still held the IMS data connection. On that run, starting MAL and the IMS daemons early during boot let both SIMs load before the registration test.

In the single-SIM test with China Telecom in slot 1, the EUI RIL discarded mode 20 calls from the Android call list. The shim now preserves the modem's index and call state for the configured diagnostic number. The legacy RIL also needs an active framework socket reader to deliver dedicated bearer updates to MAL. Without those updates the media controller timed out after six seconds. The [diagnostic client](ril/x620_volte/diagnostics/) provides this reader and keeps the IMS network open.

After reboot the dialer reached ACTIVE on 10000 and stayed connected for 14 seconds until local hangup. A separate phone-to-phone test confirmed outgoing calls. After the latest shim update, 10000 stayed connected until local hangup and Android acknowledged an incoming SMS to the modem. Answering an incoming call, remote hangup, two-way SMS delivery and simultaneous IMS on two SIMs still need verification. The modem assigned LTE capability to one SIM at a time in the dual-SIM experiments.

## X620 audio routing

The 32-bit vendor audio adapter loads the original EUI module from the system partition. It accounts for the missing microphone enumeration callback and uses the legacy stream routing interface. On the test phone the speech driver selected the earpiece before voice started, followed both speakerphone toggles and returned to media playback after hangup.

Thanks to **graineeg** for maintaining the LineageOS 14.1 HAL tree, to **LeEco and MediaTek** for the hardware interfaces, and to **Verevka, DeckerSU, AdrianoMartins, divis1969, xen0n and SamarV-121**, credited by the original device project. The **Android Open Source Project, CyanogenMod and LineageOS contributors** provided the platform foundation. [Upstream hardware tree](https://github.com/graineeg/android_hardware_leeco-le_x620/tree/cm-14.1) · [Original device credits](https://github.com/graineeg/android_device_leeco-le_x620/tree/cm-14.1)

## X620 single-SIM capability switching

With one China Telecom SIM in tray 2 the modem switched the LTE capability
from tray 1 to tray 2. On the updated debug build, a reboot with tray 2
populated selected it for voice, data and SMS. The cellular interface
passed a network probe and an IMS call to 10000 stayed active until local
hangup. The [single-SIM test](ril/x620_volte/diagnostics/) uses the existing
EUI services and the device RIL shim. Verify the reverse tray change,
incoming calls and two-way SMS on hardware. Dual-SIM selection is pending.
