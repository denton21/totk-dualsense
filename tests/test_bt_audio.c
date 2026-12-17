#include <assert.h>
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "bt_audio.h"

static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

typedef struct { uint8_t data[DS_BT_AUDIO_REPORT_BYTES]; size_t len; } CapturedReport;
typedef struct {
    CapturedReport reports[128];
    int count, attempts, fail_at;
} Capture;

static void capture_reset(Capture *c) {
    memset(c, 0, sizeof *c);
    c->fail_at = -1;
}

static int capture_write(void *user, const uint8_t *data, size_t len) {
    Capture *c = user;
    int index = c->attempts++;
    if (c->fail_at >= 0 && index >= c->fail_at) return -1;
    assert(len <= DS_BT_AUDIO_REPORT_BYTES && c->count < 128);
    memcpy(c->reports[c->count].data, data, len);
    c->reports[c->count].len = len;
    c->count++;
    return 0;
}

static void check_crc(const CapturedReport *r) {
    assert(r->len >= 4);
    assert(le32(r->data + r->len - 4) == ds_bt_crc(r->data, r->len - 4));
}

typedef struct {
    int creates, destroys, encodes;
    int create_fail, encode_result;
    int ctl_count, ctl_request[8], ctl_value[8];
    float first, last, lo, hi;
    float pcm_copy[DS_BT_OPUS_FRAMES * 2];
} FakeOpus;

static FakeOpus fake;
static void *fake_marker = (void *)(uintptr_t)0x1001;

static void fake_reset(void) {
    memset(&fake, 0, sizeof fake);
    fake.encode_result = DS_BT_OPUS_BYTES;
}

static void *fake_create(int32_t rate, int channels, int application, int *error) {
    assert(rate == 48000 && channels == 2 && application == 2049 && error);
    fake.creates++;
    if (fake.create_fail) { *error = -1; return NULL; }
    *error = 0;
    return fake_marker;
}
static int fake_ctl(void *encoder, int request, ...) {
    assert(encoder == fake_marker);
    va_list ap;
    va_start(ap, request);
    int value = va_arg(ap, int);
    va_end(ap);
    assert(fake.ctl_count < 8);
    fake.ctl_request[fake.ctl_count] = request;
    fake.ctl_value[fake.ctl_count] = value;
    fake.ctl_count++;
    return 0;
}
static int fake_encode(void *encoder, const float *pcm, int frame_size, unsigned char *data, int max_bytes) {
    assert(encoder == fake_marker && frame_size == DS_BT_OPUS_FRAMES && max_bytes == DS_BT_OPUS_BYTES);
    fake.encodes++;
    if (fake.encode_result < 0) return fake.encode_result;
    int n = fake.encode_result < DS_BT_OPUS_BYTES ? fake.encode_result : DS_BT_OPUS_BYTES;
    for (int i = 0; i < n; ++i) data[i] = (unsigned char)(0x40 + (i & 0x3F));
    fake.first = pcm[0];
    fake.last = pcm[2 * frame_size - 1];
    fake.lo = pcm[0];
    fake.hi = pcm[0];
    for (int i = 0; i < frame_size * 2; ++i) {
        float v = pcm[i];
        fake.pcm_copy[i] = v;
        if (v < fake.lo) fake.lo = v;
        if (v > fake.hi) fake.hi = v;
    }
    return n;
}
static void fake_destroy(void *encoder) {
    assert(encoder == fake_marker);
    fake.destroys++;
}
static const char *fake_strerror(int error) {
    (void)error;
    return "fake opus error";
}
static const DsBtOpusApi fake_api = {fake_create, fake_ctl, fake_encode, fake_destroy, fake_strerror};

