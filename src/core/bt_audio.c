#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <string.h>
#include "bt_audio.h"

// Opus constants (avoid depending on opus headers at build time).
enum {
    BT_OPUS_APPLICATION_AUDIO = 2049,
    BT_OPUS_SET_BITRATE_REQUEST = 4002,
    BT_OPUS_SET_VBR_REQUEST = 4006,
    BT_OPUS_SET_COMPLEXITY_REQUEST = 4010,
    BT_OPUS_BITRATE = 160000
};

// State snapshot embedded in each 0x36 report (63 bytes). First 47 bytes are
// the SetStateData block: headphone 127, speaker 100, power-save bits 0x09,
// audio control 0x10, motor 0x0a, flags2 0x04, haptic LPF on, tail 0xff.
static const uint8_t bt_state_snapshot[63] = {
    0xfd,0xe3,0x00,0x00,0x7f,0x64,0x00,0x09,
    0x00,0x10,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x0a,0x04,0x00,
    0x00,0x00,0x01,0x00,0x00,0x00,0xff,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00
};

static uint32_t crc_update(uint32_t crc, const uint8_t *data, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (int bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return crc;
}

uint32_t ds_bt_crc(const uint8_t *data, size_t len) {
    const uint8_t seed = 0xA2;
    uint32_t crc = 0xFFFFFFFFu;
    crc = crc_update(crc, &seed, 1);
    if (data && len) crc = crc_update(crc, data, len);
    return crc ^ 0xFFFFFFFFu;
}

static void put_crc(uint8_t *out, uint32_t crc) {
    out[0] = (uint8_t)(crc & 0xFF);
    out[1] = (uint8_t)((crc >> 8) & 0xFF);
    out[2] = (uint8_t)((crc >> 16) & 0xFF);
    out[3] = (uint8_t)((crc >> 24) & 0xFF);
}

void ds_bt_build_setup(uint8_t out[DS_BT_SETUP_BYTES], unsigned seq) {
    memset(out, 0, DS_BT_SETUP_BYTES);
    out[0] = 0x31;
    out[1] = (uint8_t)((seq & 0x0Fu) << 4);
    out[2] = 0x10;
    out[3] = 0xA0;  // AllowSpeakerVolume | AllowAudioControl
    out[4] = 0x80;  // AllowAudioControl2
    out[8] = 0x64;  // speaker volume
    out[10] = 0x30; // audio control: speaker output path
    out[40] = 0x02; // audio control 2: preamp
    put_crc(out + DS_BT_SETUP_BYTES - 4, ds_bt_crc(out, DS_BT_SETUP_BYTES - 4));
}

void ds_bt_build_haptic_report(uint8_t out[DS_BT_HAPTIC_REPORT_BYTES], unsigned seq, unsigned counter,
                               const int8_t pcm[DS_BT_HAPTIC_BYTES], int buffer_length) {
    memset(out, 0, DS_BT_HAPTIC_REPORT_BYTES);
    out[0] = 0x32;
    out[1] = (uint8_t)((seq & 0x0Fu) << 4);
    out[2] = 0x91;
    out[3] = 4;
    out[4] = 0x66;
    out[5] = (uint8_t)buffer_length;
    out[6] = (uint8_t)buffer_length;
    out[7] = (uint8_t)(counter & 0xFFu);
    out[8] = 0x92;
    out[9] = DS_BT_HAPTIC_BYTES;
    memcpy(out + 10, pcm, DS_BT_HAPTIC_BYTES);
    put_crc(out + DS_BT_HAPTIC_REPORT_BYTES - 4, ds_bt_crc(out, DS_BT_HAPTIC_REPORT_BYTES - 4));
}

void ds_bt_build_audio_report(uint8_t out[DS_BT_AUDIO_REPORT_BYTES], unsigned seq, unsigned counter,
                              const int8_t haptics[DS_BT_HAPTIC_BYTES], const uint8_t opus[DS_BT_OPUS_BYTES]) {
    memset(out, 0, DS_BT_AUDIO_REPORT_BYTES);
    out[0] = 0x36;
    out[1] = (uint8_t)((seq & 0x0Fu) << 4);
    out[2] = 0x91;
    out[3] = 7;
    out[4] = 0xFE; // all audio fields except bit0: speaker path, no mic duplex
    out[5] = out[6] = out[7] = out[8] = out[9] = 64;
    out[10] = (uint8_t)(counter & 0xFFu);
    out[11] = 0x90;
    out[12] = sizeof bt_state_snapshot;
    memcpy(out + 13, bt_state_snapshot, sizeof bt_state_snapshot);
    out[76] = 0x92;
    out[77] = DS_BT_HAPTIC_BYTES;
    memcpy(out + 78, haptics, DS_BT_HAPTIC_BYTES);
    out[142] = 0x93;
    out[143] = DS_BT_OPUS_BYTES;
    memcpy(out + 144, opus, DS_BT_OPUS_BYTES);
    put_crc(out + DS_BT_AUDIO_REPORT_BYTES - 4, ds_bt_crc(out, DS_BT_AUDIO_REPORT_BYTES - 4));
}

static void biquad_lowpass(DsBtBiquad *q, float fs, float fc, float quality) {
    float w0 = 2.0f * 3.14159265358979323846f * fc / fs;
    float cw = cosf(w0), sw = sinf(w0);
    float alpha = sw / (2.0f * quality);
    float a0 = 1.0f + alpha;
    q->b0 = ((1.0f - cw) / 2.0f) / a0;
    q->b1 = (1.0f - cw) / a0;
    q->b2 = q->b0;
    q->a1 = (-2.0f * cw) / a0;
    q->a2 = (1.0f - alpha) / a0;
    q->z1 = q->z2 = 0.0f;
}

static inline float biquad_run(DsBtBiquad *q, float x) {
    float y = q->b0 * x + q->z1;
    q->z1 = q->b1 * x - q->a1 * y + q->z2;
    q->z2 = q->b2 * x - q->a2 * y;
    return y;
}

void ds_bt_haptic_reset(DsBtHapticDsp *dsp) {
    memset(dsp, 0, sizeof *dsp);
    // 8th-order Butterworth: four second-order sections, Q from the pole angles.
    static const float quality[4] = {0.5098f, 0.6013f, 0.8999f, 2.5629f};
    for (int ch = 0; ch < 2; ++ch)
        for (int section = 0; section < 4; ++section)
            biquad_lowpass(&dsp->lp[ch][section], 48000.0f, 1400.0f, quality[section]);
}

static inline int8_t quantize_shaped(float x, float *error) {
    // First-order error feedback: quantization noise is pushed toward Nyquist,
    // outside the actuator's usable band, so quiet textures keep their detail.
    float shaped = x + *error;
    int8_t out;
    if (shaped > 127.0f) { out = 127; *error = 0.0f; }
    else if (shaped < -127.0f) { out = -127; *error = 0.0f; }
    else {
        out = (int8_t)lrintf(shaped);
        *error = shaped - (float)out;
        if (*error > 2.0f) *error = 2.0f;
        else if (*error < -2.0f) *error = -2.0f;
    }
    return out;
}

int ds_bt_haptic_process(DsBtHapticDsp *dsp, const float *stereo, int frames, float gain,
                         int8_t *out, int out_cap) {
    if (!dsp || !stereo || !out || frames < 0 || out_cap < 0) return 0;
    if (!isfinite(gain) || gain < 0) gain = 0;
    float scale = gain * 127.0f;
    int written = 0;
    for (int i = 0; i < frames; ++i) {
        float l = stereo[2 * i], r = stereo[2 * i + 1];
        for (int section = 0; section < 4; ++section) {
            l = biquad_run(&dsp->lp[0][section], l);
            r = biquad_run(&dsp->lp[1][section], r);
        }
        if (++dsp->decim_phase == DS_BT_HAPTIC_DECIM) {
            dsp->decim_phase = 0;
            if (written + 2 <= out_cap) {
                out[written++] = quantize_shaped(l * scale, &dsp->err[0]);
                out[written++] = quantize_shaped(r * scale, &dsp->err[1]);
            }
        }
    }
    return written;
}

void ds_bt_resample_speaker(const float *in, int in_frames, float *out_stereo, int out_frames, int *fade_pos) {
    if (!in || !out_stereo || in_frames <= 0 || out_frames <= 0) return;
    int fade = fade_pos ? *fade_pos : DS_BT_FADE_SAMPLES;
    double step = out_frames > 1 ? (double)(in_frames - 1) / (double)(out_frames - 1) : 0.0;
    for (int i = 0; i < out_frames; ++i) {
        double src = i * step;
        int idx = (int)src;
        if (idx > in_frames - 1) idx = in_frames - 1;
        int nxt = idx < in_frames - 1 ? idx + 1 : idx;
        float frac = (float)(src - idx);
        float value = in[idx] + (in[nxt] - in[idx]) * frac;
        if (fade < DS_BT_FADE_SAMPLES) {
            int s = fade + i;
            if (s < DS_BT_FADE_SAMPLES) value *= (float)s / (float)DS_BT_FADE_SAMPLES;
        }
        out_stereo[2 * i] = value;
        out_stereo[2 * i + 1] = value;
    }
    if (fade_pos && *fade_pos < DS_BT_FADE_SAMPLES) *fade_pos += out_frames;
}

static DsBtOpusApi g_opus_api;
static int g_opus_load_attempted, g_opus_load_result, g_opus_load_error;

int ds_bt_opus_load(DsBtOpusApi *api) {
    if (!api) return -1;
    memset(api, 0, sizeof *api);
    static const wchar_t *names[] = {L"libopus-0.dll", L"libopus.dll", L"opus.dll"};
    HMODULE module = NULL;
    for (unsigned i = 0; i < sizeof names / sizeof names[0] && !module; ++i)
        module = LoadLibraryW(names[i]);
    if (!module) {
        g_opus_load_error = (int)GetLastError();
        return -1;
    }
#define BT_OPUS_SYM(field, name) do { \
        FARPROC proc = GetProcAddress(module, name); \
        if (!proc) { FreeLibrary(module); memset(api, 0, sizeof *api); g_opus_load_error = (int)GetLastError(); return -1; } \
        memcpy(&api->field, &proc, sizeof proc); \
    } while (0)
    BT_OPUS_SYM(encoder_create, "opus_encoder_create");
    BT_OPUS_SYM(encoder_ctl, "opus_encoder_ctl");
    BT_OPUS_SYM(encode_float, "opus_encode_float");
    BT_OPUS_SYM(encoder_destroy, "opus_encoder_destroy");
    BT_OPUS_SYM(strerror, "opus_strerror");
#undef BT_OPUS_SYM
    g_opus_load_error = 0;
    return 0;
}

