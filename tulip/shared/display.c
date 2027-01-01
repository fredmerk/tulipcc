#include "display.h"
#include "keyscan.h"
#ifdef MODULA_NATIVE_QUALIFICATION
#include "native_qualification.h"
#endif
#ifdef MODULA_NATIVE_VALIDATION
#include "esp_timer.h"
#include "native_validation.h"
#endif
#ifdef MODULA_REFILL_PROBE
#include "esp_attr.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "native_display_refill.h"
#endif
#ifdef MODULA_DIRECT_PSRAM
#include "esp_cache.h"
#include "sdkconfig.h"
#endif
#ifndef MODULA_NATIVE_LVGL
#include "ui.h"
#endif
uint8_t bg_pal_color;
uint8_t tfb_fg_pal_color;
uint8_t tfb_bg_pal_color;
uint8_t ansi_active_bg_color; 
uint8_t ansi_active_fg_color; 
int16_t ansi_active_format;

int16_t last_touch_x[3];
int16_t last_touch_y[3];
uint8_t touch_held;

#ifdef ESP_PLATFORM
uint8_t mouse_pointer_status = 0;
#endif
uint8_t tfb_y_row; 
uint8_t tfb_x_col;
int32_t vsync_count;
uint8_t brightness;
float reported_fps;
float reported_gpu_usage;

// One bit per unordered pair. Touch uses the final sprite ID, so a
// touch on that sprite can also write the bit immediately past the pairs.
enum { COLLISION_PAIRS = SPRITES * (SPRITES - 1) / 2,
       COLLISION_BYTES = COLLISION_PAIRS / 8 + 1 };
uint8_t *collision_bitfield;
// RAM for sprites and background FB
uint8_t *sprite_ram; // in IRAM
uint8_t * bg; // in SPIRAM
uint8_t * bg_tfb;

uint8_t * sprite_ids;
uint16_t *sprite_x_px;//[SPRITES]; 
uint16_t *sprite_y_px;//[SPRITES]; 
uint16_t *sprite_w_px;//[SPRITES]; 
uint16_t *sprite_h_px;//[SPRITES]; 
uint8_t *sprite_vis;//[SPRITES];
uint32_t *sprite_mem;//[SPRITES];

// LVGL renders into this small band buffer (PARTIAL mode); lv_flush_cb_8b blits
// each finished band into bg. LVGL can't render directly into bg: on hardware the
// RGB panel scans bg out continuously, so mid-render widget states would be
// visible as flicker.
uint8_t * lv_buf;
#define LV_BUF_BYTES (((H_RES+OFFSCREEN_X_PX)*(V_RES+OFFSCREEN_Y_PX)*BYTES_PER_PIXEL)/10)

#ifdef MODULA_NATIVE_LVGL
_Static_assert(BYTES_PER_PIXEL == 1, "Native LCD bounce rows must be RGB332");
_Static_assert(BOUNCE_BUFFER_SIZE_PX % H_RES == 0 &&
               BOUNCE_BUFFER_SIZE_PX / H_RES <= UINT8_MAX &&
               (H_RES * V_RES) % BOUNCE_BUFFER_SIZE_PX == 0,
               "Native LCD bounce chunks must contain whole rows and divide the frame");
#endif

// The background pixel at (x, y). Rows are (H_RES+OFFSCREEN_X_PX) pixels wide; callers check the bounds.
#define BG_PIXEL(x, y) bg[(((y)*(H_RES+OFFSCREEN_X_PX) + (x))*BYTES_PER_PIXEL)]

uint8_t *TFB;//[TFB_ROWS][TFB_COLS];
uint8_t *TFBfg;//[TFB_ROWS][TFB_COLS];
uint8_t *TFBbg;//[TFB_ROWS][TFB_COLS];
uint8_t *TFBf;//[TFB_ROWS][TFB_COLS];
uint16_t *TFB_pxlen;
#ifndef MODULA_NATIVE_LVGL
int16_t lvgl_is_repl = 0;
int16_t *x_offsets;//[V_RES];
int16_t *y_offsets;//[V_RES];
int16_t *x_speeds;//[V_RES];
int16_t *y_speeds;//[V_RES];

uint32_t **bg_lines;//[V_RES];
#endif

// Defaults for runtime display params
uint16_t PIXEL_CLOCK_MHZ = DEFAULT_PIXEL_CLOCK_MHZ;
uint8_t tfb_active = 1;
uint8_t gpu_log = 0;
uint8_t tfb_font = TFB_FONT_8X12;

// The startup profile is fixed by the image. Void overlay APIs ignore
// requests when there is no overlay storage; overlay queries return zero.
#ifdef MODULA_DISPLAY_NO_OVERLAYS
static const bool display_overlays_enabled = false;
#else
static const bool display_overlays_enabled = true;
#endif

static inline uint8_t tfb_font_width_current(void) {
    if(tfb_font == TFB_FONT_PORTFOLIO) return 6;
    if(tfb_font == TFB_FONT_12X16) return 12;
    return 8;
}

static inline uint8_t tfb_font_height_current(void) {
    if(tfb_font == TFB_FONT_PORTFOLIO) return 8;
    if(tfb_font == TFB_FONT_12X16) return 16;
    return 12;
}

uint8_t display_tfb_visible_cols(void) {
    if (!display_overlays_enabled) return 0;
    uint8_t cols = H_RES / tfb_font_width_current();
    return MIN(cols, TFB_COLS);
}

uint8_t display_tfb_visible_rows(void) {
    if (!display_overlays_enabled) return 0;
    uint8_t rows = V_RES / tfb_font_height_current();
    return MIN(rows, TFB_ROWS);
}

// lookup table for Tulip's "pallete" to the 16-bit colorspace needed by LVGL and T-deck

const uint16_t rgb332_rgb565_i[256] = {
    0x0000, 0x0a00, 0x1500, 0x1f00, 0x2001, 0x2a01, 0x3501, 0x3f01, 
    0x4002, 0x4a02, 0x5502, 0x5f02, 0x6003, 0x6a03, 0x7503, 0x7f03, 
    0x8004, 0x8a04, 0x9504, 0x9f04, 0xa005, 0xaa05, 0xb505, 0xbf05, 
    0xc006, 0xca06, 0xd506, 0xdf06, 0xe007, 0xea07, 0xf507, 0xff07, 
    0x0020, 0x0a20, 0x1520, 0x1f20, 0x2021, 0x2a21, 0x3521, 0x3f21, 
    0x4022, 0x4a22, 0x5522, 0x5f22, 0x6023, 0x6a23, 0x7523, 0x7f23, 
    0x8024, 0x8a24, 0x9524, 0x9f24, 0xa025, 0xaa25, 0xb525, 0xbf25, 
    0xc026, 0xca26, 0xd526, 0xdf26, 0xe027, 0xea27, 0xf527, 0xff27, 
    0x0048, 0x0a48, 0x1548, 0x1f48, 0x2049, 0x2a49, 0x3549, 0x3f49, 
    0x404a, 0x4a4a, 0x554a, 0x5f4a, 0x604b, 0x6a4b, 0x754b, 0x7f4b, 
    0x804c, 0x8a4c, 0x954c, 0x9f4c, 0xa04d, 0xaa4d, 0xb54d, 0xbf4d, 
    0xc04e, 0xca4e, 0xd54e, 0xdf4e, 0xe04f, 0xea4f, 0xf54f, 0xff4f, 
    0x0068, 0x0a68, 0x1568, 0x1f68, 0x2069, 0x2a69, 0x3569, 0x3f69, 
    0x406a, 0x4a6a, 0x556a, 0x5f6a, 0x606b, 0x6a6b, 0x756b, 0x7f6b, 
    0x806c, 0x8a6c, 0x956c, 0x9f6c, 0xa06d, 0xaa6d, 0xb56d, 0xbf6d, 
    0xc06e, 0xca6e, 0xd56e, 0xdf6e, 0xe06f, 0xea6f, 0xf56f, 0xff6f, 
    0x0090, 0x0a90, 0x1590, 0x1f90, 0x2091, 0x2a91, 0x3591, 0x3f91, 
    0x4092, 0x4a92, 0x5592, 0x5f92, 0x6093, 0x6a93, 0x7593, 0x7f93, 
    0x8094, 0x8a94, 0x9594, 0x9f94, 0xa095, 0xaa95, 0xb595, 0xbf95, 
    0xc096, 0xca96, 0xd596, 0xdf96, 0xe097, 0xea97, 0xf597, 0xff97, 
    0x00b0, 0x0ab0, 0x15b0, 0x1fb0, 0x20b1, 0x2ab1, 0x35b1, 0x3fb1, 
    0x40b2, 0x4ab2, 0x55b2, 0x5fb2, 0x60b3, 0x6ab3, 0x75b3, 0x7fb3, 
    0x80b4, 0x8ab4, 0x95b4, 0x9fb4, 0xa0b5, 0xaab5, 0xb5b5, 0xbfb5, 
    0xc0b6, 0xcab6, 0xd5b6, 0xdfb6, 0xe0b7, 0xeab7, 0xf5b7, 0xffb7, 
    0x00d8, 0x0ad8, 0x15d8, 0x1fd8, 0x20d9, 0x2ad9, 0x35d9, 0x3fd9, 
    0x40da, 0x4ada, 0x55da, 0x5fda, 0x60db, 0x6adb, 0x75db, 0x7fdb, 
    0x80dc, 0x8adc, 0x95dc, 0x9fdc, 0xa0dd, 0xaadd, 0xb5dd, 0xbfdd, 
    0xc0de, 0xcade, 0xd5de, 0xdfde, 0xe0df, 0xeadf, 0xf5df, 0xffdf, 
    0x00f8, 0x0af8, 0x15f8, 0x1ff8, 0x20f9, 0x2af9, 0x35f9, 0x3ff9, 
    0x40fa, 0x4afa, 0x55fa, 0x5ffa, 0x60fb, 0x6afb, 0x75fb, 0x7ffb, 
    0x80fc, 0x8afc, 0x95fc, 0x9ffc, 0xa0fd, 0xaafd, 0xb5fd, 0xbffd, 
    0xc0fe, 0xcafe, 0xd5fe, 0xdffe, 0xe0ff, 0xeaff, 0xf5ff, 0xffff 
};



