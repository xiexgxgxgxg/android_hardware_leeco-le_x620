// SPDX-License-Identifier: Apache-2.0

import android.net.ConnectivityManager;
import android.net.IConnectivityManager;
import android.net.LinkProperties;
import android.net.LocalSocket;
import android.net.LocalSocketAddress;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.NetworkRequest;
import android.net.TelephonyNetworkSpecifier;
import android.os.Binder;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.Message;
import android.os.Messenger;
import android.os.Process;
import android.os.ServiceManager;
import android.os.SystemClock;
import android.os.SystemProperties;
import android.util.Log;

import com.android.internal.telephony.ISub;
import com.android.internal.telephony.ITelephony;

import java.io.DataInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.OutputStream;
import java.net.Inet6Address;
import java.net.NetworkInterface;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.Collections;

/** IMS bearer client for the EUI MAL socket on the LTE subscription. */
public final class ImsBearerTest {
    private static final int IMS_ENABLE = 900003;
    private static final int IMS_BEARER_REQUEST = 900008;
    private static final int IMS_BEARER_RESPONSE = 900009;
    private static final int IMS_RELEASE_REQUEST = 900011;
    private static final int IMS_RELEASE_RESPONSE = 900012;
    private static final int IMS_PUBLIC_IDENTITY = 900401;

    public static void main(String[] args) throws Exception {
        if (args.length != 1) {
            throw new IllegalArgumentException("Expected a single IMS client mode");
        }
        boolean initClient = ("--primary".equals(args[0]) && Process.myUid() == Process.SYSTEM_UID)
                || ("--radio-events".equals(args[0]) && Process.myUid() == Process.PHONE_UID);
        if (!initClient && !SystemProperties.getBoolean("ro.debuggable", false)) {
            throw new SecurityException("Expected the system or radio IMS service");
        }
        int slot = primarySlot();
        if ("--radio-events".equals(args[0])) {
            drainRadioEvents(slot);
            return;
        }
        int subscription = activeSubscription(slot);
        if (!"--primary".equals(args[0]) && !"--single".equals(args[0]) && Integer.parseInt(args[0]) != subscription) {
            throw new IllegalArgumentException("Subscription does not own LTE");
        }
        IConnectivityManager connectivity = IConnectivityManager.Stub.asInterface(
                ServiceManager.getService("connectivity"));
        HandlerThread callbacks = new HandlerThread("ImsBearerCallbacks");
        callbacks.start();
        try (LocalSocket socket = new LocalSocket()) {
            socket.connect(new LocalSocketAddress("volte_imsm", LocalSocketAddress.Namespace.RESERVED));
            send(socket.getOutputStream(), IMS_ENABLE, new byte[0]);
            enableModemIms(slot, false);
            if (slot == 1 || dualSim()) {
                // Let the normal event loop service any initial bearer request first.
                new Handler(callbacks.getLooper()).postDelayed(() -> {
                    try {
                        ITelephony phone = ITelephony.Stub.asInterface(ServiceManager.getService("phone"));
                        if (phone != null && !phone.isImsRegistered(subscription)
                                && phone.getCallState() == 0 && primarySlot() == slot
                                && hasLte(slot) && isOwner(slot, subscription)) {
                            enableModemIms(slot, true);
                        }
                    } catch (Exception e) {
                        Log.w("X620IMS", "IMS retry skipped " + e.getClass().getSimpleName());
                    }
                }, 16000);
            }
            handleEvents(new DataInputStream(socket.getInputStream()), socket.getOutputStream(),
                    connectivity, callbacks, subscription);
        } finally {
            callbacks.quitSafely();
        }
    }

    private static boolean dualSim() {
        return "LOADED,LOADED".equals(SystemProperties.get("gsm.sim.state"));
    }

    private static int primarySlot() throws IOException {
        String state = SystemProperties.get("gsm.sim.state");
        if ("LOADED,ABSENT".equals(state)) return 0;
        if ("ABSENT,LOADED".equals(state)) return 1;
        int slot = SystemProperties.getInt("persist.radio.simswitch", 1) - 1;
        if ("LOADED,LOADED".equals(state) && (slot == 0 || slot == 1)) return slot;
        throw new IOException("SIM selection in progress");
    }

