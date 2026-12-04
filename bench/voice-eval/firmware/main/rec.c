// Evaluation recordings on the microSD card: what the device heard and what it said, plus a CSV log.
//   /sdcard/VOICE/Unnnn.WAV  utterance fed to the recognizer (16 kHz mono)
//   /sdcard/VOICE/Rnnnn.WAV  spoken reply as synthesized (24 kHz mono)
//   /sdcard/VOICE/Lnnnn.WAV  self-test (loopback) phrase as synthesized
//   /sdcard/VOICE/LOG.CSV    one line per turn: index, kind, transcript / text, metrics
// 8.3 names: the FATFS build has long file names disabled.
#include "rec.h"

#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "bsp/esp32_s3_touch_amoled_1_75.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "driver/sdmmc_host.h"

static const char *TAG = "rec";
#define DIR_PATH BSP_SD_MOUNT_POINT "/VOICE"

static bool s_ok;
static int s_next = 1;

bool rec_init(void)
{
    // Same slot setup as bsp_sdcard_mount() (1-bit, CLK 2 / CMD 1 / D0 3), plus a DMA bounce buffer taken at boot:
    // otherwise every transfer from a PSRAM buffer allocates one at run time, and internal SRAM is gone by then.
    const esp_vfs_fat_sdmmc_mount_config_t mcfg = {.format_if_mount_failed = false, .max_files = 4,
                                                   .allocation_unit_size = 16 * 1024};
    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.dma_aligned_buffer = heap_caps_aligned_alloc(64, 4096, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.clk = BSP_SD_CLK;
    slot.cmd = BSP_SD_CMD;
    slot.d0 = BSP_SD_D0;
    slot.d1 = slot.d2 = slot.d3 = GPIO_NUM_NC;
    slot.cd = SDMMC_SLOT_NO_CD;
    slot.wp = SDMMC_SLOT_NO_WP;
    slot.width = 1;
    esp_err_t err = esp_vfs_fat_sdmmc_mount(BSP_SD_MOUNT_POINT, &host, &slot, &mcfg, &bsp_sdcard);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "no microSD card (%s): recordings off", esp_err_to_name(err));
        return false;
    }
    mkdir(DIR_PATH, 0775);
    DIR *d = opendir(DIR_PATH);
    if (!d) { ESP_LOGW(TAG, "cannot open " DIR_PATH); return false; }
    struct dirent *e;
    while ((e = readdir(d))) {
        const char c = e->d_name[0];
        if ((c == 'U' || c == 'R' || c == 'L') && strlen(e->d_name) >= 5) {
            const int n = atoi(e->d_name + 1);
            if (n >= s_next) s_next = n + 1;
        }
    }
    closedir(d);
    s_ok = true;
    const uint64_t mb = bsp_sdcard ? (uint64_t)bsp_sdcard->csd.capacity * bsp_sdcard->csd.sector_size / (1024 * 1024) : 0;
    ESP_LOGI(TAG, "microSD %llu MB mounted, recordings in " DIR_PATH ", next turn %04d", mb, s_next);
    return true;
}

bool rec_enabled(void) { return s_ok; }
int rec_next_turn(void) { return s_ok ? s_next++ : 0; }

void rec_path(char kind, int turn, char *out, size_t cap) { snprintf(out, cap, DIR_PATH "/%c%04d.WAV", kind, turn); }

static void put_header(FILE *f, int rate, uint32_t data_bytes)
{
    struct __attribute__((packed)) {
        char riff[4]; uint32_t size; char wave[4];
        char fmt[4]; uint32_t fmt_size; uint16_t format, channels; uint32_t rate, byte_rate; uint16_t align, bits;
        char data[4]; uint32_t data_size;
    } h = {{'R', 'I', 'F', 'F'}, 36 + data_bytes, {'W', 'A', 'V', 'E'}, {'f', 'm', 't', ' '}, 16, 1, 1,
           (uint32_t)rate, (uint32_t)rate * 2, 2, 16, {'d', 'a', 't', 'a'}, data_bytes};
    fseek(f, 0, SEEK_SET);
    fwrite(&h, sizeof(h), 1, f);
}

rec_wav_t *rec_wav_open(const char *path, int rate)
{
    if (!s_ok) return NULL;
    FILE *f = fopen(path, "wb");
    if (!f) { ESP_LOGW(TAG, "cannot create %s", path); return NULL; }
    rec_wav_t *w = heap_caps_calloc(1, sizeof(*w), MALLOC_CAP_SPIRAM);
    w->buf = heap_caps_malloc(4096, MALLOC_CAP_SPIRAM);  // = DMA bounce buffer size: one SD transfer per flush
    if (w->buf) setvbuf(f, w->buf, _IOFBF, 4096);
    w->f = f;
    w->rate = rate;
    put_header(f, rate, 0);
    return w;
}

void rec_wav_write(rec_wav_t *w, const int16_t *pcm, int n)
{
    if (w && n > 0) w->samples += fwrite(pcm, 2, n, w->f);
}

void rec_wav_close(rec_wav_t *w)
{
    if (!w) return;
    put_header(w->f, w->rate, w->samples * 2);
    fclose(w->f);
    heap_caps_free(w->buf);
    heap_caps_free(w);
}

void rec_wav_save(const char *path, const int16_t *pcm, int n, int rate)
{
    rec_wav_t *w = rec_wav_open(path, rate);
    rec_wav_write(w, pcm, n);
    rec_wav_close(w);
}

void rec_log(const char *fmt, ...)
{
    if (!s_ok) return;
    FILE *f = fopen(DIR_PATH "/LOG.CSV", "a");
    if (!f) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}