uint8_t check_dim_xy(uint16_t x, uint16_t y) {
    if(x >= OFFSCREEN_X_PX + H_RES || y >= OFFSCREEN_Y_PX+V_RES) return 0;
    return 1;
}

uint8_t check_dim_xywh(uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
    // Keep exclusive ends wide. Narrowing the last pixel to uint16_t can wrap.
    return w && h && (uint32_t)x + w <= H_RES + OFFSCREEN_X_PX &&
           (uint32_t)y + h <= V_RES + OFFSCREEN_Y_PX;
}

// RRRGGGBB -> 
void unpack_rgb_332_repeat(uint8_t px0, uint8_t *r, uint8_t *g, uint8_t *b) {
    *r=0; *g=0; *b=0;
    *r = (px0 & 0xe0) | ((px0 & 0xe0)>>3) | ((px0&0xc0)>>6);
    *g = ((px0 & 0x1c) << 3) | (px0 & 0x1c) | ((px0&0x18) >> 3); 
    *b = (px0 & 0x03) | ((px0 & 0x03) << 2) | ((px0 & 0x03) << 4) | ((px0 & 0x03) << 6);
}

// Given a single uint (0-255 for RGB332, 0-65535 for RGB565), return r, g, b
void unpack_pal_idx(uint16_t pal_idx, uint8_t *r, uint8_t *g, uint8_t *b) {
    unpack_rgb_332_repeat(pal_idx & 0xff, r, g, b);
}

// Given an ansi pal index (0-255 right now), return r g b
void unpack_ansi_idx(uint8_t ansi_idx, uint8_t *r, uint8_t *g, uint8_t *b) {
    unpack_rgb_332_repeat(ansi_idx, r, g, b);
}

// Return a packed 8-bit number for RRRGGGBB
uint8_t color_332(uint8_t red, uint8_t green, uint8_t blue) {
    uint8_t ret = 0;
    ret |= (red&0xe0);
    ret |= (green&0xe0) >> 3;
    ret |= (blue&0xc0) >> 6;
    return ret;
}


// RRRRRGGG GGGBBBBB -> RRRGGGBB
// >> 6

uint8_t rgb565to332(uint16_t rgb565) {
    return (rgb565 >> 6 & 0xe0)  | (rgb565 >> 6 & 0x1c) | (rgb565 >> 3 & 0x3);
}

uint8_t spriteno_activated;

bool display_frame_done_generic() {
#ifndef MODULA_NATIVE_LVGL
    // Update the scroll
    for(uint16_t i=0;i<V_RES;i++) {
        x_offsets[i] = x_offsets[i] + x_speeds[i];
        y_offsets[i] = y_offsets[i] + y_speeds[i];
        x_offsets[i] = x_offsets[i] % (H_RES+OFFSCREEN_X_PX);
        y_offsets[i] = y_offsets[i] % (V_RES+OFFSCREEN_Y_PX);
        bg_lines[i] = (uint32_t*)&bg[(H_RES+OFFSCREEN_X_PX)*BYTES_PER_PIXEL*y_offsets[i] + x_offsets[i]*BYTES_PER_PIXEL];
    }
#endif
    #if defined(ESP_PLATFORM) && !defined(TDECK) && !defined(MODULA_DISPLAY_NO_OVERLAYS)
    if(mouse_pointer_status) {
        sprite_x_px[0] = mouse_x_pos;
        sprite_y_px[0] = mouse_y_pos;
    }
    #endif
    #ifndef MODULA_NATIVE_LVGL
    tulip_frame_isr();
    #endif
    vsync_count++; 
    return true;
}

#ifndef MODULA_NATIVE_LVGL
void display_swap() {
    for(uint16_t i=0;i<V_RES;i++) x_offsets[i] = (x_offsets[i] + H_RES) % (H_RES+OFFSCREEN_X_PX);
}
#endif


// Thanks dan for this code... packs a 32x32 hit matrix into 62 bytes
uint8_t collide_mask_get(uint8_t a, uint8_t b) {
    if (!display_overlays_enabled) return 0;
    uint16_t field = 0;
    if(a==b) return 1;
    if(a>b) {
         field = a * (a - 1) / 2 + b;
    } else {
         field = b * (b - 1) / 2 + a;
    }
    if(field >= COLLISION_PAIRS) {
        fprintf(stderr, "get bad field %d a %d b %d \n", field, a, b);
        return 0;
    }
    return collision_bitfield[field / 8] & 1 << (field % 8) ;
}

// Timers / counters for perf

// Two buffers are filled by this function, one gets filled while the other is drawn (via GDMA to the LCD.) 
// Each call fills a certain number of lines, set by BOUNCE_BUFFER_SIZE_PX in setup (it's currently 12 lines / 1 row of text)
#ifndef MODULA_NATIVE_LVGL
int64_t bounce_time = 0;
uint32_t bounce_count = 1;
#endif

bool IRAM_ATTR display_bounce_empty(void *bounce_buf, int pos_px, int len_bytes, void *user_ctx) {
#ifndef MODULA_NATIVE_LVGL
    int64_t tic=get_time_us(); // start the timer
#endif
#ifndef MODULA_DISPLAY_NO_OVERLAYS
    int16_t touch_x = last_touch_x[0];
    int16_t touch_y = last_touch_y[0];
    uint8_t touch_held_local = touch_held;
#endif

    uint16_t starting_display_row_px = pos_px / H_RES;
    uint8_t bounce_total_rows_px = len_bytes / H_RES;
    uint8_t * b = (uint8_t*)bounce_buf;
    // Copy the bg then the TFB over 
    for(uint8_t rows_relative_px=0;rows_relative_px<bounce_total_rows_px;rows_relative_px++) {
        uint8_t * b_ptr = b+(H_RES*rows_relative_px);
        uint16_t y = (starting_display_row_px + rows_relative_px) % V_RES;
#ifdef MODULA_NATIVE_LVGL
        // Native framebuffer rows have the physical panel pitch.
        memcpy(b_ptr, bg + y * H_RES, H_RES);
#else
        memcpy(b_ptr, bg_lines[y], H_RES); 
#endif
#ifndef MODULA_DISPLAY_NO_OVERLAYS
        if(tfb_active) memcpy(b_ptr, bg_tfb + (y * H_RES),TFB_pxlen[y]);
    
        if(spriteno_activated) {
            memset(sprite_ids, 255, H_RES);
            if(touch_held_local && touch_y == y) {
                if(touch_x >= 0 && touch_x < H_RES) {
                    sprite_ids[touch_x] = SPRITES-1;
                }
            }
            for(uint8_t s=0;s<spriteno_activated && s<SPRITES;s++) {
                if(sprite_vis[s]==SPRITE_IS_SPRITE) {
                    // Take one snapshot of the sprite's fields: Python can re-register a sprite while this
                    // callback runs. Skip any snapshot that would read outside sprite RAM, whichever of
                    // the fields were already updated.
                    uint32_t sprite_start = sprite_mem[s];
                    uint16_t sprite_w = sprite_w_px[s];
                    uint16_t sprite_h = sprite_h_px[s];
                    uint16_t sprite_x = sprite_x_px[s];
                    uint16_t sprite_y = sprite_y_px[s];
                    // A sprite at or beyond the right edge draws nothing; skipping it also keeps x+w below 65536,
                    // so the uint16_t column counter below cannot wrap (mouse and Python positions are not
                    // bounded by the same check).
                    if(sprite_start >= SPRITE_RAM_BYTES || sprite_x >= H_RES || (uint32_t)sprite_w * sprite_h > SPRITE_RAM_BYTES - sprite_start) continue;
                    if(y >= sprite_y && y < sprite_y+sprite_h) {
                        // this sprite is on this line
                        // compute x and y (relative to the sprite!)
                        uint8_t * sprite_data = &sprite_ram[sprite_start];
                        uint16_t relative_sprite_y_px = y - sprite_y;
                        for(uint16_t col_px=sprite_x; col_px < sprite_x + sprite_w; col_px++) {
                            if(col_px < H_RES) {
                                uint16_t relative_sprite_x_px = col_px - sprite_x;
                                uint8_t b0 = sprite_data[relative_sprite_y_px * sprite_w + relative_sprite_x_px  ] ;
                                if(b0 != ALPHA) {
                                    b[rows_relative_px*H_RES + col_px] = b0;
                                    // Only update collisions on non-alpha pixels
                                    uint8_t overlap_sprite = sprite_ids[col_px];
                                    if(overlap_sprite!=255) { // sprite already here!
                                        uint16_t field = s * (s - 1) / 2 + overlap_sprite;
                                        collision_bitfield[field / 8] |= 1 << (field % 8);
                                    }
                                    sprite_ids[col_px] = s;
                                }
                            }
                        } // end for each column
                    } // end if this row has a sprite on it
                }
            } // for each sprite
        } // end if any sprites on
#endif
    } // for each row
#ifndef MODULA_NATIVE_LVGL
    bounce_time += (get_time_us() - tic); // stop timer
    bounce_count++;
#endif

    return false;
}

