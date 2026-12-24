/* SPDX-License-Identifier: MIT */
#include "../../tulip/shared/display.h"
#include <assert.h>
#include <limits.h>
#include <stdlib.h>
#ifdef MODULA_DIRECT_PSRAM
#include "esp_cache.h"
#include "native_validation.h"
void lv_flush_cb_8b(lv_display_t *display, const lv_area_t *area, unsigned char *px_map);
#endif
#ifdef MODULA_REFILL_PROBE
#include "native_display_refill.h"
#include <windows.h>
#endif

enum { WIDTH = 1024, HEIGHT = 600, FRAME_BYTES = WIDTH * HEIGHT };
static unsigned allocation_calls, fail_at, live_allocations;
static uint32_t allocated_bytes, psram_bytes;
static uint8_t bounce[BOUNCE_BUFFER_SIZE_PX + 2];
static lv_point_t touch;
extern uint8_t spriteno_activated;

void *malloc_caps(uint32_t size, uint32_t flags) {
    (void)flags;
    if (++allocation_calls == fail_at) return NULL;
    void *p = malloc(size);
    assert(p);
    ++live_allocations;
    allocated_bytes += size;
    return p;
}

void *calloc_caps(uint32_t align, uint32_t count, uint32_t size, uint32_t flags) {
#ifdef MODULA_DIRECT_PSRAM
    const uint32_t expected[] = {FRAME_BYTES / 10};
#else
    const uint32_t expected[] = {FRAME_BYTES, FRAME_BYTES / 10, FRAME_BYTES};
#endif
    assert(allocation_calls < sizeof(expected) / sizeof(expected[0]));
    assert(align == 32 && count == 1 && size == expected[allocation_calls]);
    void *p = malloc_caps(size, flags);
    if (p) {
        psram_bytes += size;
        memset(p, 0, size);
    }
    return p;
}

void free_caps(void *p) {
    if (p) {
        assert(live_allocations);
        --live_allocations;
        free(p);
    }
}

int64_t get_time_us(void) { return 0; }

#ifdef MODULA_DIRECT_PSRAM
static uint8_t *driver_framebuffer;
static unsigned sync_calls, sync_bytes, fail_sync_at;
static uintptr_t sync_first, sync_end;
#ifdef MODULA_NATIVE_VALIDATION
static unsigned sync_errors;
static int64_t sync_clock;

int64_t esp_timer_get_time(void) { return sync_clock++; }
#endif

esp_err_t esp_cache_msync(void *address, size_t size, int flags) {
    uintptr_t start = (uintptr_t)address, base = (uintptr_t)driver_framebuffer;
    assert(flags == ESP_CACHE_MSYNC_FLAG_DIR_C2M && size && size <= 4096);
    assert(start % 32 == 0 && size % 32 == 0);
    assert(start >= base && start + size <= base + FRAME_BYTES);
    if (!sync_calls) sync_first = start;
    sync_end = start + size;
    sync_bytes += (unsigned)size;
    return ++sync_calls == fail_sync_at ? ESP_FAIL : ESP_OK;
}

#ifdef MODULA_NATIVE_VALIDATION
void native_validation_writeback(unsigned elapsed_us, bool success) {
    assert(elapsed_us == 1);
    if (!success) ++sync_errors;
}

void native_validation_display_flush(unsigned start_us, unsigned pixels, bool last) {
    (void)start_us;
    (void)pixels;
    (void)last;
}
#endif
#endif

#ifdef MODULA_REFILL_PROBE
static int64_t refill_clock;
static bool refill_masked;

int64_t esp_timer_get_time(void) {
    assert(!refill_masked);
    int64_t now = refill_clock;
    refill_clock += 7;
    return now;
}

uint32_t test_refill_mask(void) {
    assert(!refill_masked);
    refill_masked = true;
    return 3;
}

void test_refill_unmask(uint32_t level) {
    assert(refill_masked && level == 3);
    refill_masked = false;
}