int ds_bt_opus_open(DsBtOpus *opus, const DsBtOpusApi *override_api) {
    if (!opus) return -1;
    memset(opus, 0, sizeof *opus);
    if (override_api) {
        opus->api = *override_api;
    } else {
        if (!g_opus_load_attempted) {
            g_opus_load_attempted = 1;
            g_opus_load_result = ds_bt_opus_load(&g_opus_api);
        }
        if (g_opus_load_result != 0) {
            opus->last_error = g_opus_load_error;
            return -1;
        }
        opus->api = g_opus_api;
    }
    if (!opus->api.encoder_create || !opus->api.encoder_ctl || !opus->api.encode_float ||
        !opus->api.encoder_destroy) {
        opus->last_error = -1;
        return -1;
    }
    int error = -1;
    opus->encoder = opus->api.encoder_create(48000, 2, BT_OPUS_APPLICATION_AUDIO, &error);
    if (!opus->encoder || error != 0) {
        if (opus->encoder) opus->api.encoder_destroy(opus->encoder);
        opus->encoder = NULL;
        opus->last_error = error;
        return -1;
    }
    opus->api.encoder_ctl(opus->encoder, BT_OPUS_SET_BITRATE_REQUEST, BT_OPUS_BITRATE);
    opus->api.encoder_ctl(opus->encoder, BT_OPUS_SET_VBR_REQUEST, 0);         // CBR: 200 bytes/frame
    opus->api.encoder_ctl(opus->encoder, BT_OPUS_SET_COMPLEXITY_REQUEST, 5);
    opus->ready = 1;
    opus->last_error = 0;
    return 0;
}

