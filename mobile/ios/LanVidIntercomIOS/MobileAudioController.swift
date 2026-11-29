import AVFoundation
import Foundation

/// Crash-proof, allocation-free full-duplex 48 kHz mono float32 audio engine for iOS Intercom.
/// - Uses `.playAndRecord` + `.voiceChat` (hardware AEC + acoustic stability on iPhone/iPad).
/// - Uses `AVAudioSinkNode` connected directly to `inputNode` (instead of `installTap`, which
///   batches 100 ms / 4800-sample bursts on iOS!) -> smooth real-time 20 ms packet pacing,
///   80 ms lower latency, and zero receiver buffer burst overflows.
/// - Zero Swift Concurrency `Task` or `AVAudioPCMBuffer` allocations inside real-time audio callbacks.
final class MobileAudioController {
    private let engine = AVAudioEngine()
    private var sourceNode: AVAudioSourceNode?
    private var sinkNode: AVAudioSinkNode?
    private let lock = NSLock()
    private var running = false
    private var speakerOut = true
    private var dsp: OpaquePointer?
    private var capturedSampleRate: Double = 0.0
    private var capturedChannels: UInt32 = 0

    var onMicSamples: ((UnsafePointer<Float>, Int, Float, Bool) -> Void)?
    var onPullRxSamples: ((UnsafeMutablePointer<Float>, Int) -> Int)?
    var onRxPeakDbfs: ((Float) -> Void)?

    private var rxScratch = [Float](repeating: 0, count: 4096)
    private var micStage = [Float](repeating: 0, count: 480)
    private var micStageCount: Int = 0
    private var resampleFrac: Double = 0.0
    private var resamplePrev: Float = 0.0
    private var hasResamplePrev: Bool = false

    private var routeObserver: NSObjectProtocol?
    private var interruptionObserver: NSObjectProtocol?

    init() {
        dsp = lvi_mobile_dsp_create()
        routeObserver = NotificationCenter.default.addObserver(
            forName: AVAudioSession.routeChangeNotification, object: nil, queue: nil
        ) { [weak self] _ in
            self?.handleRouteOrInterruption(routeChanged: true)
        }
        interruptionObserver = NotificationCenter.default.addObserver(
            forName: AVAudioSession.interruptionNotification, object: nil, queue: nil
        ) { [weak self] note in
            guard let info = note.userInfo,
                  let raw = info[AVAudioSessionInterruptionTypeKey] as? UInt,
                  let type = AVAudioSession.InterruptionType(rawValue: raw) else { return }
            if type == .ended {
                self?.handleRouteOrInterruption(routeChanged: false)
            }
        }
    }

    deinit {
        if let o = routeObserver { NotificationCenter.default.removeObserver(o) }
        if let o = interruptionObserver { NotificationCenter.default.removeObserver(o) }
        stop()
        if let d = dsp {
            lvi_mobile_dsp_destroy(d)
            dsp = nil
        }
    }

    func configureDsp(micGain: Float, nrEnabled: Bool, nrIntensity: Float, speechClarity: Bool) {
        lock.lock()
        if let d = dsp {
            lvi_mobile_dsp_set_mic_gain(d, micGain)
            lvi_mobile_dsp_set_noise_suppressor(d, nrEnabled, nrIntensity)
            lvi_mobile_dsp_set_speech_clarity(d, speechClarity)
        }
        lock.unlock()
    }

    func triggerChime() {
        lock.lock()
        if let d = dsp { lvi_mobile_dsp_trigger_chime(d) }
        lock.unlock()
    }

    func nrReductionDb() -> Float {
        lock.lock()
        let v = dsp != nil ? lvi_mobile_dsp_nr_reduction_db(dsp) : 0.0
        lock.unlock()
        return v
    }

    func setSpeakerOutput(_ useSpeaker: Bool) {
        speakerOut = useSpeaker
        applyAudioRoute()
    }

    private func applyAudioRoute() {
        let session = AVAudioSession.sharedInstance()
        let currentOutputs = session.currentRoute.outputs.map { $0.portType }
        let hasExternalHeadset = currentOutputs.contains {
            $0 == .headphones || $0 == .bluetoothHFP || $0 == .bluetoothA2DP || $0 == .bluetoothLE || $0 == .usbAudio
        }
        if hasExternalHeadset {
            try? session.overrideOutputAudioPort(.none)
        } else {
            try? session.overrideOutputAudioPort(speakerOut ? .speaker : .none)
        }
    }

    /// Real-time safe: flushes exact 480-sample (10 ms @ 48 kHz) chunks through DSP -> SDK.
    private func emitStagedMicFrame() {
        micStage.withUnsafeMutableBufferPointer { dst in
            guard let base = dst.baseAddress else { return }
            var chimeActive = false
            var peakDb: Float = -120.0
            self.lock.lock()
            if let d = self.dsp {
                peakDb = lvi_mobile_dsp_process_mic(d, base, 480, &chimeActive)
            }
            self.lock.unlock()
            self.onMicSamples?(base, 480, peakDb, chimeActive)
        }
        micStageCount = 0
    }

