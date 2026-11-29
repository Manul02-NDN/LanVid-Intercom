package com.lanvid.intercom

import android.content.Context
import android.net.Uri
import android.net.nsd.NsdManager
import android.net.nsd.NsdServiceInfo
import android.net.wifi.WifiManager
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.launch
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.InetAddress
import java.util.concurrent.ConcurrentHashMap

class LanDeskDiscovery(
    private val context: Context,
    private val scope: CoroutineScope
) {
    private val _desks = MutableStateFlow<List<DiscoveredDesk>>(emptyList())
    val desks: StateFlow<List<DiscoveredDesk>> = _desks.asStateFlow()

    private val byKey = ConcurrentHashMap<String, DiscoveredDesk>()
    private var nsdManager: NsdManager? = null
    private var discoveryListener: NsdManager.DiscoveryListener? = null
    private var multicastLock: WifiManager.MulticastLock? = null

    fun start() {
        stop()
        startMdns()
        scanUdpBroadcast()
    }

    fun refresh() {
        scanUdpBroadcast()
    }

    fun stop() {
        try {
            discoveryListener?.let { nsdManager?.stopServiceDiscovery(it) }
        } catch (_: Throwable) {
        }
        discoveryListener = null
        try {
            if (multicastLock?.isHeld == true) multicastLock?.release()
        } catch (_: Throwable) {
        }
        multicastLock = null
    }

    private fun upsert(desk: DiscoveredDesk) {
        byKey[desk.key] = desk
        _desks.value = byKey.values.sortedWith(
            compareByDescending<DiscoveredDesk> { it.role == "intercom" }.thenBy { it.name.lowercase() }
        )
    }

    @Suppress("DEPRECATION")
    private fun startMdns() {
        try {
            val wifi = context.applicationContext.getSystemService(Context.WIFI_SERVICE) as? WifiManager
            multicastLock = wifi?.createMulticastLock("LanVidIntercomMdns")?.apply {
                setReferenceCounted(true)
                acquire()
            }
            val nsd = context.getSystemService(Context.NSD_SERVICE) as? NsdManager ?: return
            nsdManager = nsd
            val listener = object : NsdManager.DiscoveryListener {
                override fun onDiscoveryStarted(serviceType: String) {}
                override fun onServiceFound(serviceInfo: NsdServiceInfo) {
                    try {
                        nsd.resolveService(serviceInfo, object : NsdManager.ResolveListener {
                            override fun onResolveFailed(info: NsdServiceInfo, errorCode: Int) {}
                            override fun onServiceResolved(info: NsdServiceInfo) {
                                val ip = info.host?.hostAddress ?: return
                                val attrs = info.attributes
                                val role = attrs["role"]?.decodeToString()?.lowercase() ?: "intercom"
                                // Cameras (other phones) and audio-only nodes are not desks. Video studios
                                // (OBS, LanVid Monitor) carry intercom on their TALLY port, never on the
                                // advertised video port.
                                if (role == "camera" || role == "audio") return
                                fun attrPort(key: String) = attrs[key]?.decodeToString()?.toIntOrNull()?.takeIf { it in 1..65535 }
                                val iport = if (role == "intercom") {
                                    attrPort("iport") ?: attrPort("tport") ?: info.port.takeIf { it > 0 } ?: 5024
                                } else {
                                    attrPort("tport") ?: attrPort("tally") ?: 5022
                                }
                                upsert(
                                    DiscoveredDesk(
                                        ip = ip,
                                        port = iport,
                                        name = info.serviceName.ifEmpty { "LanVid Intercom" },
                                        role = role,
                                        source = "mDNS"
                                    )
                                )
                            }
                        })
                    } catch (_: Throwable) {
                    }
                }
                override fun onServiceLost(serviceInfo: NsdServiceInfo) {}
                override fun onDiscoveryStopped(serviceType: String) {}
                override fun onStartDiscoveryFailed(serviceType: String, errorCode: Int) {}
                override fun onStopDiscoveryFailed(serviceType: String, errorCode: Int) {}
            }
            discoveryListener = listener
            nsd.discoverServices("_lanvid._udp.", NsdManager.PROTOCOL_DNS_SD, listener)
        } catch (_: Throwable) {
        }
    }

    private fun scanUdpBroadcast() {
        scope.launch(Dispatchers.IO) {
            var sock: DatagramSocket? = null
            try {
                sock = DatagramSocket().apply {
                    broadcast = true
                    soTimeout = 120
                }
                val nonce = (System.nanoTime() and 0xFFFFFFFFL).toString()
                val probe = "LVDS_PRB|$nonce".toByteArray(Charsets.UTF_8)
                val bcast = InetAddress.getByName("255.255.255.255")
                for (p in intArrayOf(5025, 5023)) {
                    runCatching { sock.send(DatagramPacket(probe, probe.size, bcast, p)) }
                }

                val deadline = System.currentTimeMillis() + 600L
                val buf = ByteArray(512)
                while (System.currentTimeMillis() < deadline) {
                    val pkt = DatagramPacket(buf, buf.size)
                    try {
                        sock.receive(pkt)
                    } catch (_: Throwable) {
                        continue
                    }
                    val msg = String(pkt.data, 0, pkt.length, Charsets.UTF_8)
                    if (!msg.startsWith("LVDS_RSP|")) continue
                    val senderIp = pkt.address?.hostAddress ?: continue
                    val parts = msg.split('|')
                    if (parts.size < 5) continue
                    val mainPort = parts[1].toIntOrNull()?.takeIf { it > 0 } ?: continue
                    val name = parts[4].ifEmpty { "LanVid Intercom" }
                    var role = "video"
                    var tallyPort = 5022
                    for (extra in parts.drop(5)) {
                        when {
                            extra.startsWith("ROLE=") -> role = extra.substring(5).lowercase()
                            extra.startsWith("TPORT=") -> extra.substring(6).toIntOrNull()?.takeIf { it > 0 }?.let { tallyPort = it }
                        }
                    }
                    if (role == "audio") continue
                    val connectPort = if (role == "intercom") mainPort else tallyPort
                    upsert(DiscoveredDesk(ip = senderIp, port = connectPort, name = name, role = role, source = "LAN"))
                }
            } catch (_: Throwable) {
            } finally {
                runCatching { sock?.close() }
            }
        }
    }

    companion object {
        fun parseQrUri(raw: String): Triple<String, Int, String?>? {
            val trimmed = raw.trim()
            if (trimmed.lowercase().startsWith("lanvid://")) {
                val uri = Uri.parse(trimmed)
                val ip = uri.getQueryParameter("ihost")
                    ?: uri.getQueryParameter("host")
                    ?: uri.getQueryParameter("ip")
                    ?: uri.host?.takeIf { it.lowercase() != "connect" && it.lowercase() != "intercom" }
                    ?: ""
                val port = uri.getQueryParameter("iport")?.toIntOrNull()
                    ?: uri.getQueryParameter("tport")?.toIntOrNull()
                    ?: uri.getQueryParameter("port")?.toIntOrNull()
                    ?: uri.port.takeIf { it > 0 } ?: 5024
                val name = uri.getQueryParameter("name")
                if (ip.isNotEmpty()) return Triple(ip, port, name)
            }
            val parts = trimmed.split(':')
            if (parts.isNotEmpty() && parts[0].isNotEmpty()) {
                val port = parts.getOrNull(1)?.toIntOrNull() ?: 5024
                return Triple(parts[0], port, null)
            }
            return null
        }
    }
}
