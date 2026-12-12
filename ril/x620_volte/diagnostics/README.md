# X620 IMS bearer test

This standalone diagnostic keeps the IMS bearer open on the phone while the
EUI MAL and VoLTE daemons are running. It requires the experimental EUI
components and RIL configuration described in the hardware README, Android
11 platform classes, and a debuggable build with root ADB.
Use `--primary` for the selected data SIM or pass its Android subscription ID.
With two SIMs, enable mobile data on the desired SIM in Settings first.
The client sets default voice and SMS to that SIM once per start.

Compile ImsBearerTest.java against Android 11's platform framework.jar, then
run D8 on the resulting classes to create a JAR containing classes.dex. Copy
the JAR to the phone and run it with app_process from the root shell.

    CLASSPATH=/data/local/tmp/ims-bearer-test.jar app_process /system/bin ImsBearerTest --primary

When the carrier registers IMS, the client reports that the stack received a
public identity. Keep the client running while placing an outgoing call with
the phone dialer. For an isolated outgoing test set `debug.x620.ims_voice` to 0
and specify one number in `debug.x620.ims_test_number`. Stopping the client releases the IMS network
request.

## Primary SIM call test

The legacy RIL only distributes voice bearer updates to MAL while a radio
client is connected to the framework socket. Run a second instance of
ImsBearerTest with `--radio-events` as the radio UID before dialing. It reads
and discards the duplicate event stream and sends no commands.

On the experimental debug image, install the dex JAR as
`/system/framework/x620-ims-test.jar` and the optional init file as
`/system/etc/init/x620-ims-test.rc`. This assumes the EUI MAL and VoLTE
service definitions are installed. After boot, init starts both clients when
one SIM is loaded and the other tray is empty, or both SIMs are loaded.
A modem capability change stops the clients and reopens MAL. The client
releases the previous IMS network and acknowledges normal bearer release
requests from MAL. The bearer client waits
for the default data subscription, LTE registration and the modem's
primary slot to agree. Android sockets follow the physical tray (rild or
rild2). The modem maps the primary LTE protocol to ATCI1 in either tray.
The shim translates Android 11's two network masks for the EUI radio.
The EUI radio reads ril.mal during the switch and init clears the busy
flag when MAL is reopened. The debug voice path requires
`debug.x620.ims_voice=1` and a matching LTE owner. Nothing dials
automatically. Remove the optional init file and reboot to disable this setup.

Check for a real ACTIVE call in Telecom, successful QCI 1 filter matching,
modem speech activation, and local hangup after more than six seconds.
Check the dialer's speaker button against the speech driver's output device
during the call. Device 1 is the receiver and device 2 is the loudspeaker.


## Ordinary voice calls

The experiment on the primary SIM routes 10000 and numeric destinations of 7 to 15
digits, optionally prefixed by +, over registered IMS. Short codes and
MMI strings stay on the existing path. Emergency calling is unverified.
The RIL shim handles the modem's incoming voice indication by allowing
ringing. The dialer still controls answer, decline and hangup.

Verify with another phone in each direction. Check caller ID, ringing,
answer, two-way audio, local and remote release, then make a second call.
When the modem reports a single incoming mode 20 call as waiting, the
shim presents it as ringing so the dialer can answer it. A second call
during a conversation keeps its waiting state. For LTE-only service,
the shim reports voice service when both LTE and IMS voice are registered.

## SMS

With IMS voice enabled and registered on the primary SIM, the shim
passes the SMSC and TPDU from an Android 3GPP IMS request to the EUI
send routine. The modem selects the bearer. Incoming text and status
report lengths are measured in hex digits, including the SMSC field.

After reboot, Android acknowledged an incoming message to the modem.
Check delivery in the messaging app and send a new plain SMS in each
direction. A modem acknowledgement alone does not verify app delivery.
