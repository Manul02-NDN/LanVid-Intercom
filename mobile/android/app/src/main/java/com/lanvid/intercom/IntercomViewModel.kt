package com.lanvid.intercom

import android.app.Application
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.os.BatteryManager
import android.os.Build
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.update
import kotlinx.coroutines.isActive
import kotlinx.coroutines.launch
import java.util.concurrent.atomic.AtomicBoolean
import kotlin.random.Random

data class IntercomUiState(
    val isConnected: Boolean = false,
    val connectedIp: String = "",
    val connectedPort: Int = 5024,
    val connectedDeskName: String = "LanVid Intercom",
    val stationLabel: String = Build.MODEL ?: "Android OP",
    val assignedLabel: String = "",
    val tallyState: Int = 0,
    val recTrigger: Boolean = false,
    val directorSpeaking: Boolean = false,
    val pttHeld: Boolean = false,
    val latchActive: Boolean = false,
    val micMuted: Boolean = false,
    val listenMuted: Boolean = false,
    val chimeActive: Boolean = false,
    val speakerOut: Boolean = true,
    val txPeakDbfs: Float = -120f,
    val rxPeakDbfs: Float = -120f,
    val nrEnabled: Boolean = true,
    val nrIntensity: Float = 0.30f,
    val nrReductionDb: Float = 0f,
    val micGain: Float = 1.0f,
    val rxVolume: Float = 1.0f,
    val bitrateKbps: Int = 16,
    val frameMs: Int = 20,
    val inbandFec: Boolean = true,
    val dtxEnabled: Boolean = false,
    val speechClarity: Boolean = true,
    val wifiRedundancy: Boolean = true,
    val assignedGroupId: Int = 0,
    val allowGroupSwitch: Boolean = true,
    val groupPartyline: Boolean = true,
    val groups: List<IsolatedGroup> = emptyList(),
    val txKbps: Double = 0.0,
    val rxKbps: Double = 0.0,
    val fecRecovered: Long = 0L,
    val plcConcealed: Long = 0L,
    val darkTheme: Boolean = true,
    val langUk: Boolean = true,
    val toast: String? = null
) {
    val isTransmitting: Boolean get() = !micMuted && (pttHeld || latchActive || chimeActive)
    val activeGroup: IsolatedGroup? get() = groups.firstOrNull { it.id == assignedGroupId }
}

class IntercomViewModel(app: Application) : AndroidViewModel(app) {
    private val prefs = app.getSharedPreferences("lanvid_intercom_prefs", Context.MODE_PRIVATE)
    private val _ui = MutableStateFlow(loadInitialState())
    val ui: StateFlow<IntercomUiState> = _ui.asStateFlow()

    val discovery = LanDeskDiscovery(app, viewModelScope)
    private val audioEngine = MobileAudioEngine(app)
    private val pollRunning = AtomicBoolean(false)
    private var pollThread: Thread? = null
    private var prevTxBytes = 0L
    private var prevRxBytes = 0L
    private var prevRateMs = System.currentTimeMillis()

    init {
        discovery.start()
        viewModelScope.launch(Dispatchers.Default) {
            while (isActive) {
                delay(200L)
                if (_ui.value.isConnected) refreshTelemetry()
            }
        }
    }

    private fun loadInitialState(): IntercomUiState {
        return IntercomUiState(
            connectedIp = prefs.getString("last_ip", "") ?: "",
            connectedPort = prefs.getInt("last_port", 5024),
            connectedDeskName = prefs.getString("last_desk", "LanVid Intercom") ?: "LanVid Intercom",
            stationLabel = prefs.getString("station_label", Build.MODEL ?: "Android OP") ?: "Android OP",
            nrEnabled = prefs.getBoolean("nr_enabled", true),
            nrIntensity = prefs.getFloat("nr_intensity", 0.30f),
            micGain = prefs.getFloat("mic_gain", 1.0f),
            rxVolume = prefs.getFloat("rx_volume", 1.0f),
            speakerOut = prefs.getBoolean("speaker_out", true),
            bitrateKbps = prefs.getInt("bitrate_kbps", 16),
            frameMs = prefs.getInt("frame_ms", 20),
            inbandFec = prefs.getBoolean("inband_fec", true),
            dtxEnabled = prefs.getBoolean("dtx_enabled_v2", false),
            speechClarity = prefs.getBoolean("speech_clarity", true),
            wifiRedundancy = prefs.getBoolean("wifi_red", true),
            darkTheme = prefs.getBoolean("dark_theme", true),
            langUk = prefs.getBoolean("lang_uk", true)
        )
    }

    private var fgsStarted = false