static DWORD WINAPI fill_on_worker(void *context) {
    (void)context;
    for (unsigned i = 0; i < 4096; ++i) {
        native_display_refill(bounce + 1, 0, BOUNCE_BUFFER_SIZE_PX, NULL);
    }
    return 0;
}

static void test_timed_refills(void) {
    native_refill_stats stats;
    assert(native_display_refill_snapshot(&stats));
    assert(!stats.count && !stats.total_us && !stats.max_us && !stats.invalid);

    // Start just before the low 32-bit timer wraps. The mock panel presents
    // every chunk and then returns to the first chunk of the next frame.
    refill_clock = UINT32_MAX - 3u;
    for (int pos = 0; pos < FRAME_BYTES; pos += BOUNCE_BUFFER_SIZE_PX) {
        native_display_refill(bounce + 1, pos, BOUNCE_BUFFER_SIZE_PX, NULL);
        assert(!memcmp(bounce + 1, bg + pos, BOUNCE_BUFFER_SIZE_PX));
        assert(bounce[0] == 0xac && bounce[sizeof(bounce) - 1] == 0xac);
    }
    native_display_refill(bounce + 1, 0, BOUNCE_BUFFER_SIZE_PX, NULL);
    assert(!memcmp(bounce + 1, bg, BOUNCE_BUFFER_SIZE_PX));

    const int bad_offsets[] = {-1, 1, FRAME_BYTES - 1, FRAME_BYTES, INT_MAX};
    const int bad_lengths[] = {-1, 0, BOUNCE_BUFFER_SIZE_PX - 1, BOUNCE_BUFFER_SIZE_PX + 1};
    memset(bounce + 1, 0xbe, BOUNCE_BUFFER_SIZE_PX);
    for (unsigned i = 0; i < sizeof(bad_offsets) / sizeof(bad_offsets[0]); ++i) {
        native_display_refill(bounce + 1, bad_offsets[i], BOUNCE_BUFFER_SIZE_PX, NULL);
    }
    for (unsigned i = 0; i < sizeof(bad_lengths) / sizeof(bad_lengths[0]); ++i) {
        native_display_refill(bounce + 1, 0, bad_lengths[i], NULL);
    }
    native_display_refill(NULL, 0, BOUNCE_BUFFER_SIZE_PX, NULL);
    for (unsigned i = 1; i <= BOUNCE_BUFFER_SIZE_PX; ++i) assert(bounce[i] == 0xbe);
    assert(bounce[0] == 0xac && bounce[sizeof(bounce) - 1] == 0xac);
    assert(native_display_refill_snapshot(&stats));
    assert(stats.count == 51 && stats.total_us == 51 * 7 && stats.max_us == 7 && stats.invalid == 10);

    HANDLE writer = CreateThread(NULL, 0, fill_on_worker, NULL, 0, NULL);
    assert(writer);
    uint32_t last_count = stats.count;
    DWORD waiting;
    do {
        if (native_display_refill_snapshot(&stats)) {
            assert(stats.count >= last_count && stats.total_us == stats.count * 7u);
            assert(stats.max_us == 7 && stats.invalid == 10);
            last_count = stats.count;
        }
        waiting = WaitForSingleObject(writer, 0);
    } while (waiting == WAIT_TIMEOUT);
    assert(waiting == WAIT_OBJECT_0 && CloseHandle(writer));
    assert(native_display_refill_snapshot(&stats));
    assert(stats.count == 51 + 4096 && stats.total_us == stats.count * 7u);
}
#endif

// The viewport test feeds rasterized text directly and never sets panel clocks.
uint8_t convert_utf8_to_cp437(uint8_t c, uint32_t *esc) {
    (void)c;
    (void)esc;
    abort();
}

void unix_display_set_clock(uint8_t mhz) {
    (void)mhz;
    abort();
}

static void read_touch(lv_indev_t *input, lv_indev_data_t *data) {
    (void)input;
    data->point = touch;
    data->state = LV_INDEV_STATE_PRESSED;
}