static void test_crc_and_reports(void) {
    assert(ds_bt_crc(NULL, 0) == 0xEADA2D49u);
    assert(ds_bt_crc((const uint8_t *)"123456789", 9) == 0x63DA9F12u);

    uint8_t setup[DS_BT_SETUP_BYTES];
    ds_bt_build_setup(setup, 0);
    assert(setup[0] == 0x31 && setup[1] == 0x00 && setup[2] == 0x10);
    assert(setup[3] == 0xA0 && setup[4] == 0x80 && setup[8] == 0x64);
    assert(setup[10] == 0x30 && setup[40] == 0x02);
    assert(le32(setup + 74) == 0x44EB1389u);
    assert(le32(setup + 74) == ds_bt_crc(setup, 74));
    ds_bt_build_setup(setup, 0xAB);
    assert(setup[1] == 0xB0);
    assert(le32(setup + 74) == ds_bt_crc(setup, 74));

    int8_t zero_haptics[DS_BT_HAPTIC_BYTES] = {0};
    uint8_t audio[DS_BT_AUDIO_REPORT_BYTES];
    uint8_t zero_opus[DS_BT_OPUS_BYTES] = {0};
    ds_bt_build_audio_report(audio, 0, 0, zero_haptics, zero_opus);
    assert(le32(audio + 394) == 0x0407A81Au);
    assert(audio[0] == 0x36 && audio[1] == 0x00 && audio[2] == 0x91 && audio[3] == 7 && audio[4] == 0xFE);
    for (int i = 5; i <= 9; ++i) assert(audio[i] == 64);
    assert(audio[10] == 0 && audio[11] == 0x90 && audio[12] == 63);
    assert(audio[13 + 0] == 0xfd && audio[13 + 1] == 0xe3 && audio[13 + 4] == 0x7f);
    assert(audio[13 + 5] == 0x64 && audio[13 + 7] == 0x09 && audio[13 + 9] == 0x10);
    assert(audio[13 + 37] == 0x0a && audio[13 + 38] == 0x04 && audio[13 + 42] == 0x01 && audio[13 + 46] == 0xff);
    for (int i = 47; i < 63; ++i) assert(audio[13 + i] == 0);
    assert(audio[76] == 0x92 && audio[77] == 64 && audio[142] == 0x93 && audio[143] == 200);
    for (int i = 144; i < 394; ++i) assert(audio[i] == 0);

    int8_t pattern[DS_BT_HAPTIC_BYTES];
    for (int i = 0; i < DS_BT_HAPTIC_BYTES; ++i) pattern[i] = (int8_t)(i * 3 - 60);
    ds_bt_build_audio_report(audio, 0xAB, 0x1CD, pattern, zero_opus);
    assert(audio[1] == 0xB0 && audio[10] == 0xCD);
    assert(memcmp(audio + 78, pattern, DS_BT_HAPTIC_BYTES) == 0);
    assert(le32(audio + 394) == ds_bt_crc(audio, 394));

    uint8_t haptic[DS_BT_HAPTIC_REPORT_BYTES];
    ds_bt_build_haptic_report(haptic, 0, 0, zero_haptics, DS_BT_BUFFER_LENGTH);
    assert(le32(haptic + 138) == 0x447F77FBu);
    assert(haptic[0] == 0x32 && haptic[1] == 0x00 && haptic[2] == 0x91 && haptic[3] == 4 && haptic[4] == 0x66);
    assert(haptic[5] == 127 && haptic[6] == 127 && haptic[7] == 0 && haptic[8] == 0x92 && haptic[9] == 64);
    for (int i = 10; i < 138; ++i) assert(haptic[i] == 0);
    ds_bt_build_haptic_report(haptic, 0x0F, 0x1FE, pattern, 48);
    assert(haptic[1] == 0xF0 && haptic[5] == 48 && haptic[6] == 48 && haptic[7] == 0xFE);
    assert(memcmp(haptic + 10, pattern, DS_BT_HAPTIC_BYTES) == 0);
    assert(le32(haptic + 138) == ds_bt_crc(haptic, 138));
    puts("bt reports: CRC-32 seed 0xA2, 0x31/0x36/0x32 layouts verified");
}