    fun connect(ip: String, port: Int, deskName: String? = null) {
        val cleanIp = ip.trim()
        if (cleanIp.isEmpty()) return
        val usePort = if (port in 1..65535) port else 5024
        disconnect()

        val s = _ui.value
        val cid = Random.nextInt(100_000, 999_999)
        val ok = IntercomNative.nativeConnect(
            ip = cleanIp,
            port = usePort,
            cameraId = cid,
            label = s.stationLabel.ifBlank { "Android OP" },
            bitrateKbps = s.bitrateKbps,
            frameMs = s.frameMs,
            inbandFec = s.inbandFec,
            dtx = s.dtxEnabled,
            wifiRedundancy = s.wifiRedundancy
        )
        if (!ok) {
            showToast(if (s.langUk) "Помилка підключення до $cleanIp:$usePort" else "Failed to connect to $cleanIp:$usePort")
            return
        }

        val name = deskName?.takeIf { it.isNotBlank() } ?: "LanVid Intercom"
        prefs.edit()
            .putString("last_ip", cleanIp)
            .putInt("last_port", usePort)
            .putString("last_desk", name)
            .apply()

        _ui.update {
            it.copy(
                isConnected = true,
                connectedIp = cleanIp,
                connectedPort = usePort,
                connectedDeskName = name,
                assignedLabel = it.stationLabel
            )
        }
        pushAudioConfigToNative()
        syncStateToNative()
        audioEngine.setSpeakerOutput(_ui.value.speakerOut)
        audioEngine.start()
        startPollThread()
        fgsStarted = runCatching { IntercomForegroundService.start(getApplication(), name) }.isSuccess
        showToast(if (s.langUk) "Підключено до $name" else "Connected to $name")
    }

    fun disconnect() {
        pollRunning.set(false)
        runCatching { pollThread?.join(300) }
        pollThread = null
        audioEngine.stop()
        IntercomNative.nativeDisconnect()
        if (fgsStarted) {
            fgsStarted = false
            runCatching { IntercomForegroundService.stop(getApplication()) }
        }
        _ui.update {
            it.copy(
                isConnected = false,
                pttHeld = false,
                latchActive = false,
                directorSpeaking = false,
                tallyState = 0,
                recTrigger = false,
                txPeakDbfs = -120f,
                rxPeakDbfs = -120f
            )
        }
    }

    fun setPtt(held: Boolean) {
        if (_ui.value.pttHeld == held) return
        _ui.update { it.copy(pttHeld = held) }
        syncStateToNative()
    }

    fun toggleLatch() {
        _ui.update { it.copy(latchActive = !it.latchActive) }
        syncStateToNative()
    }

    fun toggleMicMute() {
        _ui.update { it.copy(micMuted = !it.micMuted) }
        syncStateToNative()
    }

    fun toggleListenMute() {
        _ui.update { it.copy(listenMuted = !it.listenMuted) }
        syncStateToNative()
    }

    fun toggleSpeakerOut() {
        val next = !_ui.value.speakerOut
        prefs.edit().putBoolean("speaker_out", next).apply()
        _ui.update { it.copy(speakerOut = next) }
        audioEngine.setSpeakerOutput(next)
    }

    fun triggerChime() {
        IntercomNative.nativeTriggerChime()
        _ui.update { it.copy(chimeActive = true) }
        showToast(if (_ui.value.langUk) "Сигнал виклику надіслано" else "Call chime sent")
        viewModelScope.launch {
            delay(280L)
            _ui.update { it.copy(chimeActive = false) }
            syncStateToNative()
        }
    }

    fun joinGroup(groupId: Int) {
        if (!_ui.value.allowGroupSwitch) {
            showToast(if (_ui.value.langUk) "Групу призначає режисер" else "Group assigned by Director")
            return
        }
        IntercomNative.nativeJoinGroup(groupId)
        _ui.update { it.copy(assignedGroupId = groupId) }
    }

    fun updateNr(enabled: Boolean, intensity: Float) {
        val clamped = intensity.coerceIn(0f, 1f)
        prefs.edit().putBoolean("nr_enabled", enabled).putFloat("nr_intensity", clamped).apply()
        _ui.update { it.copy(nrEnabled = enabled, nrIntensity = clamped) }
        pushAudioConfigToNative()
    }