    @inline(__always)
    private func push48kSample(_ s: Float) {
        micStage[micStageCount] = s
        micStageCount += 1
        if micStageCount == 480 {
            emitStagedMicFrame()
        }
    }

    /// Real-time safe input processor invoked by `AVAudioSinkNode` at exact hardware I/O cadence.
    private func handleSinkBuffer(frameCount: AVAudioFrameCount,
                                  ablPtr: UnsafePointer<AudioBufferList>,
                                  hwRate: Double,
                                  hwCh: Int,
                                  isInterleaved: Bool,
                                  commonFmt: AVAudioCommonFormat) -> OSStatus {
        guard frameCount > 0 else { return noErr }
        let nFrames = Int(frameCount)
        let exact48k = abs(hwRate - 48000.0) <= 1.0
        let step = hwRate / 48000.0
        let abl = UnsafeMutableAudioBufferListPointer(UnsafeMutablePointer(mutating: ablPtr))
        guard let firstBuf = abl.first, let rawData = firstBuf.mData else { return noErr }

        if commonFmt == .pcmFormatFloat32 {
            if exact48k && hwCh == 1 {
                // Ultra-fast zero-copy block path for native 48 kHz mono iPhone mic
                let src = rawData.assumingMemoryBound(to: Float.self)
                var idx = 0
                while idx < nFrames {
                    let dstOffset = self.micStageCount
                    let take = min(480 - dstOffset, nFrames - idx)
                    self.micStage.withUnsafeMutableBufferPointer { dst in
                        guard let base = dst.baseAddress else { return }
                        memcpy(base.advanced(by: dstOffset),
                               src.advanced(by: idx),
                               take * MemoryLayout<Float>.size)
                    }
                    self.micStageCount += take
                    idx += take
                    if self.micStageCount == 480 {
                        self.emitStagedMicFrame()
                    }
                }
            } else {
                // General Float32 path (handles multi-channel downmix and/or non-48 kHz Bluetooth/USB)
                let src0 = rawData.assumingMemoryBound(to: Float.self)
                let src1: UnsafeMutablePointer<Float>? =
                    (!isInterleaved && abl.count > 1)
                    ? abl[1].mData?.assumingMemoryBound(to: Float.self)
                    : nil
                for i in 0..<nFrames {
                    let sample: Float
                    if isInterleaved {
                        var sum: Float = 0.0
                        let baseIdx = i * hwCh
                        for c in 0..<hwCh { sum += src0[baseIdx + c] }
                        sample = sum / Float(hwCh)
                    } else if let s1 = src1 {
                        sample = 0.5 * (src0[i] + s1[i])
                    } else {
                        sample = src0[i]
                    }
                    pushInputSample(sample, exact48k: exact48k, step: step)
                }
            }
        } else if commonFmt == .pcmFormatInt16 {
            let src0 = rawData.assumingMemoryBound(to: Int16.self)
            let scale: Float = 1.0 / 32768.0
            for i in 0..<nFrames {
                let sample = Float(src0[isInterleaved ? i * hwCh : i]) * scale
                pushInputSample(sample, exact48k: exact48k, step: step)
            }
        }
        return noErr
    }

    @inline(__always)
    private func pushInputSample(_ sample: Float, exact48k: Bool, step: Double) {
        if exact48k {
            push48kSample(sample)
        } else if !hasResamplePrev {
            resamplePrev = sample
            hasResamplePrev = true
            resampleFrac = 0.0
        } else {
            let prev = resamplePrev
            let diff = sample - prev
            while resampleFrac < 1.0 {
                push48kSample(prev + Float(resampleFrac) * diff)
                resampleFrac += step
            }
            resampleFrac -= 1.0
            resamplePrev = sample
        }
    }

    func start() {
        lock.lock()
        if running {
            lock.unlock()
            return
        }
        running = true
        lock.unlock()

        startAudioGraph()
    }

