#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct LviMobileDsp LviMobileDsp;

LviMobileDsp* lvi_mobile_dsp_create(void);
void lvi_mobile_dsp_destroy(LviMobileDsp* dsp);
void lvi_mobile_dsp_reset(LviMobileDsp* dsp);
void lvi_mobile_dsp_set_mic_gain(LviMobileDsp* dsp, float gain);
void lvi_mobile_dsp_set_noise_suppressor(LviMobileDsp* dsp, bool enabled, float intensity);
void lvi_mobile_dsp_set_speech_clarity(LviMobileDsp* dsp, bool enabled);
void lvi_mobile_dsp_trigger_chime(LviMobileDsp* dsp);
bool lvi_mobile_dsp_is_chime_active(LviMobileDsp* dsp);
float lvi_mobile_dsp_process_mic(LviMobileDsp* dsp, float* samples, int frames, bool* out_chime_active);
bool lvi_mobile_dsp_synthesize_chime(LviMobileDsp* dsp, float* out_samples, int frames);
float lvi_mobile_dsp_nr_reduction_db(LviMobileDsp* dsp);

#ifdef __cplusplus
}
#endif