static void test_haptic_dsp(void) {
    DsBtHapticDsp dsp;
    float stereo[DS_BT_BLOCK_FRAMES * 2];
    int8_t out[DS_BT_HAPTIC_BYTES];

    // 200 Hz sine on the left actuator only: output is 64 bytes per block, right stays silent.
    ds_bt_haptic_reset(&dsp);
    double energy = 0;
    int samples = 0;
    double phase = 0, w = 2.0 * 3.14159265358979323846 * 200.0 / 48000.0;
    for (int block = 0; block < 16; ++block) {
        for (int i = 0; i < DS_BT_BLOCK_FRAMES; ++i) {
            phase += w;
            stereo[2 * i] = (float)(0.5 * sin(phase));
            stereo[2 * i + 1] = 0.0f;
        }
        int n = ds_bt_haptic_process(&dsp, stereo, DS_BT_BLOCK_FRAMES, 1.0f, out, DS_BT_HAPTIC_BYTES);
        assert(n == 64 && dsp.decim_phase == 0);
        for (int i = 0; i < DS_BT_HAPTIC_BYTES; ++i) {
            if (i & 1) assert(out[i] == 0);
            if (block >= 4) { energy += (double)out[i] * out[i]; samples++; }
        }
    }
    double rms200 = sqrt(energy / samples);
    assert(rms200 > 20.0 && rms200 < 60.0);

    // 4 kHz sine is attenuated by the 1.4 kHz low-pass before decimation.
    ds_bt_haptic_reset(&dsp);
    energy = 0; samples = 0; phase = 0;
    w = 2.0 * 3.14159265358979323846 * 4000.0 / 48000.0;
    for (int block = 0; block < 16; ++block) {
        for (int i = 0; i < DS_BT_BLOCK_FRAMES; ++i) {
            phase += w;
            float v = (float)(0.5 * sin(phase));
            stereo[2 * i] = v;
            stereo[2 * i + 1] = (float)(-0.5 * sin(phase));
        }
        int n = ds_bt_haptic_process(&dsp, stereo, DS_BT_BLOCK_FRAMES, 1.0f, out, DS_BT_HAPTIC_BYTES);
        assert(n == 64);
        if (block >= 4) { for (int i = 0; i < 64; ++i) { energy += (double)out[i] * out[i]; samples++; } }
    }
    double rms4k = sqrt(energy / samples);
    assert(rms4k < rms200 / 8.0);

    // 1.3 kHz stays near full level: the 8th-order 1.4 kHz filter keeps the band
    // flat much closer to the 1.5 kHz Nyquist limit (the old 4th-order 1.2 kHz
    // filter lost over a third of the amplitude here).
    ds_bt_haptic_reset(&dsp);
    energy = 0; samples = 0; phase = 0;
    w = 2.0 * 3.14159265358979323846 * 1300.0 / 48000.0;
    for (int block = 0; block < 16; ++block) {
        for (int i = 0; i < DS_BT_BLOCK_FRAMES; ++i) {
            phase += w;
            float v = (float)(0.5 * sin(phase));
            stereo[2 * i] = v;
            stereo[2 * i + 1] = v;
        }
        int n = ds_bt_haptic_process(&dsp, stereo, DS_BT_BLOCK_FRAMES, 1.0f, out, DS_BT_HAPTIC_BYTES);
        assert(n == 64);
        if (block >= 4) { for (int i = 0; i < 64; ++i) { energy += (double)out[i] * out[i]; samples++; } }
    }
    double rms1300 = sqrt(energy / samples);
    assert(rms1300 > rms200 * 0.8);

    // Noise-shaped quantization keeps sub-LSB detail: a constant 1.27 LSB input
    // averages to 1.27 instead of being dead-banded to 1 by plain rounding.
    ds_bt_haptic_reset(&dsp);
    for (int i = 0; i < DS_BT_BLOCK_FRAMES; ++i) { stereo[2 * i] = 0.01f; stereo[2 * i + 1] = 0.0f; }
    for (int block = 0; block < 8; ++block)
        assert(ds_bt_haptic_process(&dsp, stereo, DS_BT_BLOCK_FRAMES, 1.0f, out, DS_BT_HAPTIC_BYTES) == 64);
    double sum = 0;
    for (int i = 0; i < 64; i += 2) { sum += out[i]; assert(out[i + 1] == 0); }
    assert(fabs(sum / 32.0 - 1.27) < 0.2);

    // Positive/negative clipping saturates at +/-127 and stays continuous.
    ds_bt_haptic_reset(&dsp);
    for (int i = 0; i < DS_BT_BLOCK_FRAMES; ++i) { stereo[2 * i] = 0.75f; stereo[2 * i + 1] = -0.75f; }
    for (int block = 0; block < 8; ++block) {
        int n = ds_bt_haptic_process(&dsp, stereo, DS_BT_BLOCK_FRAMES, 2.0f, out, DS_BT_HAPTIC_BYTES);
        assert(n == 64);
    }
    for (int i = 0; i < DS_BT_HAPTIC_BYTES; i += 2) { assert(out[i] == 127); assert(out[i + 1] == -127); }
    // Output capacity is respected.
    assert(ds_bt_haptic_process(&dsp, stereo, DS_BT_BLOCK_FRAMES, 1.0f, out, 10) == 10);
    puts("bt haptics: 8th-order 1.4 kHz LPF, noise-shaped int8, 16:1 decimation verified");
}

