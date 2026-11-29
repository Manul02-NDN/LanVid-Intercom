#import "VoiceDspBridge.h"

#include "audio/voice_dsp.hpp"

struct LviMobileDsp {
    lvi::VoiceDsp dsp;
};

LviMobileDsp* lvi_mobile_dsp_create(void) {
    auto* handle = new LviMobileDsp();
    handle->dsp.set_noise_gate(false, -48.0f);
    handle->dsp.set_noise_suppressor(true, 0.55f);
    handle->dsp.set_speech_clarity(true);
    return handle;
}

void lvi_mobile_dsp_destroy(LviMobileDsp* dsp) {
    delete dsp;
}

void lvi_mobile_dsp_reset(LviMobileDsp* dsp) {
    if (dsp) dsp->dsp.reset();
}

void lvi_mobile_dsp_set_mic_gain(LviMobileDsp* dsp, float gain) {
    if (dsp) dsp->dsp.set_mic_gain(gain);
}

void lvi_mobile_dsp_set_noise_suppressor(LviMobileDsp* dsp, bool enabled, float intensity) {
    if (dsp) dsp->dsp.set_noise_suppressor(enabled, intensity);
}

void lvi_mobile_dsp_set_speech_clarity(LviMobileDsp* dsp, bool enabled) {
    if (dsp) dsp->dsp.set_speech_clarity(enabled);
}

void lvi_mobile_dsp_trigger_chime(LviMobileDsp* dsp) {
    if (dsp) dsp->dsp.trigger_chime();
}

bool lvi_mobile_dsp_is_chime_active(LviMobileDsp* dsp) {
    return dsp ? dsp->dsp.is_chime_active() : false;
}

float lvi_mobile_dsp_process_mic(LviMobileDsp* dsp, float* samples, int frames, bool* out_chime_active) {
    if (!dsp || !samples || frames <= 0) {
        if (out_chime_active) *out_chime_active = false;
        return -120.0f;
    }
    bool gate_open = true;
    bool chime_active = false;
    const float pk = dsp->dsp.process_mic(samples, frames, gate_open, chime_active);
    if (out_chime_active) *out_chime_active = chime_active;
    return pk;
}

bool lvi_mobile_dsp_synthesize_chime(LviMobileDsp* dsp, float* out_samples, int frames) {
    if (!dsp || !out_samples || frames <= 0) return false;
    return dsp->dsp.synthesize_chime_only(out_samples, frames);
}

float lvi_mobile_dsp_nr_reduction_db(LviMobileDsp* dsp) {
    return dsp ? dsp->dsp.nr_reduction_db() : 0.0f;
}
