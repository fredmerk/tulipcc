/* SPDX-License-Identifier: MIT */
/* Host harness for the extracted, verified SDK functions. */
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef int esp_err_t;
enum { ESP_OK, ESP_ERR_NO_MEM, ESP_ERR_INVALID_ARG, ESP_ERR_INVALID_STATE };
enum { I2S_DIR_TX, I2S_DIR_RX, I2S_CHAN_STATE_REGISTER, I2S_CHAN_STATE_READY };
enum { I2S_COMM_MODE_STD, ESP_PM_APB_FREQ_MAX };
#define I2S_DMA_BUFFER_MAX_SIZE 4095
#define I2S_MEM_ALLOC_CAPS 1
#define I2S_INTR_ALLOC_FLAGS 0
#define CONFIG_PM_ENABLE 1
#define portMAX_DELAY UINT32_MAX
#define I2S_NULL_POINTER_CHECK(tag, ptr) do { if (!(ptr)) return ESP_ERR_INVALID_ARG; } while (0)
#define ESP_RETURN_ON_FALSE(cond, code, ...) do { if (!(cond)) return (code); } while (0)
#define ESP_GOTO_ON_FALSE(cond, code, label, ...) do { if (!(cond)) { ret = (code); goto label; } } while (0)
#define ESP_GOTO_ON_ERROR(expr, label, ...) do { ret = (expr); if (ret != ESP_OK) goto label; } while (0)
#define ESP_LOGV(...)
#define ESP_LOGD(...)
#define STAILQ_NEXT(desc, field) ((desc)->next)

typedef struct descriptor {
    unsigned owner, eof, sosf, length, size, offset;
    uint8_t *buf;
    struct descriptor *next;
} lldesc_t;
typedef struct {
    struct { unsigned data_bit_width; } slot_cfg;
    struct { unsigned clk_src; } clk_cfg;
    struct { unsigned dummy; } gpio_cfg;
} i2s_std_config_t;
typedef int esp_pm_lock_type_t;
typedef struct channel {
    struct {
        lldesc_t **desc;
        uint8_t **bufs;
        unsigned desc_num, buf_size;
    } dma;
    int dir, state, mode, mutex;
    void *mode_info, *pm_lock, *dma_chan;
} *i2s_chan_handle_t;

static unsigned attempt, fail_at, live;
static bool fail_pm;

static void *tracked_calloc(size_t num, size_t size) {
    if (++attempt == fail_at) return NULL;
    void *ptr = calloc(num, size);
    assert(ptr);
    ++live;
    return ptr;
}

static void tracked_free(void *ptr) {
    if (ptr) {
        assert(live);
        --live;
        free(ptr);
    }
}

static void *heap_caps_calloc(size_t num, size_t size, unsigned caps) {
    (void)caps;
    return tracked_calloc(num, size);
}
static void *i2s_dma_calloc(i2s_chan_handle_t handle, size_t num, size_t size) {
    (void)handle;
    return tracked_calloc(num, size);
}

/* The host exercises TX allocation; RX's EOF register write is mocked. */
#define i2s_ll_rx_set_eof_num(...) ((void)0)
static bool mutex_held;
static void xSemaphoreTake(int mutex, unsigned ticks) {
    (void)mutex; (void)ticks;
    assert(!mutex_held);
    mutex_held = true;
}
static unsigned mutex_releases;
static void xSemaphoreGive(int mutex) {
    (void)mutex;
    assert(mutex_held);
    mutex_held = false;
    ++mutex_releases;
}
static esp_err_t i2s_std_set_slot(i2s_chan_handle_t handle, const void *cfg) {
    (void)handle; (void)cfg; return ESP_OK;
}
static esp_err_t i2s_std_set_clock(i2s_chan_handle_t handle, const void *cfg) {
    (void)handle; (void)cfg; return ESP_OK;
}
static esp_err_t i2s_std_set_gpio(i2s_chan_handle_t handle, const void *cfg) {
    (void)handle; (void)cfg; return ESP_OK;
}
/* The SDK error path keeps this interrupt/DMA channel until i2s_del_channel(),
 * so a second initialization of the same handle would acquire another one. */