#ifdef MODULA_REFILL_PROBE
static DRAM_ATTR native_refill_stats refill_stats;
static DRAM_ATTR uint32_t refill_sequence;
#endif

#if defined(MODULA_BACKGROUND_REFILL) || defined(MODULA_REFILL_PROBE)
static inline __attribute__((always_inline)) bool bounce_chunk_valid(void *buffer, int pos_px, int len_bytes) {
    const unsigned position = (unsigned)pos_px;
    return buffer && len_bytes == BOUNCE_BUFFER_SIZE_PX &&
           position <= H_RES * V_RES - BOUNCE_BUFFER_SIZE_PX &&
           position % BOUNCE_BUFFER_SIZE_PX == 0;
}
#endif

#ifdef MODULA_BACKGROUND_REFILL
bool IRAM_ATTR display_bounce_background(void *buffer, int pos_px, int len_bytes) {
    if (!bounce_chunk_valid(buffer, pos_px, len_bytes)) return false;
    memcpy(buffer, bg + pos_px, BOUNCE_BUFFER_SIZE_PX);
    return true;
}
#endif

#ifdef MODULA_REFILL_PROBE
void IRAM_ATTR native_display_refill(void *buffer, int pos_px, int len_bytes, void *user_ctx) {
    uint32_t start = (uint32_t)esp_timer_get_time();
#ifdef MODULA_BACKGROUND_REFILL
    bool valid = display_bounce_background(buffer, pos_px, len_bytes);
#else
    bool valid = bounce_chunk_valid(buffer, pos_px, len_bytes);
    if (valid) {
        display_bounce_empty(buffer, pos_px, len_bytes, user_ctx);
    }
#endif
    uint32_t elapsed = (uint32_t)esp_timer_get_time() - start;

    // Startup prefill and the LCD and GDMA interrupts run on the panel's core.
    // Serialize only the publication in case the two interrupt paths nest.
    uint32_t level = portSET_INTERRUPT_MASK_FROM_ISR();
    uint32_t sequence = __atomic_load_n(&refill_sequence, __ATOMIC_RELAXED);
    __atomic_store_n(&refill_sequence, sequence + 1, __ATOMIC_RELAXED);
    // Publish the odd sequence before touching any counter, then publish
    // the even sequence after the complete sample.
    __atomic_thread_fence(__ATOMIC_RELEASE);
    if (valid) {
        uint32_t count = __atomic_load_n(&refill_stats.count, __ATOMIC_RELAXED);
        uint32_t total = __atomic_load_n(&refill_stats.total_us, __ATOMIC_RELAXED);
        uint32_t max = __atomic_load_n(&refill_stats.max_us, __ATOMIC_RELAXED);
        __atomic_store_n(&refill_stats.count, count + 1, __ATOMIC_RELAXED);
        __atomic_store_n(&refill_stats.total_us, total + elapsed, __ATOMIC_RELAXED);
        if (elapsed > max) __atomic_store_n(&refill_stats.max_us, elapsed, __ATOMIC_RELAXED);
    } else {
        uint32_t invalid = __atomic_load_n(&refill_stats.invalid, __ATOMIC_RELAXED);
        __atomic_store_n(&refill_stats.invalid, invalid + 1, __ATOMIC_RELAXED);
    }
    __atomic_store_n(&refill_sequence, sequence + 2, __ATOMIC_RELEASE);
    portCLEAR_INTERRUPT_MASK_FROM_ISR(level);
}

bool native_display_refill_snapshot(native_refill_stats *stats) {
    for (unsigned attempt = 0; attempt < 4; ++attempt) {
        uint32_t before = __atomic_load_n(&refill_sequence, __ATOMIC_ACQUIRE);
        if (before & 1u) continue;
        native_refill_stats snapshot = {
            .count = __atomic_load_n(&refill_stats.count, __ATOMIC_RELAXED),
            .total_us = __atomic_load_n(&refill_stats.total_us, __ATOMIC_RELAXED),
            .max_us = __atomic_load_n(&refill_stats.max_us, __ATOMIC_RELAXED),
            .invalid = __atomic_load_n(&refill_stats.invalid, __ATOMIC_RELAXED),
        };
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (__atomic_load_n(&refill_sequence, __ATOMIC_RELAXED) == before) {
            *stats = snapshot;
            return true;
        }
    }
    return false;
}
#endif

// set tfb_row_hint to -1 for everything
void display_tfb_update(int8_t tfb_row_hint) { 
    if (!display_overlays_enabled) return;
    if(!tfb_active) { return; }

    uint8_t font_width = tfb_font_width_current();
    uint8_t font_height = tfb_font_height_current();
    uint8_t visible_cols = display_tfb_visible_cols();
    uint8_t visible_rows = display_tfb_visible_rows();

    uint16_t bounce_row_start = 0;
    uint16_t bounce_row_end = visible_rows * font_height;
    if(tfb_row_hint >= 0) {
        bounce_row_start = tfb_row_hint * font_height;
        bounce_row_end = bounce_row_start + font_height;
        if(bounce_row_start >= V_RES) {
            return;
        }
        if(bounce_row_end > V_RES) {
            bounce_row_end = V_RES;
        }
    }
    for(uint16_t bounce_row_px=bounce_row_start;bounce_row_px<bounce_row_end;bounce_row_px++) {
        memset(bg_tfb + (bounce_row_px*H_RES), 0, H_RES);

        uint8_t tfb_row = bounce_row_px / font_height;
        if(tfb_row >= visible_rows) {
            TFB_pxlen[bounce_row_px] = 0;
            continue;
        }
        uint8_t tfb_row_offset_px = bounce_row_px % font_height;
        uint8_t tfb_col = 0;
        while(tfb_col < visible_cols && TFB[tfb_row*TFB_COLS+tfb_col]!=0) {
            uint8_t format = TFBf[tfb_row*TFB_COLS+tfb_col];
            uint8_t fg_color = TFBfg[tfb_row*TFB_COLS+tfb_col];
            uint8_t bg_color = TFBbg[tfb_row*TFB_COLS+tfb_col];
            uint8_t glyph = TFB[tfb_row*TFB_COLS+tfb_col];
            uint16_t data = 0;

            // If you're looking at this code just know the unrolled versions were 1.5x faster than loops on esp32s3
            // I'm sure there's more to do but this is the best we could get it for now
            if(tfb_font == TFB_FONT_PORTFOLIO) {
                if(glyph >= 32 && tfb_row_offset_px < 8) {
                    data = ((uint16_t)portfolio_glyph_bitmap[(glyph - 32) * 8 + tfb_row_offset_px]) << 8;
                }
            } else if(tfb_font == TFB_FONT_12X16) {
                if(tfb_row_offset_px < 16) {
                    data = font_12x16_r[glyph][tfb_row_offset_px];
                }
            } else {
                if(tfb_row_offset_px < 12) {
                    data = ((uint16_t)font_8x12_r[glyph][tfb_row_offset_px]) << 8;
                }
            }

            uint16_t start_px = tfb_col * font_width;
            uint8_t * bptr = bg_tfb + (bounce_row_px * H_RES + start_px);
            uint16_t mask = 0x8000;
            for(uint8_t bit=0; bit<font_width && (start_px + bit) < H_RES; bit++) {
                uint8_t on = (data & mask) != 0;
                if(format & FORMAT_INVERSE) {
                    on = !on;
                }
                if(on) {
                    *(bptr + bit) = fg_color;
                } else if(bg_color != ALPHA) {
                    *(bptr + bit) = bg_color;
                }
                mask >>= 1;
            }
            tfb_col++;
        }
        uint16_t pxlen = tfb_col * font_width;
        if(pxlen > H_RES) {
            pxlen = H_RES;
        }
        TFB_pxlen[bounce_row_px] = pxlen;
    }

}
void display_reset_bg() {
#ifdef MODULA_PRODUCT
    bg_pal_color = 0; // Same RGB332 black as the startup cover.
#else
    bg_pal_color = TULIP_TEAL;
#endif
    for(int i=0;i<(H_RES+OFFSCREEN_X_PX)*(V_RES+OFFSCREEN_Y_PX);i++) { 
        bg[i] = bg_pal_color; 
    }
    
#ifndef MODULA_NATIVE_LVGL
    // init the scroll pointer to the top left of the fb 
    for(int i=0;i<V_RES;i++) {
        bg_lines[i] = (uint32_t*)&bg[(H_RES+OFFSCREEN_X_PX)*i];
        x_offsets[i] = 0;
        y_offsets[i] = i;
        x_speeds[i] = 0;
        y_speeds[i] = 0;
    }
#endif

}

