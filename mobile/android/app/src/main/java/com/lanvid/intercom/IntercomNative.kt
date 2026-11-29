package com.lanvid.intercom

data class IsolatedGroup(
    val id: Int,
    val colorIdx: Int,
    val memberCount: Int,
    val speakingCount: Int,
    val name: String
)

data class DiscoveredDesk(
    val ip: String,
    val port: Int,
    val name: String,
    val role: String,
    val source: String
) {
    val key: String get() = "$ip:$port"
}

data class NativeSnapshot(
    val tallyState: Int = 0,
    val recTrigger: Boolean = false,
    val directorSpeaking: Boolean = false,
    val txPeakDbfs: Float = -120f,
    val rxPeakDbfs: Float = -120f,
    val nrReductionDb: Float = 0f,
    val txBytes: Long = 0L,
    val rxBytes: Long = 0L,
    val fecRecovered: Long = 0L,
    val plcConcealed: Long = 0L,
    val duplicatesDropped: Long = 0L,
    val bitrateKbps: Int = 16,
    val frameMs: Int = 20,
    val assignedLabel: String = "",
    val assignedGroupId: Int = 0,
    val allowGroupSwitch: Boolean = true,
    val groupPartyline: Boolean = true,
    val groups: List<IsolatedGroup> = emptyList()
)

object IntercomNative {
    init {
        System.loadLibrary("lanvid_intercom_jni")
    }

    external fun nativeConnect(
        ip: String,
        port: Int,
        cameraId: Int,
        label: String,
        bitrateKbps: Int,
        frameMs: Int,
        inbandFec: Boolean,
        dtx: Boolean,
        wifiRedundancy: Boolean
    ): Boolean

    external fun nativeDisconnect()
    external fun nativePoll()
    external fun nativeSetState(talkActive: Boolean, listenMuted: Boolean, rxGain: Float)
    external fun nativeSetAudioConfig(
        micGain: Float,
        nrEnabled: Boolean,
        nrIntensity: Float,
        speechClarity: Boolean,
        bitrateKbps: Int,
        frameMs: Int,
        inbandFec: Boolean,
        dtx: Boolean,
        wifiRedundancy: Boolean
    )

    external fun nativeTriggerChime()
    external fun nativeJoinGroup(groupId: Int)
    external fun nativeUpdateDeviceTelemetry(batteryPct: Int, tempC: Int)
    external fun nativePushMicPcm(samples: FloatArray, frames: Int)
    external fun nativePullRxPcm(outSamples: FloatArray, frames: Int): Int
    external fun nativeGetSnapshot(): String

    fun parseSnapshot(raw: String): NativeSnapshot {
        val sections = raw.split(';', limit = 2)
        val hdr = sections.getOrNull(0)?.split('|') ?: return NativeSnapshot()
        if (hdr.size < 17) return NativeSnapshot()

        val grpList = mutableListOf<IsolatedGroup>()
        val grpRaw = sections.getOrNull(1).orEmpty()
        if (grpRaw.isNotEmpty()) {
            for (entry in grpRaw.split('|')) {
                val p = entry.split('~', limit = 5)
                if (p.size == 5) {
                    val gid = p[0].toIntOrNull() ?: 0
                    if (gid > 0) {
                        grpList += IsolatedGroup(
                            id = gid,
                            colorIdx = p[1].toIntOrNull() ?: 0,
                            memberCount = p[2].toIntOrNull() ?: 0,
                            speakingCount = p[3].toIntOrNull() ?: 0,
                            name = p[4].ifEmpty { "Group $gid" }
                        )
                    }
                }
            }
        }

        return NativeSnapshot(
            tallyState = hdr[0].toIntOrNull() ?: 0,
            recTrigger = hdr[1] == "1",
            directorSpeaking = hdr[2] == "1",
            txPeakDbfs = hdr[3].toFloatOrNull() ?: -120f,
            rxPeakDbfs = hdr[4].toFloatOrNull() ?: -120f,
            nrReductionDb = hdr[5].toFloatOrNull() ?: 0f,
            txBytes = hdr[6].toLongOrNull() ?: 0L,
            rxBytes = hdr[7].toLongOrNull() ?: 0L,
            fecRecovered = hdr[8].toLongOrNull() ?: 0L,
            plcConcealed = hdr[9].toLongOrNull() ?: 0L,
            duplicatesDropped = hdr[10].toLongOrNull() ?: 0L,
            bitrateKbps = hdr[11].toIntOrNull() ?: 16,
            frameMs = hdr[12].toIntOrNull() ?: 20,
            assignedLabel = hdr[13],
            assignedGroupId = hdr[14].toIntOrNull() ?: 0,
            allowGroupSwitch = hdr[15] == "1",
            groupPartyline = hdr[16] == "1",
            groups = grpList
        )
    }
}