    private static boolean hasLte(int slot) {
        String[] rats = SystemProperties.get("gsm.network.type").split(",", -1);
        return slot < rats.length && rats[slot].startsWith("LTE");
    }

    private static boolean isOwner(int slot, int subscription) throws Exception {
        ISub subs = ISub.Stub.asInterface(ServiceManager.getService("isub"));
        return subscription >= 0 && slot == primarySlot()
                && SystemProperties.getInt("persist.radio.simswitch", 1) == slot + 1
                && !SystemProperties.getBoolean("ril.mal.flag", false)
                && subs.getDefaultDataSubId() == subscription && subs.getSlotIndex(subscription) == slot;
    }

    private static int activeSubscription(int slot) throws Exception {
        ISub subs = ISub.Stub.asInterface(ServiceManager.getService("isub"));
        // A freshly inserted pair can have no default data subscription.
        // Wait for the user to choose one in Settings, including the case
        // where that tray already owns LTE and no radio switch is needed.
        boolean selected = false;
        while (true) {
            int id = subs.getDefaultDataSubId();
            if (isOwner(slot, id)) {
                if (dualSim() && !selected) {
                    if (subs.getDefaultVoiceSubId() != id) subs.setDefaultVoiceSubId(id);
                    if (subs.getDefaultSmsSubId() != id) subs.setDefaultSmsSubId(id);
                    selected = true;
                    Log.i("X620IMS", "Default voice and SMS follow tray " + (slot + 1));
                }
                if (hasLte(slot)) return id;
            }
            Thread.sleep(2000);
        }
    }

    // EUI only forwards dedicated bearer events to MAL while the legacy
    // framework socket has a reader. Android 11 handles requests through HIDL.
    // Run as radio, drain only, never submit requests or log the payload.
    private static void drainRadioEvents(int slot) throws IOException {
        try (LocalSocket socket = new LocalSocket()) {
            socket.connect(new LocalSocketAddress(slot == 0 ? "rild" : "rild2", LocalSocketAddress.Namespace.RESERVED));
            byte[] buffer = new byte[4096];
            while (socket.getInputStream().read(buffer) != -1) {
                // The RIL sends a separate copy directly to MAL.
            }
        }
    }

    private static void handleEvents(DataInputStream input, OutputStream output,
            IConnectivityManager connectivity, HandlerThread callbacks, int subscription)
            throws Exception {
        NetworkRequest request = null;
        String interfaceName = "";
        try {
            BearerState available = new BearerState();
            Handler handler = new Handler(callbacks.getLooper(),
                    message -> handleNetworkEvent(message, available));
            while (true) {
                int event = Integer.reverseBytes(input.readInt());
                int size = Integer.reverseBytes(input.readInt());
                if (size < 0 || size > 65536) {
                    throw new IOException("Invalid MAL frame length");
                }
                byte[] payload = new byte[size];
                input.readFully(payload);
                if (event == IMS_PUBLIC_IDENTITY) {
                    System.out.println("IMS stack received a public identity");
                }
                // MAL waits for this response before completing EIMS=0.
                // Release our network first and leave emergency PDNs alone.
                if (event == IMS_RELEASE_REQUEST && size == 4 && payload[3] == 0) {
                    if (request != null) {
                        connectivity.releaseNetworkRequest(request);
                        request = null;
                        available.update(null);
                    }
                    ByteBuffer ack = ByteBuffer.allocate(20);
                    ack.put(payload[0]).position(4);
                    ack.put(interfaceName.getBytes(StandardCharsets.US_ASCII));
                    send(output, IMS_RELEASE_RESPONSE, ack.array());
                    interfaceName = "";
                    Log.i("X620IMS", "Released IMS bearer");
                    continue;
                }
                // The four-byte event contains a transaction ID and a handover flag.
                if (event != IMS_BEARER_REQUEST || size != 4 || payload[2] != 0) {
                    continue;
                }
                if (request == null) {
                    NetworkRequest prototype = new NetworkRequest.Builder()
                            .addTransportType(NetworkCapabilities.TRANSPORT_CELLULAR)
                            .addCapability(NetworkCapabilities.NET_CAPABILITY_IMS)
                            .setNetworkSpecifier(new TelephonyNetworkSpecifier(subscription))
                            .build();
                    request = connectivity.requestNetwork(prototype.networkCapabilities,
                            new Messenger(handler), 35000, new Binder(),
                            ConnectivityManager.TYPE_NONE, "android");
                }
                Bearer bearer = available.await();
                interfaceName = bearer.interfaceName;
                waitForGlobalAddress(interfaceName);
                ByteBuffer response = ByteBuffer.allocate(24).order(ByteOrder.LITTLE_ENDIAN);
                response.put(payload[0]).position(4);
                response.putInt(bearer.network.getNetId()).put(
                        bearer.interfaceName.getBytes(StandardCharsets.US_ASCII));
                send(output, IMS_BEARER_RESPONSE, response.array());
                System.out.println("IMS bearer acknowledged on " + bearer.interfaceName);
            }
        } finally {
            if (request != null) {
                connectivity.releaseNetworkRequest(request);
            }
        }
    }