void display_reset_tfb() {
    if (!display_overlays_enabled) return;
    // Clear out the TFB
    tfb_fg_pal_color = color_332(255,255,255);
    tfb_bg_pal_color = TULIP_TEAL;
    for(unsigned int i=0;i<TFB_ROWS*TFB_COLS;i++) {
        TFB[i]=0;
        TFBfg[i]=tfb_fg_pal_color;
        TFBbg[i]=tfb_bg_pal_color;
        TFBf[i]=0;
    }
    for(uint16_t i=0;i<V_RES;i++) TFB_pxlen[i] = 0;
    tfb_y_row = 0;
    tfb_x_col = 0;
    ansi_active_format = -1; // no override
    ansi_active_fg_color = tfb_fg_pal_color; 
    ansi_active_bg_color = tfb_bg_pal_color;
    tfb_active = 1;
}

void display_reset_sprites() {
    if (!display_overlays_enabled) return;
    // Set the sprite positions and speeds to 0
    for(int i=0;i<SPRITES;i++) { 
        sprite_mem[i] = 0;
        sprite_x_px[i] = 0; 
        sprite_y_px[i] = 0; 
        sprite_w_px[i] = 0; 
        sprite_h_px[i] = 0; 
        sprite_vis[i] = 0;
    }
    memset(collision_bitfield, 0, COLLISION_BYTES);
    for(uint32_t i=0;i<SPRITE_RAM_BYTES;i++) sprite_ram[i] = 0;
    spriteno_activated = 0;
}


void display_reset_touch() {
    for(uint8_t i=0;i<3;i++) {
        last_touch_x[i] = -1;
        last_touch_y[i] = -1;
    }
}


void display_invert_bg(uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
    if(check_dim_xywh(x,y,w,h)) {
        for (int j = y; j < y+h; j++) {
            for (int i = x; i < x+w; i++) {
                BG_PIXEL(i, j) = 255 - BG_PIXEL(i, j);
            }
        }
    }
}

void display_set_bg_bitmap_rgba(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t* data) {
    for (int j = y; j < y+h; j++) {
        for (int i = x; i < x+w; i++) {
            uint8_t r = *data++;
            uint8_t g = *data++;
            uint8_t b = *data++;
            uint8_t a = *data++;
            if(j<V_RES+OFFSCREEN_Y_PX && i < H_RES+OFFSCREEN_X_PX) {
                if(a!=0) {
                    BG_PIXEL(i, j) = color_332(r,g,b);
                }
            }
        }
    }
}

void display_set_bg_bitmap_raw(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t* data) {
    if(check_dim_xywh(x,y,w,h)) {
        uint32_t c = 0;
        for (int j = y; j < y+h; j++) {
            for (int i = x; i < x+w; i++) {
                uint8_t pixel = data[c++];
                if(pixel != ALPHA) {
                    BG_PIXEL(i, j) = pixel;
                }
            }
        }
    }
}

void display_get_bg_bitmap_raw(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint8_t * data) {
    if(check_dim_xywh(x,y,w,h)) {
        uint32_t c = 0;
        for (int j = y; j < y+h; j++) {
            for (int i = x; i < x+w; i++) {
                data[c++] = BG_PIXEL(i, j);
            }
        }
    }
}

void display_bg_bitmap_blit(uint16_t x,uint16_t y,uint16_t w,uint16_t h,uint16_t x1,uint16_t y1) {
    if(check_dim_xywh(x,y,w,h)) {
        for (unsigned j = y1; j < (unsigned)y1+h; j++) {
            for (unsigned i = x1; i < (unsigned)x1+w; i++) {
                uint16_t src_y = y+(j-y1);
                uint16_t src_x = x+(i-x1);
                if(j<V_RES+OFFSCREEN_Y_PX && i < H_RES+OFFSCREEN_X_PX) {
                    BG_PIXEL(i, j) = BG_PIXEL(src_x, src_y);
                }
            }
        }    
    }
}

void display_bg_bitmap_blit_alpha(uint16_t x,uint16_t y,uint16_t w,uint16_t h,uint16_t x1,uint16_t y1) {
    if(check_dim_xywh(x,y,w,h) && check_dim_xywh(x1,y1, w, h)) {
        for (unsigned j = y1; j < (unsigned)y1+h; j++) {
            for (unsigned i = x1; i < (unsigned)x1+w; i++) {
                uint16_t src_y = y+(j-y1);
                uint16_t src_x = x+(i-x1);
                uint8_t c = BG_PIXEL(src_x, src_y);
                if(c != ALPHA) {
                    BG_PIXEL(i, j) = c;
                }
            }
        }    
    }
}



//mem_len = sprite_load(bitmap, mem_pos, [x,y,w,h]) # returns mem_len (w*h*2)
// load a bitmap into fast sprite ram
void display_load_sprite_rgba(uint32_t mem_pos, uint32_t len, uint8_t* data) {
    if (!display_overlays_enabled) return;
    // len is compared against the space left so that mem_pos+len cannot wrap
    if(mem_pos < SPRITE_RAM_BYTES && len <= SPRITE_RAM_BYTES - mem_pos) {
        for (uint32_t j = mem_pos; j < mem_pos + len; j=j+BYTES_PER_PIXEL) {
            uint8_t r = *data++;
            uint8_t g = *data++;
            uint8_t b = *data++;
            uint8_t a = *data++;
            if(a==0) { // only full transparent counts
                sprite_ram[j] = ALPHA;
            } else {
                sprite_ram[j] = color_332(r,g,b);
            }
        }
    }
}

void display_load_sprite_raw(uint32_t mem_pos, uint32_t len, uint8_t* data) {
    if (!display_overlays_enabled) return;
    if(mem_pos < SPRITE_RAM_BYTES && len <= SPRITE_RAM_BYTES - mem_pos) {
        for (uint32_t j = mem_pos; j < mem_pos + len; j=j+BYTES_PER_PIXEL) {
            sprite_ram[j] = *data++;
        }
    }
}

#ifdef ESP_PLATFORM
const uint8_t pointer_bitmap_xys[96] = {
    0,0, 
    0,1, 1,1, 0,2, 2,2, 0,3, 3,3, 0,4, 4,4, 0,5, 5,5, 0,6, 6,6, 0,7, 7,7, 0,8, 8,8, 0,9, 9,9, 0,10, 10,10, 0,11, 11,11, 
    0,12, 7,12, 8,12, 9,12, 10,12, 11,12, 
    0,13, 4,13, 7,13,
    0,14, 3,14, 5,14, 8,14, 
    0,15, 2,15, 5,15, 8,15, 
    0,16, 1,16, 6,16, 9,16, 
    6,17, 9,17, 
    7,18, 8,18
};