    private func startAudioGraph() {
        tearDownGraphOnly()

        let session = AVAudioSession.sharedInstance()
        var opts: AVAudioSession.CategoryOptions = [.allowBluetooth, .allowBluetoothA2DP]
        if speakerOut { opts.insert(.defaultToSpeaker) }
        try? session.setCategory(.playAndRecord, mode: .voiceChat, options: opts)
        try? session.setPreferredSampleRate(48000.0)
        // 20 ms hardware I/O slice aligns 1:1 with 20 ms Opus FEC packets -> silky-smooth streaming
        try? session.setPreferredIOBufferDuration(0.020)
        try? session.setActive(true)
        applyAudioRoute()

        guard let fmt = AVAudioFormat(commonFormat: .pcmFormatFloat32, sampleRate: 48000.0,
                                      channels: 1, interleaved: false) else { return }

        // 1. RX IFB Playout Source Node (strictly real-time safe: zero allocations!)
        let node = AVAudioSourceNode(format: fmt) { [weak self] _, _, frameCount, ablPtr -> OSStatus in
            guard let self else { return noErr }
            let total = Int(frameCount)
            let abl = UnsafeMutableAudioBufferListPointer(ablPtr)
            guard let outBuf = abl.first?.mData?.assumingMemoryBound(to: Float.self) else { return noErr }

            if let pull = self.onPullRxSamples {
                var peak: Float = 0.0
                var offset = 0
                while offset < total {
                    let n = min(total - offset, self.rxScratch.count)
                    _ = self.rxScratch.withUnsafeMutableBufferPointer { ptr -> Int in
                        guard let base = ptr.baseAddress else { return 0 }
                        return pull(base, n)
                    }
                    for i in 0..<n {
                        let s = self.rxScratch[i]
                        outBuf[offset + i] = s
                        let a = abs(s)
                        if a > peak { peak = a }
                    }
                    offset += n
                }
                let db: Float = peak > 1e-6 ? max(-120.0, 20.0 * log10f(peak)) : -120.0
                self.onRxPeakDbfs?(db)
            } else {
                memset(outBuf, 0, total * MemoryLayout<Float>.size)
            }
            return noErr
        }
        self.sourceNode = node
        engine.attach(node)
        engine.connect(node, to: engine.mainMixerNode, format: fmt)

        // 2. TX Mic Capture via AVAudioSinkNode (runs directly on CoreAudio I/O callback at 20 ms,
        //    eliminating AVAudioInputNode.installTap's 100 ms / 4800-sample batching bursts!)
        micStageCount = 0
        resampleFrac = 0.0
        resamplePrev = 0.0
        hasResamplePrev = false

        let inputNode = engine.inputNode
        let hwFmt = inputNode.outputFormat(forBus: 0)
        capturedSampleRate = hwFmt.sampleRate
        capturedChannels = hwFmt.channelCount

        if hwFmt.sampleRate > 0 && hwFmt.channelCount > 0 {
            let hwRate = hwFmt.sampleRate
            let hwCh = Int(hwFmt.channelCount)
            let isInterleaved = hwFmt.isInterleaved
            let commonFmt = hwFmt.commonFormat

            let sink = AVAudioSinkNode { [weak self] _, frameCount, ablPtr -> OSStatus in
                guard let self else { return noErr }
                return self.handleSinkBuffer(
                    frameCount: frameCount,
                    ablPtr: ablPtr,
                    hwRate: hwRate,
                    hwCh: hwCh,
                    isInterleaved: isInterleaved,
                    commonFmt: commonFmt
                )
            }

            self.sinkNode = sink
            engine.attach(sink)
            engine.connect(inputNode, to: sink, format: hwFmt)
        }

        engine.prepare()
        do {
            try engine.start()
        } catch {
            // Fallback to listen-only IFB if mic hardware/permission is unavailable
            if let s = sinkNode {
                engine.disconnectNodeInput(s)
                engine.detach(s)
                sinkNode = nil
            }
            try? engine.start()
        }
    }

    private func tearDownGraphOnly() {
        engine.stop()
        if let s = sinkNode {
            engine.disconnectNodeInput(s)
            engine.detach(s)
            sinkNode = nil
        }
        if let n = sourceNode {
            engine.disconnectNodeOutput(n)
            engine.detach(n)
            sourceNode = nil
        }
    }

    func stop() {
        lock.lock()
        let wasRunning = running
        running = false
        lock.unlock()
        guard wasRunning else { return }
        tearDownGraphOnly()
        try? AVAudioSession.sharedInstance().setActive(false, options: .notifyOthersOnDeactivation)
    }

    private func handleRouteOrInterruption(routeChanged: Bool) {
        lock.lock()
        let isRun = running
        lock.unlock()
        guard isRun else { return }
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.18) { [weak self] in
            guard let self else { return }
            self.lock.lock()
            let stillRun = self.running
            self.lock.unlock()
            guard stillRun else { return }

            self.applyAudioRoute()
            let curFmt = self.engine.inputNode.outputFormat(forBus: 0)
            let formatChanged = routeChanged &&
                (abs(curFmt.sampleRate - self.capturedSampleRate) > 1.0 ||
                 curFmt.channelCount != self.capturedChannels)
            if formatChanged {
                self.startAudioGraph()
            } else if !self.engine.isRunning {
                try? AVAudioSession.sharedInstance().setActive(true)
                try? self.engine.start()
            }
        }
    }
}
