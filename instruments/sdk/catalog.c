/* SPDX-License-Identifier: MIT */
#include "catalog.h"
#include "image.h"
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include "windows_loader.h"
static modula_windows_image image;
static wchar_t directory[MAX_PATH], temporary[MAX_PATH];
void mx_directory(const wchar_t *path) {
    if (path && wcslen(path) < MAX_PATH) wcscpy(directory, path);
}
static bool hash(const uint8_t *data, unsigned n, uint8_t *out) {
    BCRYPT_ALG_HANDLE alg;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0)) return false;
    bool ok = BCryptHash(alg, NULL, 0, (PUCHAR)data, n, out, 32) == 0;
    BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}
enum { LIMIT = 1024 * 1024 };
#define MAGIC "MXW1"
#else
#include "r11_loader.h"
#include "esp_heap_caps.h"
#include "esp_rom_uart.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mbedtls/sha256.h"
static modula_r11_image image;
static bool hash(const uint8_t *data, unsigned n, uint8_t *out) {
    return !mbedtls_sha256(data, n, out, 0);
}
enum { LIMIT = MX_LIMIT };
#define MAGIC "MXR1"
#endif

enum { HEADER = 104, TOTAL = LIMIT + HEADER + 32 };
static const preset_store *disk;
static uint8_t *stage;
static size_t length;

