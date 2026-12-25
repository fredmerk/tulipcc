/* SPDX-License-Identifier: MIT */
#include <assert.h>

/* The runner uses the real patched glue with Miniaudio's implementation omitted. */
#include "win_miniaudio_lifecycle_glue.c"

global_state_t amy_global;
output_sample_type *amy_in_block;

static enum { NO_FAILURE, DEVICE_INIT_FAILURE, DEVICE_START_FAILURE } failure;
/* A: allocate, C: open context, Q: enumerate, I: open device, S: start,
 * D: close device, X: close context, F: free. */
static char calls[16];
static size_t call_count;
static void *allocation;

static void record(char call) {
    assert(!amy_global.running);
    assert(call_count < sizeof(calls) - 1);
    calls[call_count++] = call;
    calls[call_count] = '\0';
}

void *malloc_caps(uint32_t size, uint32_t flags) {
    record('A');
    assert(!allocation);
    allocation = malloc(size);
    assert(allocation);
    return allocation;
}

void __real_free(void *ptr);
void __wrap_free(void *ptr) {
    record('F');
    assert(allocation && ptr == allocation);
    __real_free(ptr);
    allocation = NULL;
}

static HANDLE WINAPI unexpected_helper(LPSECURITY_ATTRIBUTES attributes, SIZE_T stack_size,
                                        LPTHREAD_START_ROUTINE entry, LPVOID arg,
                                        DWORD flags, LPDWORD id) {
    assert(!"The backend glue must not create a helper thread");
    return NULL;
}

HANDLE (WINAPI *__wrap___imp_CreateThread)(LPSECURITY_ATTRIBUTES, SIZE_T, LPTHREAD_START_ROUTINE,
                                           LPVOID, DWORD, LPDWORD) = unexpected_helper;

int16_t *amy_simple_fill_buffer(void) {
    assert(!"The device stub must not invoke rendering");
    return NULL;
}

ma_result ma_context_init(const ma_backend backends[], ma_uint32 count,
                          const ma_context_config *config, ma_context *ctx) {
    record('C');
    assert(ctx == &context);
    return MA_SUCCESS;
}

ma_result ma_context_get_devices(ma_context *ctx, ma_device_info **playback, ma_uint32 *playback_count,
                                 ma_device_info **capture, ma_uint32 *capture_count) {
    static ma_device_info playback_device, capture_device;
    record('Q');
    assert(ctx == &context);
    *playback = &playback_device;
    *capture = &capture_device;
    *playback_count = *capture_count = 1;
    return MA_SUCCESS;
}

ma_device_config ma_device_config_init(ma_device_type type) {
    return (ma_device_config){.deviceType = type};
}

ma_result ma_device_init(ma_context *ctx, const ma_device_config *config, ma_device *dev) {
    record('I');
    assert(ctx == &context && dev == &device);
    assert(config->deviceType == ma_device_type_duplex && config->dataCallback == data_callback);
    if (failure == DEVICE_INIT_FAILURE) return MA_ERROR;
    dev->playback.internalPeriodSizeInFrames = AMY_BLOCK_SIZE;
    return MA_SUCCESS;
}

ma_result ma_device_start(ma_device *dev) {
    record('S');
    assert(dev == &device);
    return failure == DEVICE_START_FAILURE ? MA_ERROR : MA_SUCCESS;
}

void ma_device_uninit(ma_device *dev) {
    record('D');
    assert(dev == &device && allocation);
}

ma_result ma_context_uninit(ma_context *ctx) {
    record('X');
    assert(ctx == &context && allocation);
    return MA_SUCCESS;
}

static void expect_stopped(const char *sequence) {
    assert(!amy_global.running && !leftover_buf && !allocation);
    assert(strcmp(calls, sequence) == 0);
}

int main(void) {
    amy_global.config.features.audio_in = 1;

    miniaudio_start();
    assert(strcmp(calls, "ACQIS") == 0 && amy_global.running && leftover_buf == allocation);
    miniaudio_stop();
    expect_stopped("ACQISDXF");
    miniaudio_stop();
    expect_stopped("ACQISDXF");

    call_count = 0;
    failure = DEVICE_INIT_FAILURE;
    miniaudio_start();
    expect_stopped("ACQIXF");
    miniaudio_stop();
    expect_stopped("ACQIXF");

    call_count = 0;
    failure = DEVICE_START_FAILURE;
    miniaudio_start();
    expect_stopped("ACQISDXF");
    miniaudio_stop();
    expect_stopped("ACQISDXF");

    failure = NO_FAILURE;
    for (int attempt = 0; attempt < 2; attempt++) {
        call_count = 0;
        miniaudio_start();
        assert(strcmp(calls, "ACQIS") == 0 && amy_global.running);
        miniaudio_stop();
        expect_stopped("ACQISDXF");
    }
    puts("Windows Miniaudio startup, partial failure, shutdown and restart passed");
    return 0;
}