int ds_bt_opus_encode(DsBtOpus *opus, const float *stereo480, uint8_t out[DS_BT_OPUS_BYTES]) {
    if (!opus || !out) return -1;
    memset(out, 0, DS_BT_OPUS_BYTES);
    if (!opus->ready || !opus->encoder || !opus->api.encode_float) return -1;
    int n = opus->api.encode_float(opus->encoder, stereo480, DS_BT_OPUS_FRAMES, out, DS_BT_OPUS_BYTES);
    if (n < 0) {
        memset(out, 0, DS_BT_OPUS_BYTES);
        return -1;
    }
    if (n < DS_BT_OPUS_BYTES) memset(out + n, 0, (size_t)(DS_BT_OPUS_BYTES - n));
    return 0;
}

void ds_bt_opus_close(DsBtOpus *opus) {
    if (!opus) return;
    if (opus->encoder && opus->api.encoder_destroy) opus->api.encoder_destroy(opus->encoder);
    opus->encoder = NULL;
    opus->ready = 0;
}

static void bt_silence_opus(DsBtStream *s, uint8_t opus[DS_BT_OPUS_BYTES]) {
    memset(opus, 0, DS_BT_OPUS_BYTES);
    if (s->audio_mode && s->opus.ready) {
        float silence[DS_BT_OPUS_FRAMES * 2];
        memset(silence, 0, sizeof silence);
        ds_bt_opus_encode(&s->opus, silence, opus);
    }
}

