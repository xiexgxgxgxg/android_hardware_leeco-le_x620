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