static uint8_t *allocate(void) {
#ifdef _WIN32
    return malloc(TOTAL + 1);
#else
    return heap_caps_malloc(TOTAL + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#endif
}

static bool printable(const uint8_t *p, size_t size) {
    if (!*p || p[size-1]) return false;
    for (size_t i = 0; i < size && p[i]; i++)
        if (p[i] < 32 || p[i] > 126) return false;
    return true;
}

static bool parse(const uint8_t *p, size_t n, mx_item *item) {
    if (!p || n < HEADER + 32 + 64 || n > TOTAL || memcmp(p, MAGIC, 4) ||
        !mx_get(p+4) || mx_get(p+12) != n - HEADER - 32 ||
        !printable(p+16, 16) || !printable(p+32, 48)) return false;
    uint32_t abi_version=mx_get(p+80), schema_budget=mx_get(p+84);
    if ((abi_version & 65535)!=MODULA_ABI_V1 || !(abi_version >> 16) ||
        !(schema_budget & 65535) || (schema_budget >> 16)!=MODULA_STATE_MAX ||
        !mx_get(p+88) || mx_get(p+88)>0xffffff || mx_get(p+100)!=2) return false;
    const uint8_t *blob = p + HEADER;
    unsigned bytes = mx_get(p+12);
#ifdef _WIN32
    unsigned pe = mx_get(blob + 60);
    if (mx_get(p+8) || memcmp(blob, "MZ", 2) || pe > bytes - 24 ||
        memcmp(blob + pe, "PE\0\0\x64\x86", 6) || !(blob[pe+23] & 0x20)) return false;
#else
    mx_header h;
    if (!mx_validate(&h, blob, bytes, mx_get(p+8))) return false;
#endif
    uint8_t digest[32];
    if (!hash(p, n - 32, digest) || memcmp(p+n-32, digest, 32)) return false;
    item->identity = mx_get(p+4);
    item->version = abi_version >> 16;
    item->schema = schema_budget & 65535;
    item->accent = mx_get(p+88);
    memcpy(item->icon,p+92,8);
    memcpy(item->name, p+16, 16);
    memcpy(item->description, p+32, 48);
    memcpy(item->digest, digest, 32);
    return true;
}

static void filename(char *name, unsigned bank) {
    snprintf(name, 16, "mx-%02u.mxp", bank);
}

static bool read_bank(unsigned bank, uint8_t *p, mx_item *item) {
    char name[16];
    size_t n = 0;
    if (!p || !bank || bank > 32) return false;
    filename(name, bank);
    return disk->read(name, p, TOTAL+1, &n) == PRESET_OK && parse(p, n, item);
}

void mx_scan(const preset_store *store, mx_item *items) {
    disk = store;
    uint8_t *p = allocate();
    for (unsigned i = 0; i < 32; i++) {
        items[i] = (mx_item){0};
        read_bank(i+1, p, items+i);
    }
    free(p);
}

#ifndef _WIN32
static bool receive(uint8_t *p, size_t n) {
    int64_t deadline = esp_timer_get_time() + 5000000;
    while (n && esp_timer_get_time() < deadline) {
        if (esp_rom_output_rx_one_char(p)) vTaskDelay(1);
        else { p++; n--; }
    }
    return n == 0;
}
static bool serial_package(uint8_t *stage, size_t limit, size_t *received) {
    size_t length;
    puts("MX SIZE");
    fflush(stdout);
    if (!receive(stage, 4)) return false;
    length = mx_get(stage);
    if (length < 32 || length > limit) return false;
    *received=length;
    for (unsigned pos = 0; pos < length; pos += 64) {
        unsigned count = length-pos < 64 ? length-pos : 64;
        printf("MX GET 0 %u %u\n", pos, count);
        fflush(stdout);
        if (!receive(stage+pos, count)) return false;
    }
    return true;
}
#endif

bool mx_stage(mx_item *item) {
    free(stage);
    stage = NULL;
    if (!item) return true;
    *item = (mx_item){0};
    stage = allocate();
    if (!stage) return false;
#ifdef _WIN32
    bool received = disk->read("incoming.mxp", stage, TOTAL+1, &length) == PRESET_OK;
#else
    bool received = serial_package(stage,TOTAL,&length);
#endif
    if (received && parse(stage, length, item)) return true;
    free(stage);
    stage = NULL;
    return false;
}

bool mx_commit(unsigned bank, const mx_item *item) {
    if (!bank || bank > 32) return false;
    char name[16];
    filename(name, bank);
    if (!item) return disk->replace(name, (const uint8_t *)"MX00", 4);
    mx_item current;
    if (!stage || !parse(stage, length, &current) || memcmp(current.digest, item->digest, 32))
        return false;
    return disk->replace(name, stage, length);
}

static uint8_t *verified(unsigned bank, const mx_item *item) {
    mx_item current;
    uint8_t *p = allocate();
    if (read_bank(bank, p, &current) && !memcmp(current.digest, item->digest, 32)) return p;
    free(p);
    return NULL;
}

bool mx_check(unsigned bank, const mx_item *item) {
    uint8_t *p = verified(bank, item);
    if (!p) return false;
    free(p);
    return true;
}

static modula_entry_v1 load_image(uint8_t *p) {
    if (image.entry) return NULL;
    if (!p) return NULL;
    uint32_t bytes = mx_get(p+12);
#ifdef _WIN32
    if (directory[0] && GetTempFileNameW(directory, L"mx", 0, temporary)) {
        HANDLE f = CreateFileW(temporary, GENERIC_WRITE, 0, NULL, TRUNCATE_EXISTING, 0, NULL);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD n = 0;
            bool ok = WriteFile(f, p+HEADER, bytes, &n, NULL) && n == bytes;
            CloseHandle(f);
            f = CreateFileW(temporary, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
            if (f != INVALID_HANDLE_VALUE) {
                mx_item copy;
                if (ok && ReadFile(f, p+HEADER, bytes, &n, NULL) && n == bytes &&
                    GetFileSize(f, NULL) == bytes && parse(p, HEADER+bytes+32, &copy))
                    modula_windows_open(&image, temporary);
                CloseHandle(f);
            }
        }
        if (!image.entry) DeleteFileW(temporary);
    }
#else
    modula_r11_open(&image, p+HEADER, bytes, mx_get(p+8));
#endif
    return image.entry;
}

modula_entry_v1 mx_open(unsigned bank, const mx_item *item) {
    uint8_t *p=verified(bank,item);
    modula_entry_v1 result=load_image(p);
    free(p);
    return result;
}

modula_entry_v1 mx_preview(void) {
    return load_image(stage);
}

bool mx_close(void) {
#ifdef _WIN32
    if (!modula_windows_close(&image)) return false;
    DeleteFileW(temporary);
    return true;
#else
    return modula_r11_close(&image);
#endif
}

/* MXB1 stores the instrument identity, schema, fixed record length,
 * 64-bit occupancy mask and 64 canonical records, followed by SHA-256. */
bool mx_exchange(preset_bank *bank, bool importing, unsigned slot) {
    if (!bank || !bank->size || bank->size>PRESET_MAX ||
        (slot!=PRESET_NONE && (slot<PRESET_USER || slot>=PRESET_COUNT))) return false;
    unsigned bytes=64*bank->size, n=20+bytes+32;
    uint8_t *p=calloc(n+1,1);
    if (!p) return false;
    uint8_t expected[12]={'M','X','B','1'};
    memcpy(expected+4,&bank->identity,4);
    memcpy(expected+8,&bank->schema,2);
    expected[10]=bank->size;
    bool ok=false;
    if (importing) {
        size_t got=0;
#ifdef _WIN32
        if (disk->read("incoming.mxb",p,n+1,&got)!=PRESET_OK) goto done;
#else
        if (!serial_package(p,n,&got)) goto done;
#endif
        uint8_t digest[32];
        if (got!=n || memcmp(p,expected,12) || !hash(p,n-32,digest) ||
            memcmp(digest,p+n-32,32)) goto done;
        ok=preset_import(bank,p+12,p+20,bytes)==PRESET_OK;
    } else {
        memcpy(p,expected,12);
        bool any=false;
        for (unsigned i=0; i<64; i++) {
            if (slot!=PRESET_NONE && slot!=PRESET_USER+i) continue;
            preset_result r=preset_get(bank,PRESET_USER+i,p+20+i*bank->size,bank->size);
            if (r==PRESET_EMPTY) continue;
            if (r!=PRESET_OK) goto done;
            p[12+i/8]|=1u<<(i%8);
            any=true;
        }
        if (!any || !hash(p,n-32,p+n-32)) goto done;
#ifdef _WIN32
        ok=disk->replace("outgoing.mxb",p,n);
#else
        printf("MX BANK %u\n",n);
        for (unsigned i=0;i<n;i+=32) {
            printf("MX DATA ");
            for (unsigned j=i;j<n && j<i+32;j++) printf("%02x",p[j]);
            puts("");
        }
        puts("MX END");
        ok=true;
#endif
    }
done:
    free(p);
    return ok;
}