void enable_mouse_pointer() {
    if (!display_overlays_enabled) return;
    // just overwrite sprite ram for this, near the end of the ram slice ? 
    if(mouse_pointer_status==0) {
        uint8_t w=12;
        uint8_t h=19;
        for(uint32_t i=SPRITE_RAM_BYTES-(w*h); i<SPRITE_RAM_BYTES; i++) {
            sprite_ram[i] = ALPHA;
        }
        for(uint8_t i=0;i<96;i=i+2) {
            uint8_t x0 = pointer_bitmap_xys[i];
            uint8_t y0 = pointer_bitmap_xys[i+1];
            if(i<93 && pointer_bitmap_xys[i+3]==y0) {
                if(x0!=3 && x0!=2 && x0!=1) { // skip the end of the tail
                    for(uint8_t j=x0; j<pointer_bitmap_xys[i+2]; j++) {
                        sprite_ram[(SPRITE_RAM_BYTES-(w*h)) + (y0*w + j)] = 244;
                    }
                }
            }
            sprite_ram[(SPRITE_RAM_BYTES-(w*h)) + (y0*w + x0)] = 162;
        }
        uint8_t spriteno = 0;
        spriteno_activated++;
        sprite_w_px[spriteno] = w;
        sprite_h_px[spriteno] = h;
        sprite_mem[spriteno] = SPRITE_RAM_BYTES-(w*h);
        sprite_vis[spriteno] = SPRITE_IS_SPRITE;
        mouse_pointer_status = 1;
    }
}

void disable_mouse_pointer() {
    if (!display_overlays_enabled) return;
    if(mouse_pointer_status==1) {
        mouse_pointer_status = 0;
        sprite_vis[0] = 0;
        spriteno_activated--;
    }
}
#endif

void display_set_bg_pixel_pal(uint16_t x, uint16_t y, uint8_t pal_idx) {
    if(check_dim_xy(x,y)) {
        BG_PIXEL(x, y) = pal_idx;
    }
}

void display_set_bg_pixel(uint16_t x, uint16_t y, uint8_t r, uint8_t g, uint8_t b) {
    if(check_dim_xy(x,y)) {
        BG_PIXEL(x, y) = color_332(r,g,b);
    }
}


void display_get_bg_pixel(uint16_t x, uint16_t y, uint8_t *r, uint8_t *g, uint8_t *b) {
    if(check_dim_xy(x,y)) {
        uint8_t px0 = BG_PIXEL(x, y);
        unpack_rgb_332_repeat(px0, r, g, b);
    } else {
        *r = 0; *g =0; *b = 0;
    }
}

uint8_t display_get_bg_pixel_pal(uint16_t x, uint16_t y) {
    if(check_dim_xy(x,y)) {
        return BG_PIXEL(x, y);
    }
    return 0;
}


void display_tfb_cursor(uint16_t x, uint16_t y) {
    if (!display_overlays_enabled) return;
    if(x >= TFB_COLS || y >= TFB_ROWS) return;
    // Put a space char in the TFB if there's nothing here; makes the system draw it
    if(TFB[y*TFB_COLS+x] == 0) TFB[y*TFB_COLS+x] = 32;
    uint8_t f = TFBf[y*TFB_COLS + x];
    f = f | FORMAT_FLASH;
    f = f | FORMAT_INVERSE;
    TFBf[y*TFB_COLS + x] = f;
    TFBfg[y*TFB_COLS + x] = tfb_fg_pal_color;
    TFBbg[y*TFB_COLS + x] = tfb_bg_pal_color;
}

void display_tfb_uncursor(uint16_t x, uint16_t y) {
    if (!display_overlays_enabled) return;
    if(x < TFB_COLS && y < TFB_ROWS) {
        uint8_t f = TFBf[y*TFB_COLS + x];
        if(f & FORMAT_FLASH) f = f - FORMAT_FLASH;
        if(f & FORMAT_INVERSE) f = f - FORMAT_INVERSE;
        TFBf[y*TFB_COLS + x] = f;
    }
}

void display_tfb_new_row() {
    if (!display_overlays_enabled) return;
    uint8_t visible_rows = display_tfb_visible_rows();
    uint8_t visible_cols = display_tfb_visible_cols();
    if(visible_rows == 0 || visible_cols == 0) {
        tfb_x_col = 0;
        tfb_y_row = 0;
        return;
    }
    display_tfb_uncursor(tfb_x_col, tfb_y_row);
    // Move the pointer to a new row, and scroll the view if necessary
    if(tfb_y_row >= visible_rows-1) {
        tfb_y_row = visible_rows-1;
        // We were in the last row, let's scroll the buffer up by moving the TFB up
        for(uint8_t i=0;i<visible_rows-1;i++) {
            memcpy(&TFB[i*TFB_COLS], &TFB[(i+1)*TFB_COLS], TFB_COLS);
            memcpy(&TFBf[i*TFB_COLS], &TFBf[(i+1)*TFB_COLS], TFB_COLS);
            memcpy(&TFBfg[i*TFB_COLS], &TFBfg[(i+1)*TFB_COLS], TFB_COLS);
            memcpy(&TFBbg[i*TFB_COLS], &TFBbg[(i+1)*TFB_COLS], TFB_COLS);
        }
        for(uint8_t i=0;i<visible_cols;i++) {
            TFB[tfb_y_row*TFB_COLS+i] = 0; 
            TFBf[tfb_y_row*TFB_COLS+i] = 0;
            TFBfg[tfb_y_row*TFB_COLS+i] = tfb_fg_pal_color;
            TFBbg[tfb_y_row*TFB_COLS+i] = tfb_bg_pal_color;
        }
        // update the whole screen
        display_tfb_update(-1);
    } else {
        // Still got space, just increase the row counter
        display_tfb_update(tfb_y_row);
        tfb_y_row++;
    }
    // No matter what, go back to 0 on cols
    tfb_x_col = 0;
}

uint8_t ansi_parse_digits( unsigned char*str, uint16_t j, uint16_t k, uint16_t * digits) {
    uint8_t d = 0;
    uint16_t last_pos = j;
    for(uint16_t i=j; i<k; i++) {
        if(str[i]==';' || i == k-1) {
            if(i==k-1) i++; // this is to make a pretend delimeter at the end
            if(i-last_pos == 3) {
                digits[d++] = ((str[i-3]-'0') * 100) + ((str[i-2]-'0') * 10) + ((str[i-1]-'0'));
            } else if(i-last_pos == 2) {
                digits[d++] = ((str[i-2]-'0') * 10) + ((str[i-1]-'0'));
            } else if(i-last_pos == 1) {
                digits[d++] = (str[i-1]-'0');
            }
            if(d==5) { fprintf(stderr,"Warning, more than 5 ANSI format commands in a row\n"); d = 4; }
            last_pos = i+1;
        }
    }
    return d;
}

// New things to suppport
// ESC[?25l -- hide cursor
// ESC[{line};{column}H -- moves to that position