    fun updateSettings(
        stationLabel: String = _ui.value.stationLabel,
        micGain: Float = _ui.value.micGain,
        rxVolume: Float = _ui.value.rxVolume,
        bitrateKbps: Int = _ui.value.bitrateKbps,
        frameMs: Int = _ui.value.frameMs,
        inbandFec: Boolean = _ui.value.inbandFec,
        dtxEnabled: Boolean = _ui.value.dtxEnabled,
        speechClarity: Boolean = _ui.value.speechClarity,
        wifiRedundancy: Boolean = _ui.value.wifiRedundancy,
        darkTheme: Boolean = _ui.value.darkTheme,
        langUk: Boolean = _ui.value.langUk
    ) {
        prefs.edit()
            .putString("station_label", stationLabel)
            .putFloat("mic_gain", micGain)
            .putFloat("rx_volume", rxVolume)
            .putInt("bitrate_kbps", bitrateKbps)
            .putInt("frame_ms", frameMs)
            .putBoolean("inband_fec", inbandFec)
            .putBoolean("dtx_enabled_v2", dtxEnabled)
            .putBoolean("speech_clarity", speechClarity)
            .putBoolean("wifi_red", wifiRedundancy)
            .putBoolean("dark_theme", darkTheme)
            .putBoolean("lang_uk", langUk)
            .apply()
        _ui.update {
            it.copy(
                stationLabel = stationLabel,
                micGain = micGain,
                rxVolume = rxVolume,
                bitrateKbps = bitrateKbps,
                frameMs = frameMs,
                inbandFec = inbandFec,
                dtxEnabled = dtxEnabled,
                speechClarity = speechClarity,
                wifiRedundancy = wifiRedundancy,
                darkTheme = darkTheme,
                langUk = langUk
            )
        }
        pushAudioConfigToNative()
        syncStateToNative()
    }

    private fun pushAudioConfigToNative() {
        val s = _ui.value
        IntercomNative.nativeSetAudioConfig(
            micGain = s.micGain,
            nrEnabled = s.nrEnabled,
            nrIntensity = s.nrIntensity,
            speechClarity = s.speechClarity,
            bitrateKbps = s.bitrateKbps,
            frameMs = s.frameMs,
            inbandFec = s.inbandFec,
            dtx = s.dtxEnabled,
            wifiRedundancy = s.wifiRedundancy
        )
    }

    private fun syncStateToNative() {
        val s = _ui.value
        IntercomNative.nativeSetState(
            talkActive = s.isTransmitting,
            listenMuted = s.listenMuted,
            rxGain = s.rxVolume
        )
    }

    private fun startPollThread() {
        pollRunning.set(true)
        prevTxBytes = 0L
        prevRxBytes = 0L
        prevRateMs = System.currentTimeMillis()
        pollThread = Thread({
            while (pollRunning.get()) {
                IntercomNative.nativePoll()
                try {
                    Thread.sleep(5)
                } catch (_: InterruptedException) {
                    break
                }
            }
        }, "lvi-udp-poll").apply { start() }
    }

    private fun refreshTelemetry() {
        val ctx: Context = getApplication()
        val battIntent = ctx.registerReceiver(null, IntentFilter(Intent.ACTION_BATTERY_CHANGED))
        val level = battIntent?.getIntExtra(BatteryManager.EXTRA_LEVEL, 100) ?: 100
        val scale = battIntent?.getIntExtra(BatteryManager.EXTRA_SCALE, 100) ?: 100
        val pct = ((level * 100) / scale.coerceAtLeast(1)).coerceIn(0, 100)
        val tempTenths = battIntent?.getIntExtra(BatteryManager.EXTRA_TEMPERATURE, 310) ?: 310
        IntercomNative.nativeUpdateDeviceTelemetry(pct, (tempTenths / 10).coerceIn(-10, 80))

        val snap = IntercomNative.parseSnapshot(IntercomNative.nativeGetSnapshot())
        val now = System.currentTimeMillis()
        val dtSec = ((now - prevRateMs).coerceAtLeast(50L)) / 1000.0
        val dtx = (snap.txBytes - prevTxBytes).coerceAtLeast(0L)
        val drx = (snap.rxBytes - prevRxBytes).coerceAtLeast(0L)
        prevTxBytes = snap.txBytes
        prevRxBytes = snap.rxBytes
        prevRateMs = now

        _ui.update {
            it.copy(
                tallyState = snap.tallyState,
                recTrigger = snap.recTrigger,
                directorSpeaking = snap.directorSpeaking,
                txPeakDbfs = snap.txPeakDbfs,
                rxPeakDbfs = snap.rxPeakDbfs,
                nrReductionDb = snap.nrReductionDb,
                assignedLabel = snap.assignedLabel.ifEmpty { it.stationLabel },
                assignedGroupId = snap.assignedGroupId,
                allowGroupSwitch = snap.allowGroupSwitch,
                groupPartyline = snap.groupPartyline,
                groups = snap.groups,
                txKbps = (dtx * 8.0) / (dtSec * 1000.0),
                rxKbps = (drx * 8.0) / (dtSec * 1000.0),
                fecRecovered = snap.fecRecovered,
                plcConcealed = snap.plcConcealed
            )
        }
    }

    fun showToast(msg: String) {
        _ui.update { it.copy(toast = msg) }
        viewModelScope.launch {
            delay(2400L)
            _ui.update { if (it.toast == msg) it.copy(toast = null) else it }
        }
    }

    override fun onCleared() {
        discovery.stop()
        disconnect()
        super.onCleared()
    }
}