static int bt_emit(DsBtStream *s, const int8_t haptics[DS_BT_HAPTIC_BYTES],
                   const uint8_t opus[DS_BT_OPUS_BYTES]) {
    uint8_t report[DS_BT_AUDIO_REPORT_BYTES];
    int result;
    if (s->audio_mode) {
        ds_bt_build_audio_report(report, s->seq, s->counter, haptics, opus);
        result = s->write(s->user, report, DS_BT_AUDIO_REPORT_BYTES);
        s->audio_reports++;
    } else {
        ds_bt_build_haptic_report(report, s->seq, s->counter, haptics, DS_BT_BUFFER_LENGTH);
        result = s->write(s->user, report, DS_BT_HAPTIC_REPORT_BYTES);
        s->haptic_reports++;
    }
    s->seq = (s->seq + 1) & 0x0Fu;
    s->counter = (s->counter + 1) & 0xFFu;
    if (result != 0) {
        s->errors++;
        return -1;
    }
    return 0;
}

int ds_bt_stream_start_api(DsBtStream *stream, DsBtWriteFn write, void *user, int want_audio,
                           const DsBtOpusApi *opus_api) {
    if (!stream || !write) return -1;
    memset(stream, 0, sizeof *stream);
    stream->write = write;
    stream->user = user;
    ds_bt_haptic_reset(&stream->haptic);
    stream->opus_status = -1;
    stream->opus_error = 0;
    if (want_audio) {
        stream->opus_status = ds_bt_opus_open(&stream->opus, opus_api);
        if (stream->opus_status != 0) stream->opus_error = stream->opus.last_error;
    }
    stream->audio_mode = stream->opus_status == 0;

    uint8_t setup[DS_BT_SETUP_BYTES];
    ds_bt_build_setup(setup, stream->seq);
    stream->seq = (stream->seq + 1) & 0x0Fu;
    if (write(user, setup, sizeof setup) != 0) {
        stream->errors++;
        ds_bt_opus_close(&stream->opus);
        return -1;
    }

    // Silent lead reports give the controller buffer ~32 ms of slack against Bluetooth stalls.
    static const int8_t zero_haptics[DS_BT_HAPTIC_BYTES] = {0};
    uint8_t silence_opus[DS_BT_OPUS_BYTES];
    bt_silence_opus(stream, silence_opus);
    for (int i = 0; i < DS_BT_PRIME_REPORTS; ++i) {
        if (bt_emit(stream, zero_haptics, silence_opus) != 0) {
            ds_bt_opus_close(&stream->opus);
            return -1;
        }
    }
    stream->started = 1;
    return 0;
}

int ds_bt_stream_start(DsBtStream *stream, DsBtWriteFn write, void *user, int want_audio) {
    return ds_bt_stream_start_api(stream, write, user, want_audio, NULL);
}

int ds_bt_stream_send(DsBtStream *stream, const float *pcm4, int frames) {
    if (!stream || !stream->started || !stream->write || !pcm4) return -1;
    if (frames != DS_BT_BLOCK_FRAMES) return -1;

    float haptic_in[DS_BT_BLOCK_FRAMES * 2];
    float speaker_in[DS_BT_BLOCK_FRAMES];
    for (int i = 0; i < frames; ++i) {
        speaker_in[i] = pcm4[4 * i];
        haptic_in[2 * i] = pcm4[4 * i + 2];
        haptic_in[2 * i + 1] = pcm4[4 * i + 3];
    }
    int8_t haptics[DS_BT_HAPTIC_BYTES];
    memset(haptics, 0, sizeof haptics);
    ds_bt_haptic_process(&stream->haptic, haptic_in, frames, 1.0f, haptics, DS_BT_HAPTIC_BYTES);

    uint8_t opus[DS_BT_OPUS_BYTES];
    memset(opus, 0, sizeof opus);
    if (stream->audio_mode) {
        float speaker_stereo[DS_BT_OPUS_FRAMES * 2];
        ds_bt_resample_speaker(speaker_in, frames, speaker_stereo, DS_BT_OPUS_FRAMES, &stream->fade_pos);
        if (ds_bt_opus_encode(&stream->opus, speaker_stereo, opus) != 0) {
            // Keep the stream timing intact with a silent frame if the encoder ever fails.
            memset(opus, 0, sizeof opus);
        }
    }
    if (bt_emit(stream, haptics, opus) != 0) return -1;
    stream->blocks++;
    return 0;
}

void ds_bt_stream_stop(DsBtStream *stream, int flush_silence) {
    if (!stream) return;
    if (stream->started && flush_silence && stream->write) {
        static const int8_t zero_haptics[DS_BT_HAPTIC_BYTES] = {0};
        uint8_t silence_opus[DS_BT_OPUS_BYTES];
        bt_silence_opus(stream, silence_opus);
        for (int i = 0; i < DS_BT_STOP_REPORTS; ++i) bt_emit(stream, zero_haptics, silence_opus);
    }
    ds_bt_opus_close(&stream->opus);
    stream->started = 0;
}
