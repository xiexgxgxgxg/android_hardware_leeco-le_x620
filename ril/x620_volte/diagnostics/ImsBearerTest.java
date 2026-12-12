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
import android.os.ServiceManager;
import android.os.SystemClock;
import android.os.SystemProperties;
import android.telephony.SubscriptionInfo;

import com.android.internal.telephony.ISub;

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

/** On-device diagnostic client for the EUI MAL socket on the LTE subscription. */
public final class ImsBearerTest {
    private static final int IMS_ENABLE = 900003;
    private static final int IMS_BEARER_REQUEST = 900008;
    private static final int IMS_BEARER_RESPONSE = 900009;
    private static final int IMS_PUBLIC_IDENTITY = 900401;

    public static void main(String[] args) throws Exception {
        if (args.length != 1 || !SystemProperties.getBoolean("ro.debuggable", false)) {
            throw new IllegalArgumentException("Expected the LTE subscription ID on a debug build");
        }
        if ("--radio-events".equals(args[0])) {
            drainRadioEvents();
            return;
        }
        int subscription = "--slot1".equals(args[0])
                ? firstSubscription() : Integer.parseInt(args[0]);
        IConnectivityManager connectivity = IConnectivityManager.Stub.asInterface(
                ServiceManager.getService("connectivity"));
        HandlerThread callbacks = new HandlerThread("ImsBearerCallbacks");
        callbacks.start();
        try (LocalSocket socket = new LocalSocket()) {
            socket.connect(new LocalSocketAddress("volte_imsm", LocalSocketAddress.Namespace.RESERVED));
            send(socket.getOutputStream(), IMS_ENABLE, new byte[0]);
            enableModemIms();
            handleEvents(new DataInputStream(socket.getInputStream()), socket.getOutputStream(),
                    connectivity, callbacks, subscription);
        } finally {
            callbacks.quitSafely();
        }
    }

    private static int firstSubscription() throws Exception {
        ISub subscriptions = ISub.Stub.asInterface(ServiceManager.getService("isub"));
        for (int attempt = 0; attempt < 45; attempt++) {
            SubscriptionInfo info = subscriptions.getActiveSubscriptionInfoForSimSlotIndex(
                    0, "android", null);
            if (info != null && SystemProperties.get("gsm.network.type").startsWith("LTE")) {
                return info.getSubscriptionId();
            }
            Thread.sleep(1000);
        }
        throw new IOException("No active LTE subscription in slot 1");
    }

    // EUI only forwards dedicated bearer events to MAL while the legacy
    // framework socket has a reader. Android 11 handles requests through HIDL.
    // Run as radio, drain only, never submit requests or log the payload.
    private static void drainRadioEvents() throws IOException {
        try (LocalSocket socket = new LocalSocket()) {
            socket.connect(new LocalSocketAddress("rild", LocalSocketAddress.Namespace.RESERVED));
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
                waitForGlobalAddress(bearer.interfaceName);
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

    private static void enableModemIms() throws Exception {
        try (FileOutputStream at = new FileOutputStream("/dev/radio/atci1")) {
            for (String command : new String[] {"AT+EIMS=1", "AT+EVADSREP=1",
                    "AT+EIMSVOLTE=1", "AT+EIMSVOICE=1", "AT+CIREG=2"}) {
                at.write((command + "\r").getBytes(StandardCharsets.US_ASCII));
                Thread.sleep(500);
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