uint32_t utf8_esc = 0;
uint8_t supress_lf = 0;
void display_tfb_str(unsigned char*str, uint16_t len, uint8_t format, uint8_t fg_color, uint8_t bg_color) {
    if (!display_overlays_enabled) return;
    uint8_t visible_cols = display_tfb_visible_cols();
    uint8_t visible_rows = display_tfb_visible_rows();
    if(visible_cols == 0 || visible_rows == 0) {
        return;
    }

    //fprintf(stderr,"str len %d format %d is ### ", len, format);
    //for(uint16_t i=0;i<len;i++) fprintf(stderr, "[%c/%d] ", str[i], str[i]);
    //fprintf(stderr, "###\n");
    // For each character incoming from micropython
    for(uint16_t i=0;i<len;i++) {
        if(str[i] == 8)  { // backspace , go backwards (don't delete)
            display_tfb_uncursor(tfb_x_col, tfb_y_row);
            if(tfb_x_col > 0) tfb_x_col--;
        }
        if(str[i]>127) { // unicode
            uint32_t esc = 0;
            uint8_t code= convert_utf8_to_cp437(str[i], &esc);
            while(code == 0) {
                i++;
                code = convert_utf8_to_cp437(str[i], &esc);
            }
            str[i] = code;
        }
        if(str[i] == 27) { // ANSI
            // we see an esc coming in on stream at i
            // we check if i+1 is [, save i+2 as j, if not goto B
            // we then scan ahead from j until we find a character F at pos k within a-zA-Z. 
            // if F==K: clear to end of line, set stream to k, continue
            // if F==D: get digits between j and k, move cursor backwards that many, set stream to k, continue
            // if F==m: foreach item in delimeter by ; between j and k, process format, set stream to k, continue
            // if F==J: get digit between j and k, do erase per digit code, set stream to k, continue
            // if F==H: see if digits bwetween j and k, if, move cursor to line;column, if not, move to 0,0, set stream to k, continue
            // if F==anything else: printf unsupported, set stream to k, continue
            // B: get next char, print unsupported, set stream to j+1, continue
            if(str[i+1]=='[') {
                uint16_t j=i+2;
                for(uint16_t scan=j;scan<len;scan++) {
                    if((str[scan]>='A' && str[scan]<='Z') || (str[scan]>='a' && str[scan]<='z')) {
                        uint16_t digits[5] = {0};
                        uint16_t k = scan;  unsigned char F=str[k];
                        if(F == 'K') { // clear to end of line
                            //fprintf(stderr, "CLEAR\n");
                            for(uint8_t col=tfb_x_col;col<visible_cols;col++) {
                                TFB[tfb_y_row*TFB_COLS+col] = 0; 
                                TFBf[tfb_y_row*TFB_COLS+col] = 0; 
                                TFBfg[tfb_y_row*TFB_COLS+col] = tfb_fg_pal_color; 
                                TFBbg[tfb_y_row*TFB_COLS+col] = tfb_bg_pal_color ;
                            }    
                            //fprintf(stderr, "CLEAR DONE\n");
                            i = k;
                            scan = len;
                        } else if(F=='D') { // move cursor backwards
                            uint8_t d = ansi_parse_digits(str, j, k, digits);
                            if(d==1) { 
                                tfb_x_col = (digits[0] > tfb_x_col) ? 0 : (tfb_x_col - digits[0]);
                            }
                            i = k;
                            scan = len;
                        } else if(F=='J') { // erase
                            uint8_t d = ansi_parse_digits(str, j, k, digits);
                            if(d==1) {
                                if(digits[0] == 0) { // erase from cursor until end of screen 
                                    fprintf(stderr,"nyi , erase from cursor until end of screen\n");
                                } else if(digits[0] == 1) { // erase from cursor to beginning of screen 
                                    fprintf(stderr,"nyi, erase from cursor to beginning of screen\n");
                                } else if(digits[0] == 2) { // erase entire screen 
                                    display_reset_tfb();
                                }
                            }
                            i = k;
                            scan = len;

                        } else if(F=='H') { 
                            uint8_t d = ansi_parse_digits(str, j, k, digits); 
                            if(d==2) {
                                // move cursor to line digits[0] and column digits[1]
                                // these are 1 indexed i think ?? 
                                tfb_x_col = digits[1];
                                tfb_y_row = digits[0];
                            } else if(d==0) {
                                // move cursor to 0,0
                                tfb_x_col = 0;
                                tfb_y_row = 0;
                                // Perhaps supress the oncoming LF too? 
                                supress_lf = 1;
                            }
                            if(tfb_x_col >= visible_cols) tfb_x_col = visible_cols - 1;
                            if(tfb_y_row >= visible_rows) tfb_y_row = visible_rows - 1;
                            // I guess because of the drawing optimization, we need to add 32s to the TFB if col is nonzero and there's a 0 col to its left
                            if(tfb_x_col!=0) {
                                if(TFB[tfb_y_row*TFB_COLS+(tfb_x_col-1)]==0) {
                                    for(uint16_t i=0;i<tfb_x_col;i++) TFB[tfb_y_row*TFB_COLS+i] = 32;
                                }
                            }
                            //fprintf(stderr, "MOVED cursor to %d,%d\n", tfb_x_col, tfb_y_row);
                            i = k;
                            scan = len;
                        } else if(F=='m') { // formatting
                            uint8_t d = ansi_parse_digits(str, j, k, digits);
                            uint8_t ansi_color_idx = 0;
                            // Check to see if the message is a 256 color setting, as it will confuse the other codes below
                            uint8_t c256 = 0;
                            if(digits[0] == 38 && digits[1] == 5) c256 = 1;
                            if(digits[0] == 48 && digits[1] == 5) c256 = 2;
                            for(uint8_t l=0;l<d;l++) {
                                uint8_t code = digits[l];
                                // 256 color mode was sent, so just get the last number in the digits and set color
                                if(c256==1) { 
                                    if(ansi_active_format < 0) ansi_active_format = 0;
                                    if(l==2) {
                                        ansi_active_fg_color = ansi_pal[code];
                                    }
                                } else if(c256==2) {
                                    if(ansi_active_format < 0) ansi_active_format = 0;
                                    if(l==2) {
                                        ansi_active_bg_color = ansi_pal[code];                                    
                                    }
                                } else if(code==0)  { 
                                    // Everything off
                                    ansi_active_format = -1; 
                                    ansi_active_bg_color = tfb_bg_pal_color;  
                                    ansi_active_fg_color = tfb_fg_pal_color; 
                                } else {
                                    // Get ready
                                    if(ansi_active_format < 0) ansi_active_format = 0;
                                    if(code==1)  if (ansi_color_idx < 8) ansi_color_idx += 8; // "bold" color (not font!)
                                    if(code==4)  ansi_active_format = ansi_active_format | FORMAT_UNDERLINE;
                                    if(code==5)  { if(d==1) { ansi_active_format = ansi_active_format | FORMAT_FLASH; } } // check d=1 because of 256 color guy
                                    if(code==6)  ansi_active_format = ansi_active_format | FORMAT_BOLD; // hidden
                                    if(code==7)  ansi_active_format = ansi_active_format | FORMAT_INVERSE;
                                    if(code==9)  ansi_active_format = ansi_active_format | FORMAT_STRIKE;
                                    if(code==22) if (ansi_color_idx >= 8) ansi_color_idx = ansi_color_idx - 8;
                                    if(code==24) if(ansi_active_format | FORMAT_UNDERLINE) ansi_active_format =- FORMAT_UNDERLINE;
                                    if(code==25) if(ansi_active_format | FORMAT_FLASH) ansi_active_format =- FORMAT_FLASH;
                                    if(code==26) if(ansi_active_format | FORMAT_BOLD) ansi_active_format =- FORMAT_BOLD;
                                    if(code==27) if(ansi_active_format | FORMAT_INVERSE) ansi_active_format =- FORMAT_INVERSE;
                                    if(code==29) if(ansi_active_format | FORMAT_STRIKE) ansi_active_format =- FORMAT_STRIKE;

                                    if(code>=30 && code<=37)  ansi_active_fg_color = ansi_pal[ansi_color_idx + (code-30)]; // color, not including bold color
                                    if(code==39) ansi_active_fg_color = tfb_fg_pal_color;

                                    if(code>=40 && code<=47) ansi_active_bg_color = ansi_pal[ansi_color_idx + (code-40)];
                                    if(code==49) ansi_active_bg_color = tfb_bg_pal_color; // reset   
                                }
                                //fprintf(stderr,"code was %d. aaf is now %d, fg now %d bg now %d. color_idx %d\n", code, ansi_active_format, ansi_active_fg_color, ansi_active_bg_color, ansi_color_idx);
                            }
                            i = k;
                            scan = len;
                        } else {
                            fprintf(stderr,"Unsupported ANSI code %c\n", F);
                            i = k;
                            scan = len;
                        }
                    } // end if found character
                } // end scan 
            } else {
                fprintf(stderr,"Unsupported no CSI ansi %c\n", str[i+1]);
            }



        } else if(str[i] == 10) {
            // If an LF, start a new row
            if(!supress_lf) {
                display_tfb_new_row();
            } else { supress_lf = 0; }
        } else if(str[i]<32) {
            // do nothing with other non-printable chars
        } else { // printable chars
            if(tfb_x_col >= visible_cols) {
                display_tfb_new_row();
            }
            TFB[tfb_y_row*TFB_COLS+tfb_x_col] = str[i];    
            if(ansi_active_format >= 0 ) {
                TFBf[tfb_y_row*TFB_COLS+tfb_x_col] =ansi_active_format;        
                TFBfg[tfb_y_row*TFB_COLS+tfb_x_col] =ansi_active_fg_color ;      
                TFBbg[tfb_y_row*TFB_COLS+tfb_x_col] =ansi_active_bg_color;        

            } else {
                TFBf[tfb_y_row*TFB_COLS+tfb_x_col] = format;        
                TFBfg[tfb_y_row*TFB_COLS+tfb_x_col] = fg_color;        
                TFBbg[tfb_y_row*TFB_COLS+tfb_x_col] = bg_color;        
            }
            tfb_x_col++;
            if(tfb_x_col >= visible_cols) {
                display_tfb_new_row();
            }
        }
    }
    // Update the cursor 
    display_tfb_cursor(tfb_x_col, tfb_y_row);  
    display_tfb_update(tfb_y_row);
}