static esp_err_t i2s_init_dma_intr(i2s_chan_handle_t handle, unsigned flags) {
    (void)flags;
    assert(!handle->dma_chan);
    handle->dma_chan = tracked_calloc(1, 1);
    return ESP_OK;
}
static esp_err_t esp_pm_lock_create(esp_pm_lock_type_t type, int arg,
                                   const char *name, void **lock) {
    (void)type; (void)arg;
    assert(!strcmp(name, "i2s_driver"));
    if (fail_pm) return ESP_ERR_NO_MEM;
    *lock = tracked_calloc(1, 1);
    return ESP_OK;
}

#define calloc tracked_calloc
#define free tracked_free
#include "i2s_functions.inc"
#undef calloc
#undef free

static void assert_empty(i2s_chan_handle_t channel) {
    assert(!channel->dma.desc && !channel->dma.bufs);
    assert(channel->dma.buf_size == 0);
    assert(live == 0);
}

/* Releases what standard-mode initialization acquired, as i2s_del_channel() does. */
static void delete_channel(i2s_chan_handle_t channel) {
    tracked_free(channel->mode_info);
    tracked_free(channel->pm_lock);
    tracked_free(channel->dma_chan);
    assert(i2s_free_dma_desc(channel) == ESP_OK);
    memset(channel, 0, sizeof(*channel));
}

int main(void) {
    struct channel channel = { .dir = I2S_DIR_TX };
    for (unsigned failure = 1; failure <= 14; ++failure) {
        attempt = 0;
        fail_at = failure;
        assert(i2s_alloc_dma_desc(&channel, 6, 2048) == ESP_ERR_NO_MEM);
        assert(attempt == failure);
        assert_empty(&channel);
        assert(i2s_free_dma_desc(&channel) == ESP_OK);
        assert_empty(&channel);
        fail_at = 0;
        assert(i2s_alloc_dma_desc(&channel, 6, 2048) == ESP_OK);
        assert(live == 14 && channel.dma.buf_size == 2048);
        assert(i2s_free_dma_desc(&channel) == ESP_OK);
        assert_empty(&channel);
    }
    /* Independent pointer tables must be safe in either partial state. */
    channel.dma.desc = tracked_calloc(6, sizeof(*channel.dma.desc));
    assert(i2s_free_dma_desc(&channel) == ESP_OK);
    assert_empty(&channel);
    channel.dma.bufs = tracked_calloc(6, sizeof(*channel.dma.bufs));
    assert(i2s_free_dma_desc(&channel) == ESP_OK);
    assert_empty(&channel);
    puts("14 DMA allocation failures, independent NULL cleanup, retry and teardown passed");

    i2s_std_config_t config = {0};
    struct channel failed = { .dir = I2S_DIR_TX, .state = I2S_CHAN_STATE_REGISTER };
    fail_pm = true;
    assert(i2s_channel_init_std_mode(&failed, &config) == ESP_ERR_NO_MEM);
    assert(mutex_releases == 1 && !mutex_held);
    assert(failed.state == I2S_CHAN_STATE_REGISTER && !failed.pm_lock && failed.dma_chan);
    delete_channel(&failed);
    assert(!live);
    // Retry on a newly created channel, as the target test and AMY require.
    fail_pm = false;
    struct channel fresh = { .dir = I2S_DIR_TX, .state = I2S_CHAN_STATE_REGISTER };
    assert(i2s_channel_init_std_mode(&fresh, &config) == ESP_OK);
    assert(mutex_releases == 2 && !mutex_held && fresh.state == I2S_CHAN_STATE_READY);
    assert(fresh.pm_lock && fresh.dma_chan);
    delete_channel(&fresh);
    assert(!live);
    puts("PM allocation failure returns OOM and releases the mutex; deletion and a new channel succeed");
    return 0;
}
