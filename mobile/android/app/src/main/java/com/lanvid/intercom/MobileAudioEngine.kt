package com.lanvid.intercom

import android.annotation.SuppressLint
import android.content.Context
import android.media.AudioAttributes
import android.media.AudioDeviceInfo
import android.media.AudioFormat
import android.media.AudioManager
import android.media.AudioRecord
import android.media.AudioTrack
import android.media.MediaRecorder
import android.media.audiofx.AcousticEchoCanceler
import android.os.Build
import android.os.Process
import java.util.concurrent.atomic.AtomicBoolean

/**
 * Low-latency 48 kHz mono Float32 full-duplex Android audio engine:
 * - AudioRecord with VOICE_COMMUNICATION + hardware AcousticEchoCanceler (AEC).
 * - AudioTrack with PERFORMANCE_MODE_LOW_LATENCY + USAGE_VOICE_COMMUNICATION.
 * - Automatic headset/Bluetooth preference or loudspeaker/earpiece toggle.
 */
class MobileAudioEngine(private val context: Context) {
    private val running = AtomicBoolean(false)
    private var txThread: Thread? = null
    private var rxThread: Thread? = null
    private var aec: AcousticEchoCanceler? = null
    private var speakerOut = true

    fun setSpeakerOutput(useSpeaker: Boolean) {
        speakerOut = useSpeaker
        applyAudioRoute()
    }

    @Suppress("DEPRECATION")
    private fun applyAudioRoute() {
        val am = context.getSystemService(Context.AUDIO_SERVICE) as? AudioManager ?: return
        am.mode = AudioManager.MODE_IN_COMMUNICATION
        val outputs = am.getDevices(AudioManager.GET_DEVICES_OUTPUTS)
        val hasExternal = outputs.any {
            it.type == AudioDeviceInfo.TYPE_WIRED_HEADSET ||
                it.type == AudioDeviceInfo.TYPE_WIRED_HEADPHONES ||
                it.type == AudioDeviceInfo.TYPE_USB_HEADSET ||
                it.type == AudioDeviceInfo.TYPE_BLUETOOTH_SCO ||
                it.type == AudioDeviceInfo.TYPE_BLUETOOTH_A2DP ||
                (Build.VERSION.SDK_INT >= 31 && it.type == AudioDeviceInfo.TYPE_BLE_HEADSET)
        }
        if (Build.VERSION.SDK_INT >= 31) {
            if (hasExternal) {
                val pref = am.availableCommunicationDevices.firstOrNull {
                    it.type == AudioDeviceInfo.TYPE_WIRED_HEADSET ||
                        it.type == AudioDeviceInfo.TYPE_USB_HEADSET ||
                        it.type == AudioDeviceInfo.TYPE_BLUETOOTH_SCO ||
                        it.type == AudioDeviceInfo.TYPE_BLE_HEADSET
                }
                if (pref != null) am.setCommunicationDevice(pref) else am.clearCommunicationDevice()
            } else {
                val targetType = if (speakerOut) AudioDeviceInfo.TYPE_BUILTIN_SPEAKER
                else AudioDeviceInfo.TYPE_BUILTIN_EARPIECE
                val dev = am.availableCommunicationDevices.firstOrNull { it.type == targetType }
                if (dev != null) am.setCommunicationDevice(dev)
            }
        } else {
            am.isSpeakerphoneOn = !hasExternal && speakerOut
        }
    }

    @SuppressLint("MissingPermission")
    fun start() {
        if (!running.compareAndSet(false, true)) return
        applyAudioRoute()

        val sampleRate = 48000
        val chunkFrames = 480 // 10 ms @ 48 kHz mono

        txThread = Thread({
            Process.setThreadPriority(Process.THREAD_PRIORITY_URGENT_AUDIO)
            val minRec = AudioRecord.getMinBufferSize(
                sampleRate, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_FLOAT
            ).coerceAtLeast(chunkFrames * 4 * 2)
            val rec = try {
                AudioRecord.Builder()
                    .setAudioSource(MediaRecorder.AudioSource.VOICE_COMMUNICATION)
                    .setAudioFormat(
                        AudioFormat.Builder()
                            .setEncoding(AudioFormat.ENCODING_PCM_FLOAT)
                            .setSampleRate(sampleRate)
                            .setChannelMask(AudioFormat.CHANNEL_IN_MONO)
                            .build()
                    )
                    .setBufferSizeInBytes(minRec)
                    .build()
            } catch (_: Throwable) {
                null
            } ?: return@Thread

            try {
                if (AcousticEchoCanceler.isAvailable()) {
                    aec = AcousticEchoCanceler.create(rec.audioSessionId)?.apply { enabled = true }
                }
                rec.startRecording()
                val buf = FloatArray(chunkFrames)
                while (running.get()) {
                    val got = rec.read(buf, 0, chunkFrames, AudioRecord.READ_BLOCKING)
                    if (got > 0) {
                        IntercomNative.nativePushMicPcm(buf, got)
                    }
                }
            } catch (_: Throwable) {
            } finally {
                runCatching { aec?.release() }
                aec = null
                runCatching { rec.stop() }
                runCatching { rec.release() }
            }
        }, "lvi-mic-tx").apply { start() }

        rxThread = Thread({
            Process.setThreadPriority(Process.THREAD_PRIORITY_URGENT_AUDIO)
            val minPlay = AudioTrack.getMinBufferSize(
                sampleRate, AudioFormat.CHANNEL_OUT_MONO, AudioFormat.ENCODING_PCM_FLOAT
            ).coerceAtLeast(chunkFrames * 4 * 2)
            val track = try {
                AudioTrack.Builder()
                    .setAudioAttributes(
                        AudioAttributes.Builder()
                            .setUsage(AudioAttributes.USAGE_VOICE_COMMUNICATION)
                            .setContentType(AudioAttributes.CONTENT_TYPE_SPEECH)
                            .build()
                    )
                    .setAudioFormat(
                        AudioFormat.Builder()
                            .setEncoding(AudioFormat.ENCODING_PCM_FLOAT)
                            .setSampleRate(sampleRate)
                            .setChannelMask(AudioFormat.CHANNEL_OUT_MONO)
                            .build()
                    )
                    .setBufferSizeInBytes(minPlay)
                    .setTransferMode(AudioTrack.MODE_STREAM)
                    .setPerformanceMode(AudioTrack.PERFORMANCE_MODE_LOW_LATENCY)
                    .build()
            } catch (_: Throwable) {
                null
            } ?: return@Thread

            try {
                track.play()
                val buf = FloatArray(chunkFrames)
                while (running.get()) {
                    IntercomNative.nativePullRxPcm(buf, chunkFrames)
                    track.write(buf, 0, chunkFrames, AudioTrack.WRITE_BLOCKING)
                }
            } catch (_: Throwable) {
            } finally {
                runCatching { track.stop() }
                runCatching { track.release() }
            }
        }, "lvi-ifb-rx").apply { start() }
    }

    @Suppress("DEPRECATION")
    fun stop() {
        if (!running.compareAndSet(true, false)) return
        runCatching { txThread?.join(500) }
        runCatching { rxThread?.join(500) }
        txThread = null
        rxThread = null
        val am = context.getSystemService(Context.AUDIO_SERVICE) as? AudioManager
        if (am != null) {
            if (Build.VERSION.SDK_INT >= 31) am.clearCommunicationDevice()
            else am.isSpeakerphoneOn = false
            am.mode = AudioManager.MODE_NORMAL
        }
    }
}