extern void unix_display_set_clock(uint8_t mhz);
void display_set_clock(uint8_t mhz) {  
    if(mhz > 1 && mhz < 50) {
#ifdef ESP_PLATFORM
        esp_display_set_clock(mhz);
#else
        unix_display_set_clock(mhz);
#endif
    }
}

void display_teardown(void) {
#ifndef MODULA_DIRECT_PSRAM
    free_caps(bg); bg = NULL;
#endif
    free_caps(bg_tfb); bg_tfb = NULL;
    free_caps(TFB_pxlen); TFB_pxlen = NULL;
    free_caps(sprite_ids); sprite_ids = NULL;
    free_caps(lv_buf); lv_buf = NULL;
    free_caps(sprite_ram); sprite_ram = NULL; 
    free_caps(sprite_x_px); sprite_x_px = NULL;
    free_caps(sprite_y_px); sprite_y_px = NULL;
    free_caps(sprite_w_px); sprite_w_px = NULL;
    free_caps(sprite_h_px); sprite_h_px = NULL;
    free_caps(sprite_vis); sprite_vis = NULL;
    free_caps(sprite_mem); sprite_mem = NULL;
    free_caps(collision_bitfield); collision_bitfield = NULL;
    free_caps(TFB); TFB = NULL;
    free_caps(TFBf); TFBf = NULL; 
    free_caps(TFBfg); TFBfg = NULL;
    free_caps(TFBbg); TFBbg = NULL;
#ifndef MODULA_NATIVE_LVGL
    free_caps(x_offsets); x_offsets = NULL;
    free_caps(y_offsets); y_offsets = NULL;
    free_caps(x_speeds); x_speeds = NULL;
    free_caps(y_speeds); y_speeds = NULL;
    free_caps(bg_lines); bg_lines = NULL;
#endif
}

#ifdef MODULA_DIRECT_PSRAM
enum {
    SCANOUT_CACHE_LINE = 32,
    SCANOUT_WRITEBACK_LIMIT = 4096,
};
_Static_assert(CONFIG_ESP32S3_DATA_CACHE_LINE_SIZE == SCANOUT_CACHE_LINE &&
               H_RES % SCANOUT_CACHE_LINE == 0 && BYTES_PER_PIXEL == 1,
               "Direct RGB332 scanout requires aligned rows in the R11 cache profile");
static int scanout_failed;

static bool writeback_span(uint8_t *start, size_t bytes) {
    while (bytes) {
        size_t length = bytes > SCANOUT_WRITEBACK_LIMIT ? SCANOUT_WRITEBACK_LIMIT : bytes;
#ifdef MODULA_NATIVE_VALIDATION
        unsigned before = (unsigned)esp_timer_get_time();
#endif
        esp_err_t result;
#ifdef MODULA_NATIVE_QUALIFICATION
        if (native_qualification_fail_writeback()) {
            result = ESP_FAIL;
        } else
#endif
        {
            result = esp_cache_msync(start, length, ESP_CACHE_MSYNC_FLAG_DIR_C2M);
        }
#ifdef MODULA_NATIVE_VALIDATION
        native_validation_writeback((unsigned)esp_timer_get_time() - before, result == ESP_OK);
#endif
        if (result != ESP_OK) {
            scanout_failed = result;
            return false;
        }
        start += length;
        bytes -= length;
    }
    return true;
}

bool display_bind_scanout_buffer(uint8_t *framebuffer) {
    if (bg || !framebuffer || (uintptr_t)framebuffer % SCANOUT_CACHE_LINE) return false;
    bg = framebuffer;
    scanout_failed = false;
    display_reset_bg();
    return writeback_span(bg, H_RES * V_RES);
}

int display_scanout_failed(void) {
    return scanout_failed;
}

static void writeback_area(const lv_area_t *area) {
    if (area->x1 == 0 && area->x2 == H_RES - 1) {
        writeback_span(bg + area->y1 * H_RES, (area->y2 - area->y1 + 1) * H_RES);
        return;
    }
    unsigned left = (unsigned)area->x1 & ~(SCANOUT_CACHE_LINE - 1u);
    unsigned right = ((unsigned)area->x2 + SCANOUT_CACHE_LINE) & ~(SCANOUT_CACHE_LINE - 1u);
    for (int y = area->y1; y <= area->y2; ++y) {
        if (!writeback_span(bg + y * H_RES + left, right - left)) return;
    }
}
#endif


void lv_flush_cb_8b(lv_display_t * display, const lv_area_t * area, unsigned char * px_map)
{
#ifdef MODULA_DIRECT_PSRAM
    if (scanout_failed || !bg || area->x1 < 0 || area->y1 < 0 || area->x2 >= H_RES || area->y2 >= V_RES ||
        area->x2 < area->x1 || area->y2 < area->y1) {
        if (!scanout_failed) scanout_failed = ESP_FAIL;
        lv_display_flush_ready(display);
        return;
    }
#endif
#ifdef MODULA_NATIVE_VALIDATION
    unsigned flush_start_us = (unsigned)esp_timer_get_time();
#endif
    // In PARTIAL mode px_map holds just this band, rows packed at the band's width
    // (LV_DRAW_BUF_STRIDE_ALIGN is 1). Copy it into bg, whose rows the display is
    // scanning out.
    uint32_t bg_stride = (H_RES+OFFSCREEN_X_PX)*BYTES_PER_PIXEL;
    uint32_t w = (area->x2 - area->x1 + 1)*BYTES_PER_PIXEL;
    for(int32_t y = area->y1; y <= area->y2; y++) {
        memcpy(bg + y*bg_stride + area->x1*BYTES_PER_PIXEL, px_map + (y - area->y1)*w, w);
    }
#ifdef MODULA_DIRECT_PSRAM
    writeback_area(area);
#endif
    // Inform LVGL that you are ready with the flushing and buf is not used anymore
    lv_display_flush_ready(display);
#ifdef MODULA_NATIVE_VALIDATION
    unsigned pixels = (w / BYTES_PER_PIXEL) * (unsigned)(area->y2 - area->y1 + 1);
    native_validation_display_flush(flush_start_us, pixels, lv_display_flush_is_last(display));
#endif
#ifdef MODULA_NATIVE_QUALIFICATION
    native_qualification_flush(flush_start_us, w / BYTES_PER_PIXEL, (unsigned)(area->y2 - area->y1 + 1));
#endif
}


#ifndef MODULA_NATIVE_LVGL
// Shim for lvgl to read ticks
uint32_t u32_ticks_ms() {
    return (uint32_t) get_ticks_ms();
}

void lvgl_keyboard_read(lv_indev_t * indev_drv, lv_indev_data_t * data);


void lvgl_input_kb_read_cb(lv_indev_t * indev, lv_indev_data_t*data) {
    lvgl_keyboard_read(indev, data);
}

extern volatile uint8_t touch_down_pending;
extern volatile int16_t touch_down_x;
extern volatile int16_t touch_down_y;