static void test_speaker_resample(void) {
    float in[DS_BT_BLOCK_FRAMES], out[DS_BT_OPUS_FRAMES * 2];
    for (int i = 0; i < DS_BT_BLOCK_FRAMES; ++i) in[i] = (float)i / (float)(DS_BT_BLOCK_FRAMES - 1);
    int fade = 0;
    for (int block = 0; block < 5; ++block) {
        ds_bt_resample_speaker(in, DS_BT_BLOCK_FRAMES, out, DS_BT_OPUS_FRAMES, &fade);
        for (int i = 0; i < DS_BT_OPUS_FRAMES; ++i) assert(out[2 * i] == out[2 * i + 1]);
        if (block == 0) {
            assert(fabsf(out[0]) < 1e-6f);
            assert(fabsf(out[2 * 479] - 479.0f / 1920.0f) < 1e-5f);
            assert(fade == 480);
        } else if (block == 3) {
            assert(fabsf(out[0]) < 1e-6f);
            assert(fabsf(out[2 * 240] - (240.0f / 479.0f) * (1680.0f / 1920.0f)) < 1e-4f);
            assert(fabsf(out[2 * 479] - (1919.0f / 1920.0f)) < 1e-5f);
            assert(fade == 1920);
        } else if (block == 4) {
            assert(fade == 1920);
            assert(fabsf(out[0]) < 1e-6f);
            assert(fabsf(out[2 * 240] - 240.0f / 479.0f) < 1e-4f);
            assert(fabsf(out[2 * 479] - 1.0f) < 1e-6f);
        }
    }
    puts("bt speaker: 512->480 linear resample and 1920-sample fade-in verified");
}

static void test_opus_wrapper(void) {
    DsBtOpus opus;
    uint8_t out[DS_BT_OPUS_BYTES];
    float pcm[DS_BT_OPUS_FRAMES * 2] = {0};

    fake_reset();
    assert(ds_bt_opus_open(&opus, &fake_api) == 0);
    assert(fake.creates == 1 && opus.ready && opus.encoder == fake_marker);
    assert(fake.ctl_count == 3);
    assert(fake.ctl_request[0] == 4002 && fake.ctl_value[0] == 160000);
    assert(fake.ctl_request[1] == 4006 && fake.ctl_value[1] == 0);
    assert(fake.ctl_request[2] == 4010 && fake.ctl_value[2] == 5);

    fake.encode_result = 173;
    memset(out, 0xAA, sizeof out);
    assert(ds_bt_opus_encode(&opus, pcm, out) == 0);
    for (int i = 0; i < 173; ++i) assert(out[i] == (uint8_t)(0x40 + (i & 0x3F)));
    for (int i = 173; i < DS_BT_OPUS_BYTES; ++i) assert(out[i] == 0);

    fake.encode_result = 200;
    assert(ds_bt_opus_encode(&opus, pcm, out) == 0);
    for (int i = 0; i < DS_BT_OPUS_BYTES; ++i) assert(out[i] == (uint8_t)(0x40 + (i & 0x3F)));

    fake.encode_result = -1;
    memset(out, 0xAA, sizeof out);
    assert(ds_bt_opus_encode(&opus, pcm, out) == -1);
    for (int i = 0; i < DS_BT_OPUS_BYTES; ++i) assert(out[i] == 0);

    ds_bt_opus_close(&opus);
    assert(fake.destroys == 1 && !opus.ready && opus.encoder == NULL);
    assert(ds_bt_opus_encode(&opus, pcm, out) == -1);

    fake_reset();
    fake.create_fail = 1;
    assert(ds_bt_opus_open(&opus, &fake_api) == -1);
    assert(!opus.ready && opus.encoder == NULL && fake.creates == 1 && fake.destroys == 0 && opus.last_error == -1);
    puts("bt opus: dynamic API wrapper, CBR 160 kbps setup, complexity 5, 200-byte padding verified");
}

