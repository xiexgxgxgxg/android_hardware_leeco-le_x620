# X620 IMS bearer test

This standalone diagnostic keeps the IMS bearer open on the phone while the
EUI MAL and VoLTE daemons are running. It requires the experimental EUI
components and RIL configuration described in the hardware README, Android
11 platform classes, and a debuggable build with root ADB. The modem control
port is for SIM slot 1. Pass the Android subscription ID for that slot.

Compile ImsBearerTest.java against Android 11's platform framework.jar, then
run D8 on the resulting classes to create a JAR containing classes.dex. Copy
the JAR to the phone and run it with app_process from the root shell.

    CLASSPATH=/data/local/tmp/ims-bearer-test.jar app_process /system/bin ImsBearerTest SUB_ID

When the carrier registers IMS, the client reports that the stack received a
public identity. Keep the client running while placing an outgoing call with
the phone dialer. The RIL test path requires the explicit test number in
debug.x620.ims_test_number. Stopping the client releases the IMS network
request.

## Repeating the slot 1 call test

The legacy RIL only distributes voice bearer updates to MAL while a radio
client is connected to the framework socket. Run a second instance of
ImsBearerTest with `--radio-events` as the radio UID before dialing. It reads
and discards the duplicate event stream and sends no commands.

On the experimental debug image, install the dex JAR as
`/system/framework/x620-ims-test.jar` and the optional init file as
`/system/etc/init/x620-ims-test.rc`. This assumes the EUI MAL and VoLTE
service definitions are installed. With only slot 1 loaded, init starts both
clients after boot and selects 10000 as the diagnostic number. The bearer
client resolves the current subscription ID from slot 1. Nothing dials
automatically. Remove the optional init file and reboot to disable this setup.

Check for a real ACTIVE call in Telecom, successful QCI 1 filter matching,
modem speech activation, and local hangup after more than six seconds.
Check the dialer's speaker button against the speech driver's output device
during the call. Device 1 is the receiver and device 2 is the loudspeaker.