void lvgl_input_read_cb(lv_indev_t * indev, lv_indev_data_t*data) {
    if(touch_down_pending || touch_held) {
        // Clamp to the screen instead of dropping the point -- touch calibration can
        // map edge touches slightly out of range, and dropping them makes the
        // launcher / app switcher buttons at the screen corners miss taps
        int16_t x = last_touch_x[0];
        int16_t y = last_touch_y[0];
        if(touch_down_pending) {
            // A touch down LVGL hasn't seen yet (see ui.c). Report it where it
            // started, and if the finger already lifted, have LVGL read again
            // right away so it gets the release (and the click) in this same pass.
            touch_down_pending = 0;
            x = touch_down_x;
            y = touch_down_y;
            data->continue_reading = !touch_held;
        }
        if(x < 0) x = 0;
        if(x >= H_RES) x = H_RES-1;
        if(y < 0) y = 0;
        if(y >= V_RES) y = V_RES-1;
        data->point.x = x;
        data->point.y = y;
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}


void my_log_cb(lv_log_level_t level, const char * buf)
{
    fprintf(stderr, "%s\n", buf);
}


extern void get_lvgl_font_from_tulip(uint8_t font_no, lv_font_t *outfont);

lv_font_t lv_font_tulip_0;
lv_font_t lv_font_tulip_1;
lv_font_t lv_font_tulip_2;
lv_font_t lv_font_tulip_3;
lv_font_t lv_font_tulip_4;
lv_font_t lv_font_tulip_5;
lv_font_t lv_font_tulip_6;
lv_font_t lv_font_tulip_7;
lv_font_t lv_font_tulip_8;
lv_font_t lv_font_tulip_9;
lv_font_t lv_font_tulip_10;
lv_font_t lv_font_tulip_11;
lv_font_t lv_font_tulip_12;
lv_font_t lv_font_tulip_13;
lv_font_t lv_font_tulip_14;
lv_font_t lv_font_tulip_15;
lv_font_t lv_font_tulip_16;
lv_font_t lv_font_tulip_17;
lv_font_t lv_font_tulip_18;


lv_indev_t * indev;
lv_indev_t * indev_kb;
lv_display_t * lv_display;

#endif

// LVGL borrows lv_buf until the display is deleted.
#ifndef MODULA_NATIVE_LVGL
static
#endif
lv_display_t *display_create_lvgl(void) {
    lv_display_t *lv_display = lv_display_create(H_RES+OFFSCREEN_X_PX, V_RES+OFFSCREEN_Y_PX);
    if (!lv_display) return NULL;
    lv_display_set_physical_resolution(lv_display, H_RES, V_RES); // for touchpad
    lv_display_set_offset(lv_display,0,0);
    lv_display_set_antialiasing(lv_display, 0);
    lv_display_set_color_format(lv_display, LV_COLOR_FORMAT_RGB332);
    lv_display_set_flush_cb(lv_display, lv_flush_cb_8b);
    lv_display_set_buffers(lv_display, lv_buf, NULL, LV_BUF_BYTES, LV_DISPLAY_RENDER_MODE_PARTIAL);
    return lv_display;
}

#ifndef MODULA_NATIVE_LVGL
void setup_lvgl() {
    lv_init();
    lv_display = display_create_lvgl();
    lv_tick_set_cb(u32_ticks_ms);

    // Create a input device (uses tulip.touch())
    indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);   
    lv_indev_set_read_cb(indev, lvgl_input_read_cb);  
    // Read touch on every lv_task_handler pass (each frame, plus right after a touch
    // down/up) instead of LVGL's default of every 33ms
    lv_timer_set_period(lv_indev_get_read_timer(indev), 5);

    // Also create a keyboard input device 
    indev_kb = lv_indev_create();
    lv_indev_set_type(indev_kb, LV_INDEV_TYPE_KEYPAD);
    lv_indev_set_read_cb(indev_kb, lvgl_input_kb_read_cb);  

    get_lvgl_font_from_tulip(0, &lv_font_tulip_0);
    get_lvgl_font_from_tulip(1, &lv_font_tulip_1);
    get_lvgl_font_from_tulip(2, &lv_font_tulip_2);
    get_lvgl_font_from_tulip(3, &lv_font_tulip_3);
    get_lvgl_font_from_tulip(4, &lv_font_tulip_4);
    get_lvgl_font_from_tulip(5, &lv_font_tulip_5);
    get_lvgl_font_from_tulip(6, &lv_font_tulip_6);
    get_lvgl_font_from_tulip(7, &lv_font_tulip_7);
    get_lvgl_font_from_tulip(8, &lv_font_tulip_8);
    get_lvgl_font_from_tulip(9, &lv_font_tulip_9);
    get_lvgl_font_from_tulip(10, &lv_font_tulip_10);
    get_lvgl_font_from_tulip(11, &lv_font_tulip_11);
    get_lvgl_font_from_tulip(12, &lv_font_tulip_12);
    get_lvgl_font_from_tulip(13, &lv_font_tulip_13);
    get_lvgl_font_from_tulip(14, &lv_font_tulip_14);
    get_lvgl_font_from_tulip(15, &lv_font_tulip_15);
    get_lvgl_font_from_tulip(16, &lv_font_tulip_16);
    get_lvgl_font_from_tulip(17, &lv_font_tulip_17);
    get_lvgl_font_from_tulip(18, &lv_font_tulip_18);
    
}
#endif




bool display_init(void) {
    // 12 divides into 600, 480, 240
    // Create the background FB
#ifndef MODULA_DIRECT_PSRAM
    bg = (uint8_t*)calloc_caps(32, 1, (H_RES+OFFSCREEN_X_PX)*(V_RES+OFFSCREEN_Y_PX)*BYTES_PER_PIXEL, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#endif
    // LVGL's band render buffer (see lv_flush_cb_8b)
    lv_buf = (uint8_t*)calloc_caps(32, 1, LV_BUF_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#ifndef MODULA_DISPLAY_NO_OVERLAYS
    // 614400 bytes
    bg_tfb = (uint8_t*)calloc_caps(32, 1, (H_RES*V_RES), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);

    // And various ptrs
    sprite_ids = (uint8_t*)malloc_caps(H_RES *  sizeof(uint8_t), MALLOC_CAP_INTERNAL);
    sprite_ram = (uint8_t*)malloc_caps(SPRITE_RAM_BYTES*sizeof(uint8_t), MALLOC_CAP_INTERNAL);
    sprite_x_px = (uint16_t*)malloc_caps(SPRITES*sizeof(uint16_t), MALLOC_CAP_INTERNAL);
    sprite_y_px = (uint16_t*)malloc_caps(SPRITES*sizeof(uint16_t), MALLOC_CAP_INTERNAL);
    sprite_w_px = (uint16_t*)malloc_caps(SPRITES*sizeof(uint16_t), MALLOC_CAP_INTERNAL);
    sprite_h_px = (uint16_t*)malloc_caps(SPRITES*sizeof(uint16_t), MALLOC_CAP_INTERNAL);
    sprite_vis = (uint8_t*)malloc_caps(SPRITES*sizeof(uint8_t), MALLOC_CAP_INTERNAL);
    sprite_mem = (uint32_t*)malloc_caps(SPRITES*sizeof(uint32_t), MALLOC_CAP_INTERNAL);
    collision_bitfield = (uint8_t*)malloc_caps(COLLISION_BYTES, MALLOC_CAP_INTERNAL);
    TFB_pxlen = (uint16_t*)malloc_caps(V_RES*sizeof(uint16_t), MALLOC_CAP_INTERNAL);


    TFB = (uint8_t*)malloc_caps(TFB_ROWS*TFB_COLS*sizeof(uint8_t), MALLOC_CAP_INTERNAL);
    TFBf = (uint8_t*)malloc_caps(TFB_ROWS*TFB_COLS*sizeof(uint8_t), MALLOC_CAP_INTERNAL);
    TFBfg = (uint8_t*)malloc_caps(TFB_ROWS*TFB_COLS*sizeof(uint8_t), MALLOC_CAP_INTERNAL);
    TFBbg = (uint8_t*)malloc_caps(TFB_ROWS*TFB_COLS*sizeof(uint8_t), MALLOC_CAP_INTERNAL);
#endif


#ifndef MODULA_NATIVE_LVGL
    x_offsets = (int16_t*)malloc_caps(V_RES*sizeof(uint16_t), MALLOC_CAP_INTERNAL);
    y_offsets = (int16_t*)malloc_caps(V_RES*sizeof(uint16_t), MALLOC_CAP_INTERNAL);
    x_speeds = (int16_t*)malloc_caps(V_RES*sizeof(int16_t), MALLOC_CAP_INTERNAL);
    y_speeds = (int16_t*)malloc_caps(V_RES*sizeof(int16_t), MALLOC_CAP_INTERNAL);

    bg_lines = (uint32_t**)malloc_caps(V_RES*sizeof(uint32_t*), MALLOC_CAP_INTERNAL);
#endif

    if (!lv_buf
#ifndef MODULA_DIRECT_PSRAM
        || !bg
#endif
#ifndef MODULA_DISPLAY_NO_OVERLAYS
        || !bg_tfb || !sprite_ids || !sprite_ram || !sprite_x_px ||
        !sprite_y_px || !sprite_w_px || !sprite_h_px || !sprite_vis || !sprite_mem ||
        !collision_bitfield || !TFB_pxlen || !TFB || !TFBf || !TFBfg || !TFBbg
#endif
#ifndef MODULA_NATIVE_LVGL
        || !x_offsets || !y_offsets || !x_speeds || !y_speeds || !bg_lines
#endif
       ) {
        display_teardown();
        return false;
    }

    // Init the BG, TFB and sprite and UI layers
#ifndef MODULA_DIRECT_PSRAM
    display_reset_bg();
#endif
#ifdef MODULA_DISPLAY_NO_OVERLAYS
    tfb_active = 0;
#else
    display_reset_tfb();
    display_reset_sprites();
#endif
    display_reset_touch();

    vsync_count = 1;
    reported_fps = TARGET_DESKTOP_FPS;
    reported_gpu_usage = 0;
    touch_held = 0;
    return true;
}