static void fill_pcm(float *pcm4, float speaker, float left, float right) {
    for (int i = 0; i < DS_BT_BLOCK_FRAMES; ++i) {
        pcm4[4 * i] = speaker;
        pcm4[4 * i + 1] = speaker;
        pcm4[4 * i + 2] = left;
        pcm4[4 * i + 3] = right;
    }
}

static void reference_haptics(const float *pcm4, int8_t out[DS_BT_HAPTIC_BYTES]) {
    float stereo[DS_BT_BLOCK_FRAMES * 2];
    for (int i = 0; i < DS_BT_BLOCK_FRAMES; ++i) {
        stereo[2 * i] = pcm4[4 * i + 2];
        stereo[2 * i + 1] = pcm4[4 * i + 3];
    }
    DsBtHapticDsp dsp;
    ds_bt_haptic_reset(&dsp);
    assert(ds_bt_haptic_process(&dsp, stereo, DS_BT_BLOCK_FRAMES, 1.0f, out, DS_BT_HAPTIC_BYTES) == 64);
}

static void test_stream_audio_mode(void) {
    Capture cap;
    DsBtStream s;
    float pcm4[DS_BT_BLOCK_FRAMES * 4];
    int8_t expected[DS_BT_HAPTIC_BYTES];

    capture_reset(&cap);
    fake_reset();
    assert(ds_bt_stream_start_api(&s, capture_write, &cap, 1, &fake_api) == 0);
    assert(s.audio_mode == 1 && s.opus_status == 0 && s.started && s.errors == 0);
    assert(fake.creates == 1 && fake.encodes == 1 && fake.ctl_count == 3);
    assert(cap.count == 4 && cap.attempts == 4);

    // Report 0: 0x31 setup with seq 0.
    const CapturedReport *r = &cap.reports[0];
    assert(r->len == DS_BT_SETUP_BYTES && r->data[0] == 0x31 && r->data[1] == 0x00 && r->data[2] == 0x10);
    assert(r->data[3] == 0xA0 && r->data[4] == 0x80 && r->data[8] == 0x64 && r->data[10] == 0x30 && r->data[40] == 0x02);
    check_crc(r);

    // Reports 1..3: three silent lead 0x36 reports with counters 0..2 and seq 1..3.
    for (int i = 0; i < 3; ++i) {
        r = &cap.reports[1 + i];
        assert(r->len == DS_BT_AUDIO_REPORT_BYTES && r->data[0] == 0x36);
        assert(r->data[1] == (uint8_t)((i + 1) << 4) && r->data[10] == (uint8_t)i);
        for (int b = 78; b < 142; ++b) assert(r->data[b] == 0);
        for (int b = 144; b < 344; ++b) assert(r->data[b] == (uint8_t)(0x40 + ((b - 144) & 0x3F)));
        for (int b = 344; b < 394; ++b) assert(r->data[b] == 0);
        check_crc(r);
    }
    assert(s.seq == 4 && s.counter == 3 && s.blocks == 0 && s.audio_reports == 3);

    // First audio block: speaker full scale (fade-in active), asymmetric haptics.
    fill_pcm(pcm4, 1.0f, 0.5f, -0.25f);
    reference_haptics(pcm4, expected);
    assert(ds_bt_stream_send(&s, pcm4, DS_BT_BLOCK_FRAMES) == 0);
    assert(cap.count == 5 && s.blocks == 1 && s.seq == 5 && s.counter == 4 && s.fade_pos == 480);
    r = &cap.reports[4];
    assert(r->len == DS_BT_AUDIO_REPORT_BYTES && r->data[0] == 0x36);
    assert(r->data[1] == 0x40 && r->data[10] == 3 && r->data[4] == 0xFE && r->data[11] == 0x90 && r->data[12] == 63);
    assert(memcmp(r->data + 78, expected, DS_BT_HAPTIC_BYTES) == 0);
    for (int b = 144; b < 344; ++b) assert(r->data[b] == (uint8_t)(0x40 + ((b - 144) & 0x3F)));
    check_crc(r);
    assert(fabsf(fake.first) < 1e-6f);
    assert(fabsf(fake.last - 479.0f / 1920.0f) < 1e-5f);
    for (int i = 0; i < DS_BT_OPUS_FRAMES; ++i) assert(fake.pcm_copy[2 * i] == fake.pcm_copy[2 * i + 1]);

    // Blocks 2..5 walk the fade-in to completion; block 5 is unfaded.
    for (int block = 0; block < 4; ++block) {
        assert(ds_bt_stream_send(&s, pcm4, DS_BT_BLOCK_FRAMES) == 0);
        if (block == 0) assert(fabsf(fake.last - 959.0f / 1920.0f) < 1e-5f);
        if (block == 2) assert(fabsf(fake.last - 1919.0f / 1920.0f) < 1e-5f);
        if (block == 3) { assert(s.fade_pos == 1920); assert(fabsf(fake.first - 1.0f) < 1e-6f); assert(fabsf(fake.last - 1.0f) < 1e-6f); }
    }
    assert(cap.count == 9 && s.blocks == 5 && s.seq == 9 && s.counter == 8);
    for (int i = 0; i < 9; ++i) check_crc(&cap.reports[i]);

    // Sequence nibble and counter wrap independently of the block period.
    s.seq = 15;
    s.counter = 255;
    int before = cap.count;
    assert(ds_bt_stream_send(&s, pcm4, DS_BT_BLOCK_FRAMES) == 0);
    r = &cap.reports[before];
    assert(r->data[1] == 0xF0 && r->data[10] == 0xFF);
    assert(s.seq == 0 && s.counter == 0);
    check_crc(r);

    // Stop flushes four silent 0x36 reports, then closes the encoder.
    before = cap.count;
    ds_bt_stream_stop(&s, 1);
    assert(cap.count == before + 4 && fake.destroys == 1 && !s.started && !s.opus.ready);
    for (int i = 0; i < 4; ++i) {
        r = &cap.reports[before + i];
        assert(r->len == DS_BT_AUDIO_REPORT_BYTES && r->data[0] == 0x36);
        assert(r->data[1] == (uint8_t)(i << 4) && r->data[10] == (uint8_t)i);
        for (int b = 78; b < 142; ++b) assert(r->data[b] == 0);
        check_crc(r);
    }
    assert(ds_bt_stream_send(&s, pcm4, DS_BT_BLOCK_FRAMES) == -1);
    int stopped_count = cap.count;
    ds_bt_stream_stop(&s, 1);
    assert(cap.count == stopped_count);
    puts("bt stream (0x36): setup, 3 silent leads, Opus+haptics blocks, seq/counter wrap, stop flush verified");
}