int main(void) {
    assert(display_init());
    unsigned total_allocations = allocation_calls;
    uint32_t startup_psram = psram_bytes;
    uint32_t startup_internal = allocated_bytes - psram_bytes;
#ifdef MODULA_DIRECT_PSRAM
    assert(total_allocations == 1 && startup_psram == 61440 && startup_internal == 0);
#elif defined(MODULA_DISPLAY_NO_OVERLAYS)
    assert(total_allocations == 2 && startup_psram == 675840 && startup_internal == 0);
#else
    assert(total_allocations == 17 && startup_psram == 1290240 && startup_internal == 61136);
#endif
    display_teardown();
    assert(!live_allocations);
    for (fail_at = 1; fail_at <= total_allocations; ++fail_at) {
        allocation_calls = 0;
        assert(!display_init());
        assert(!live_allocations && !bg && !bg_tfb);
    }
    allocation_calls = fail_at = 0;
    assert(display_init());
#ifdef MODULA_DIRECT_PSRAM
    driver_framebuffer = _aligned_malloc(FRAME_BYTES, 32);
    assert(driver_framebuffer && !bg);
    assert(!display_bind_scanout_buffer(NULL));
    assert(!display_bind_scanout_buffer(driver_framebuffer + 1) && !sync_calls);
    fail_sync_at = 4;
    assert(!display_bind_scanout_buffer(driver_framebuffer));
    assert(display_scanout_failed() && bg == driver_framebuffer && sync_calls == fail_sync_at);
#ifdef MODULA_NATIVE_VALIDATION
    assert(sync_errors == 1);
#endif
    // App cleanup never frees or clears the panel's borrowed surface.
    display_teardown();
    assert(!live_allocations && bg == driver_framebuffer);
    bg = NULL; // Mock successful panel deletion.
    allocation_calls = fail_sync_at = sync_calls = sync_bytes = 0;
    assert(display_init() && display_bind_scanout_buffer(driver_framebuffer));
    assert(!display_scanout_failed() && !display_bind_scanout_buffer(driver_framebuffer));
    assert(sync_calls == 150 && sync_bytes == FRAME_BYTES);
    assert(sync_first == (uintptr_t)driver_framebuffer && sync_end == sync_first + FRAME_BYTES);
    sync_calls = sync_bytes = 0;
#endif

    lv_init();
    lv_display_t *display = display_create_lvgl();
    assert(display);
    assert(lv_display_get_horizontal_resolution(display) == WIDTH);
    assert(lv_display_get_vertical_resolution(display) == HEIGHT);
    assert(lv_display_get_physical_horizontal_resolution(display) == WIDTH);
    assert(lv_display_get_physical_vertical_resolution(display) == HEIGHT);
    assert(lv_display_get_color_format(display) == LV_COLOR_FORMAT_RGB332);
    assert(lv_display_get_buf_active(display)->data_size == FRAME_BYTES / 10);
    lv_obj_set_style_bg_color(lv_display_get_screen_active(display), lv_color_make(255, 0, 0), 0);
    lv_refr_now(display);
    for (int pixel = 0; pixel < FRAME_BYTES; ++pixel) assert(bg[pixel] == 0xe0);
#ifdef MODULA_DIRECT_PSRAM
    assert(sync_bytes == FRAME_BYTES && sync_end == (uintptr_t)bg + FRAME_BYTES);
    sync_calls = sync_bytes = 0;
#endif

    lv_obj_t *corner = lv_obj_create(lv_display_get_screen_active(display));
    lv_obj_remove_style_all(corner);
    lv_obj_set_size(corner, 3, 2);
    lv_obj_set_pos(corner, WIDTH - 3, HEIGHT - 2);
    lv_obj_set_style_bg_color(corner, lv_color_make(0, 255, 0), 0);
    lv_obj_set_style_bg_opa(corner, LV_OPA_COVER, 0);
    lv_refr_now(display);
    for (int y = HEIGHT - 2; y < HEIGHT; ++y) {
        assert(bg[y * WIDTH + WIDTH - 4] == 0xe0);
        for (int x = WIDTH - 3; x < WIDTH; ++x) assert(bg[y * WIDTH + x] == 0x1c);
    }
    assert(bg[(HEIGHT - 3) * WIDTH + WIDTH - 1] == 0xe0);
#ifdef MODULA_DIRECT_PSRAM
    // Object creation can invalidate its old area too. Replay the exact
    // corner rectangle to check the cache range independently.
    lv_area_t corner_area = { .x1 = WIDTH - 3, .y1 = HEIGHT - 2,
                              .x2 = WIDTH - 1, .y2 = HEIGHT - 1 };
    uint8_t corner_pixels[] = {0x1c, 0x1c, 0x1c, 0x1c, 0x1c, 0x1c};
    sync_calls = sync_bytes = 0;
    lv_flush_cb_8b(display, &corner_area, corner_pixels);
    assert(sync_bytes == 64 && sync_calls == 2);
    assert(sync_first == (uintptr_t)bg + FRAME_BYTES - WIDTH - 32);
    assert(sync_end == (uintptr_t)bg + FRAME_BYTES);
#endif

    lv_indev_t *input = lv_indev_create();
    lv_indev_set_type(input, LV_INDEV_TYPE_POINTER);
    lv_indev_set_display(input, display);
    lv_indev_set_read_cb(input, read_touch);
    const lv_point_t corners[] = {{0, 0}, {WIDTH - 1, 0}, {0, HEIGHT - 1}, {WIDTH - 1, HEIGHT - 1}};
    for (unsigned i = 0; i < sizeof(corners) / sizeof(corners[0]); ++i) {
        touch = corners[i];
        lv_indev_read(input);
        lv_point_t result;
        lv_indev_get_point(input, &result);
        assert(result.x == touch.x && result.y == touch.y);
    }

    for (int y = 0; y < HEIGHT; ++y) memset(bg + y * WIDTH, y % 251, WIDTH);
    bounce[0] = bounce[sizeof(bounce) - 1] = 0xac;
    for (int pos = 0; pos < FRAME_BYTES; pos += BOUNCE_BUFFER_SIZE_PX) {
#ifdef MODULA_BACKGROUND_REFILL
        assert(display_bounce_background(bounce + 1, pos, BOUNCE_BUFFER_SIZE_PX));
#else
        assert(!display_bounce_empty(bounce + 1, pos, BOUNCE_BUFFER_SIZE_PX, NULL));
#endif
        assert(!memcmp(bounce + 1, bg + pos, BOUNCE_BUFFER_SIZE_PX));
        assert(bounce[0] == 0xac && bounce[sizeof(bounce) - 1] == 0xac);
    }
#ifdef MODULA_BACKGROUND_REFILL
    assert(!display_bounce_background(bounce + 1, -1, BOUNCE_BUFFER_SIZE_PX));
    assert(!display_bounce_background(bounce + 1, FRAME_BYTES, BOUNCE_BUFFER_SIZE_PX));
    assert(!display_bounce_background(bounce + 1, 0, BOUNCE_BUFFER_SIZE_PX + 1));
    assert(!display_bounce_background(NULL, 0, BOUNCE_BUFFER_SIZE_PX));
    assert(!memcmp(bounce + 1, bg + FRAME_BYTES - BOUNCE_BUFFER_SIZE_PX, BOUNCE_BUFFER_SIZE_PX));
#endif
#ifdef MODULA_REFILL_PROBE
    test_timed_refills();
#endif

#ifdef MODULA_DISPLAY_NO_OVERLAYS
    assert(!bg_tfb && !TFB_pxlen && !TFB && !TFBf && !TFBfg && !TFBbg);
    assert(!sprite_ram && !sprite_ids && !sprite_x_px && !sprite_y_px &&
           !sprite_w_px && !sprite_h_px && !sprite_mem && !sprite_vis);
    uint8_t overlay_input[] = {255, 255, 255, 255};
    display_tfb_str(overlay_input, sizeof(overlay_input), 0, 0, 0);
    display_tfb_update(-1);
    display_tfb_new_row();
    display_reset_tfb();
    display_load_sprite_raw(0, sizeof(overlay_input), overlay_input);
    display_load_sprite_rgba(0, sizeof(overlay_input), overlay_input);
    display_reset_sprites();
    assert(display_tfb_visible_cols() == 0 && display_tfb_visible_rows() == 0);
    assert(collide_mask_get(0, 1) == 0 && !tfb_active && !spriteno_activated);
    assert(allocation_calls == total_allocations && live_allocations == total_allocations);

    // Dormant overlay flags cannot enable composition in this profile.
    tfb_active = spriteno_activated = 1;
    display_bounce_empty(bounce + 1, FRAME_BYTES - BOUNCE_BUFFER_SIZE_PX,
                         BOUNCE_BUFFER_SIZE_PX, NULL);
    assert(!memcmp(bounce + 1, bg + FRAME_BYTES - BOUNCE_BUFFER_SIZE_PX, BOUNCE_BUFFER_SIZE_PX));
#else
    // Text on the last row and a sprite clipped at the bottom-right corner.
    tfb_active = 1;
    TFB_pxlen[HEIGHT - 1] = 1;
    bg_tfb[FRAME_BYTES - WIDTH] = 0xc1;
    spriteno_activated = 1;
    sprite_vis[0] = SPRITE_IS_SPRITE;
    sprite_x_px[0] = WIDTH - 1;
    sprite_y_px[0] = HEIGHT - 1;
    sprite_w_px[0] = sprite_h_px[0] = 2;
    memset(sprite_ram, 0xd2, 4);
    assert(!display_bounce_empty(bounce + 1, FRAME_BYTES - BOUNCE_BUFFER_SIZE_PX,
                                BOUNCE_BUFFER_SIZE_PX, NULL));
    assert(bounce[1 + BOUNCE_BUFFER_SIZE_PX - WIDTH] == 0xc1);
    assert(bounce[BOUNCE_BUFFER_SIZE_PX] == 0xd2);
#endif
    assert(bounce[0] == 0xac && bounce[sizeof(bounce) - 1] == 0xac);

#ifdef MODULA_REFILL_PROBE
    native_display_refill(bounce + 1, FRAME_BYTES - BOUNCE_BUFFER_SIZE_PX,
                          BOUNCE_BUFFER_SIZE_PX, NULL);
#ifdef MODULA_BACKGROUND_REFILL
    assert(!memcmp(bounce + 1, bg + FRAME_BYTES - BOUNCE_BUFFER_SIZE_PX, BOUNCE_BUFFER_SIZE_PX));
#else
    assert(bounce[1 + BOUNCE_BUFFER_SIZE_PX - WIDTH] == 0xc1);
    assert(bounce[BOUNCE_BUFFER_SIZE_PX] == 0xd2);
#endif
    assert(bounce[0] == 0xac && bounce[sizeof(bounce) - 1] == 0xac);
#endif

#ifdef MODULA_DIRECT_PSRAM
    fail_sync_at = sync_calls + 1;
    lv_obj_set_style_bg_color(corner, lv_color_make(0, 0, 255), 0);
    lv_refr_now(display);
    assert(display_scanout_failed() && sync_calls == fail_sync_at);
#ifdef MODULA_NATIVE_VALIDATION
    assert(sync_errors == 2);
#endif
#endif
    lv_deinit();
    display_teardown();
    assert(!live_allocations);
#ifdef MODULA_DIRECT_PSRAM
    assert(bg == driver_framebuffer);
    bg = NULL;
    _aligned_free(driver_framebuffer);
#endif
    printf("Native viewport passed, including %u allocation failure points. Payload internal=%u PSRAM=%u\n",
           total_allocations, (unsigned)startup_internal, (unsigned)startup_psram);
    return 0;
}