    private static boolean handleNetworkEvent(Message message, BearerState available) {
        Network network = message.getData().getParcelable("Network");
        LinkProperties link = message.getData().getParcelable("LinkProperties");
        if (message.what == ConnectivityManager.CALLBACK_LOST
                || message.what == ConnectivityManager.CALLBACK_UNAVAIL) {
            available.update(null);
        } else if ((message.what == ConnectivityManager.CALLBACK_AVAILABLE
                || message.what == ConnectivityManager.CALLBACK_IP_CHANGED)
                && network != null && link != null) {
            String iface = link.getInterfaceName();
            if (iface != null && iface.matches("ccmni[0-9]{1,4}")
                    && !link.getPcscfServers().isEmpty()) {
                available.update(new Bearer(network, iface));
            }
        }
        return true;
    }

    private static void waitForGlobalAddress(String iface) throws Exception {
        for (int attempt = 0; attempt < 25; attempt++) {
            NetworkInterface network = NetworkInterface.getByName(iface);
            if (network != null && Collections.list(network.getInetAddresses()).stream()
                    .anyMatch(address -> address instanceof Inet6Address
                            && !address.isLinkLocalAddress() && !address.isLoopbackAddress()
                            && !address.isAnyLocalAddress() && !address.isMulticastAddress())) {
                return;
            }
            Thread.sleep(400);
        }
        throw new IOException("IMS bearer has no global IPv6 address");
    }

    private static void enableModemIms(int slot, boolean retry) throws Exception {
        // ESIMMAP assigns the LTE protocol to the inserted physical SIM.
        // ATCI1 follows that protocol even when the SIM is in tray 2.
        if (slot != primarySlot() || SystemProperties.getInt("persist.radio.simswitch", 1) != slot + 1) {
            throw new IOException("LTE owner changed");
        }
        try (FileOutputStream at = new FileOutputStream("/dev/radio/atci1")) {
            // After ESIMMAP the modem can miss the first IMS enable indication.
            if (retry) {
                at.write("AT+EIMS=0\r".getBytes(StandardCharsets.US_ASCII));
                Thread.sleep(2000);
            }
            for (String command : new String[] {"AT+EIMS=1", "AT+EVADSREP=1",
                    "AT+EIMSVOLTE=1", "AT+EIMSVOICE=1", "AT+CIREG=2"}) {
                at.write((command + "\r").getBytes(StandardCharsets.US_ASCII));
                Thread.sleep(700);
            }
        }
    }

    private static void send(OutputStream output, int id, byte[] payload) throws IOException {
        ByteBuffer frame = ByteBuffer.allocate(8 + payload.length).order(ByteOrder.LITTLE_ENDIAN);
        frame.putInt(id).putInt(payload.length).put(payload);
        output.write(frame.array());
    }

    private static final class BearerState {
        private Bearer current;

        synchronized void update(Bearer bearer) {
            current = bearer;
            notifyAll();
        }

        synchronized Bearer await() throws IOException, InterruptedException {
            long deadline = SystemClock.elapsedRealtime() + 36000;
            while (current == null) {
                long remaining = deadline - SystemClock.elapsedRealtime();
                if (remaining <= 0) {
                    throw new IOException("IMS bearer unavailable");
                }
                wait(remaining);
            }
            return current;
        }
    }

    private static final class Bearer {
        final Network network;
        final String interfaceName;

        Bearer(Network network, String interfaceName) {
            this.network = network;
            this.interfaceName = interfaceName;
        }
    }
}
