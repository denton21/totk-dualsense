#pragma once
#include <stddef.h>
#include <stdint.h>

// DualSense Bluetooth audio transport over HID output reports.
//
// A stream sends one output report per 10.667 ms block (512 frames at 48 kHz):
//   0x36 (398 bytes): audio config 0x11 (mask 0xFE, speaker only, no mic duplex),
//                     state snapshot 0x10, two haptic frames 0x12 (64 bytes =
//                     32 stereo int8 samples at 3 kHz, L/R actuators) and one
//                     200-byte CBR Opus speaker frame 0x13.
//   0x32 (142 bytes): haptics-only fallback when libopus-0.dll is unavailable.
//   0x31 (78 bytes):  speaker / audio path enable sent before the stream.
// Every report ends with a little-endian CRC-32 over the 0xA2 seed byte and
// the report payload. Byte 1 carries a shared 4-bit sequence counter.

enum {
    DS_BT_BLOCK_FRAMES = 512,
    DS_BT_OPUS_FRAMES = 480,
    DS_BT_OPUS_BYTES = 200,
    DS_BT_HAPTIC_BYTES = 64,
    DS_BT_HAPTIC_DECIM = 16,
    DS_BT_FADE_SAMPLES = 1920,
    DS_BT_PRIME_REPORTS = 3,
    DS_BT_STOP_REPORTS = 4,
    DS_BT_BUFFER_LENGTH = 127,
    DS_BT_SETUP_BYTES = 78,
    DS_BT_HAPTIC_REPORT_BYTES = 142,
    DS_BT_AUDIO_REPORT_BYTES = 398
};

uint32_t ds_bt_crc(const uint8_t *data, size_t len);
void ds_bt_build_setup(uint8_t out[DS_BT_SETUP_BYTES], unsigned seq);
void ds_bt_build_haptic_report(uint8_t out[DS_BT_HAPTIC_REPORT_BYTES], unsigned seq, unsigned counter,
                               const int8_t pcm[DS_BT_HAPTIC_BYTES], int buffer_length);
void ds_bt_build_audio_report(uint8_t out[DS_BT_AUDIO_REPORT_BYTES], unsigned seq, unsigned counter,
                              const int8_t haptics[DS_BT_HAPTIC_BYTES], const uint8_t opus[DS_BT_OPUS_BYTES]);

// 48 kHz stereo float -> 8th-order Butterworth low-pass at 1.4 kHz -> decimate
// 16:1 -> noise-shaped int8 (gain 1.0 = full scale 127). State is continuous
// across blocks; 512 input frames produce exactly 64 output bytes (32 stereo frames).
typedef struct { float b0, b1, b2, a1, a2, z1, z2; } DsBtBiquad;
typedef struct { DsBtBiquad lp[2][4]; float err[2]; int decim_phase; } DsBtHapticDsp;
void ds_bt_haptic_reset(DsBtHapticDsp *dsp);
int ds_bt_haptic_process(DsBtHapticDsp *dsp, const float *stereo, int frames, float gain,
                         int8_t *out, int out_cap);

// Linear 512 -> 480 speaker resample (mono to dual-mono stereo) with the
// session fade-in (first 1920 output samples).
void ds_bt_resample_speaker(const float *in, int in_frames, float *out_stereo, int out_frames, int *fade_pos);

// Opus encoder loaded at runtime from libopus-0.dll so a missing library never
// prevents the mod DLL from loading (Bluetooth then falls back to 0x32).
typedef struct {
    void *(*encoder_create)(int32_t rate, int channels, int application, int *error);
    int (*encoder_ctl)(void *encoder, int request, ...);
    int (*encode_float)(void *encoder, const float *pcm, int frame_size, unsigned char *data, int max_bytes);
    void (*encoder_destroy)(void *encoder);
    const char *(*strerror)(int error);
} DsBtOpusApi;

int ds_bt_opus_load(DsBtOpusApi *api);
typedef struct { DsBtOpusApi api; void *encoder; int ready; int last_error; } DsBtOpus;
// override_api is for tests/custom loaders; NULL loads libopus-0.dll lazily.
int ds_bt_opus_open(DsBtOpus *opus, const DsBtOpusApi *override_api);
int ds_bt_opus_encode(DsBtOpus *opus, const float *stereo480, uint8_t out[DS_BT_OPUS_BYTES]);
void ds_bt_opus_close(DsBtOpus *opus);

// Returns 0 when the whole report was written, non-zero otherwise.
typedef int (*DsBtWriteFn)(void *user, const uint8_t *data, size_t len);

typedef struct {
    DsBtWriteFn write;
    void *user;
    DsBtOpus opus;
    DsBtHapticDsp haptic;
    unsigned seq, counter;
    int fade_pos;
    int audio_mode;      // 1: 0x36 with Opus speaker; 0: 0x32 haptics-only
    int started;
    int opus_status;     // 0 when the Opus encoder opened, negative otherwise
    int opus_error;      // Opus error code or Windows loader error
    uint64_t blocks, haptic_reports, audio_reports, errors;
} DsBtStream;

// Sends report 0x31 and the silent lead reports; returns 0 on success.
int ds_bt_stream_start(DsBtStream *stream, DsBtWriteFn write, void *user, int want_audio);
int ds_bt_stream_start_api(DsBtStream *stream, DsBtWriteFn write, void *user, int want_audio,
                           const DsBtOpusApi *opus_api);
// pcm is 4-channel interleaved [speaker, speaker, haptic L, haptic R].
int ds_bt_stream_send(DsBtStream *stream, const float *pcm4, int frames);
// Flushes a few silent reports, closes the encoder and marks the stream stopped.
void ds_bt_stream_stop(DsBtStream *stream, int flush_silence);