static void test_stream_failures(void) {
    Capture cap;
    DsBtStream s;
    float pcm4[DS_BT_BLOCK_FRAMES * 4];
    fill_pcm(pcm4, 0.5f, 0.2f, -0.2f);

    // Setup write fails: encoder is closed, stream is not started.
    capture_reset(&cap);
    cap.fail_at = 0;
    fake_reset();
    assert(ds_bt_stream_start_api(&s, capture_write, &cap, 1, &fake_api) == -1);
    assert(cap.count == 0 && cap.attempts == 1 && s.errors == 1 && !s.started);
    assert(fake.creates == 1 && fake.destroys == 1 && s.opus.encoder == NULL);

    // Lead report write fails: no started stream, encoder cleaned up.
    capture_reset(&cap);
    cap.fail_at = 1;
    fake_reset();
    assert(ds_bt_stream_start_api(&s, capture_write, &cap, 1, &fake_api) == -1);
    assert(cap.count == 1 && cap.attempts == 2 && s.errors == 1 && !s.started);
    assert(fake.creates == 1 && fake.destroys == 1);

    // Data block write fails: reported to the caller and counted.
    capture_reset(&cap);
    fake_reset();
    assert(ds_bt_stream_start_api(&s, capture_write, &cap, 1, &fake_api) == 0);
    cap.fail_at = cap.attempts;
    assert(ds_bt_stream_send(&s, pcm4, DS_BT_BLOCK_FRAMES) == -1);
    assert(s.errors == 1 && s.blocks == 0 && s.started);
    assert(cap.count == 4);

    // Encoder failure keeps timing with a zeroed Opus frame.
    capture_reset(&cap);
    fake_reset();
    assert(ds_bt_stream_start_api(&s, capture_write, &cap, 1, &fake_api) == 0);
    fake.encode_result = -5;
    assert(ds_bt_stream_send(&s, pcm4, DS_BT_BLOCK_FRAMES) == 0);
    const CapturedReport *r = &cap.reports[4];
    assert(r->len == DS_BT_AUDIO_REPORT_BYTES);
    for (int b = 144; b < 344; ++b) assert(r->data[b] == 0);
    check_crc(r);
    ds_bt_stream_stop(&s, 0);
    assert(!s.started && fake.destroys == 1);
    puts("bt stream: write failures and encoder failures handled without corrupting state");
}

static void test_stream_fallback(void) {
    Capture cap;
    DsBtStream s;
    float pcm4[DS_BT_BLOCK_FRAMES * 4];
    int8_t expected[DS_BT_HAPTIC_BYTES];
    fill_pcm(pcm4, 0.75f, 0.4f, 0.1f);
    reference_haptics(pcm4, expected);

    // Opus unavailable: 0x32 haptics-only reports, no speaker path.
    capture_reset(&cap);
    fake_reset();
    fake.create_fail = 1;
    assert(ds_bt_stream_start_api(&s, capture_write, &cap, 1, &fake_api) == 0);
    assert(s.audio_mode == 0 && s.opus_status == -1 && s.opus_error == -1 && s.started && cap.count == 4);
    assert(cap.reports[0].len == DS_BT_SETUP_BYTES && cap.reports[0].data[0] == 0x31);
    check_crc(&cap.reports[0]);
    for (int i = 0; i < 3; ++i) {
        const CapturedReport *r = &cap.reports[1 + i];
        assert(r->len == DS_BT_HAPTIC_REPORT_BYTES && r->data[0] == 0x32);
        assert(r->data[1] == (uint8_t)((i + 1) << 4) && r->data[2] == 0x91 && r->data[3] == 4 && r->data[4] == 0x66);
        assert(r->data[5] == 127 && r->data[6] == 127 && r->data[7] == (uint8_t)i);
        assert(r->data[8] == 0x92 && r->data[9] == 64);
        for (int b = 10; b < 138; ++b) assert(r->data[b] == 0);
        check_crc(r);
    }
    assert(s.seq == 4 && s.counter == 3 && s.haptic_reports == 3 && s.blocks == 0);

    assert(ds_bt_stream_send(&s, pcm4, DS_BT_BLOCK_FRAMES) == 0);
    const CapturedReport *r = &cap.reports[4];
    assert(r->len == DS_BT_HAPTIC_REPORT_BYTES && r->data[0] == 0x32);
    assert(r->data[1] == 0x40 && r->data[7] == 3);
    assert(memcmp(r->data + 10, expected, DS_BT_HAPTIC_BYTES) == 0);
    for (int b = 74; b < 138; ++b) assert(r->data[b] == 0);
    check_crc(r);
    assert(s.blocks == 1 && s.haptic_reports == 4 && s.audio_reports == 0);

    int before = cap.count;
    ds_bt_stream_stop(&s, 1);
    assert(cap.count == before + 4 && !s.started);
    for (int i = 0; i < 4; ++i) {
        r = &cap.reports[before + i];
        assert(r->len == DS_BT_HAPTIC_REPORT_BYTES && r->data[0] == 0x32);
        assert(r->data[1] == (uint8_t)((5 + i) << 4) && r->data[7] == (uint8_t)(4 + i));
        for (int b = 10; b < 74; ++b) assert(r->data[b] == 0);
        check_crc(r);
    }

    // want_audio = 0 never touches the encoder and also uses 0x32.
    capture_reset(&cap);
    fake_reset();
    assert(ds_bt_stream_start_api(&s, capture_write, &cap, 0, &fake_api) == 0);
    assert(s.audio_mode == 0 && fake.creates == 0 && cap.count == 4);
    assert(cap.reports[1].len == DS_BT_HAPTIC_REPORT_BYTES && cap.reports[1].data[0] == 0x32);
    ds_bt_stream_stop(&s, 0);
    puts("bt stream (0x32): haptics-only fallback when Opus is unavailable verified");
}

int main(void) {
    test_crc_and_reports();
    test_haptic_dsp();
    test_speaker_resample();
    test_opus_wrapper();
    test_stream_audio_mode();
    test_stream_failures();
    test_stream_fallback();
    puts("PASS: bt_audio (0x31/0x36/0x32 protocol, DSP, Opus wrapper, fallback)");
    return 0;
}
