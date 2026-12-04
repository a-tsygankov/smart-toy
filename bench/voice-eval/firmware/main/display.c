// Display bring-up with small internal draw buffers.
//
// bsp_display_start() (BSP 3.0.1) registers 50-row draw buffers in PSRAM. PSRAM is not DMA-capable for the
// QSPI panel, so every flush allocates a 46 KB internal DMA bounce buffer; with the TTS engine's
// block reserved there is no such block left and flushes fail with ESP_ERR_NO_MEM. Two 12-row buffers in
// internal SRAM (2 x 11 KB, taken once at boot) need no bounce buffer at all.
#include "display.h"

#include "bsp/display.h"
#include "bsp/esp32_s3_touch_amoled_1_75.h"
#include "bsp/touch.h"
#include "esp_lcd_panel_io.h"
#include "esp_log.h"
#include "esp_lv_adapter.h"

static const char *TAG = "display";
#define DRAW_ROWS 12

static esp_lcd_panel_io_handle_t s_io;

static void rounder_cb(lv_event_t *e)  // CO5300 needs even start and odd end coordinates
{
    lv_area_t *a = (lv_area_t *)lv_event_get_param(e);
    a->x1 = (a->x1 >> 1) << 1;
    a->y1 = (a->y1 >> 1) << 1;
    a->x2 = ((a->x2 >> 1) << 1) + 1;
    a->y2 = ((a->y2 >> 1) << 1) + 1;
}

void display_set_brightness(int percent)
{
    if (!s_io) return;
    uint8_t v = (uint8_t)((percent < 0 ? 0 : percent > 100 ? 100 : percent) * 255 / 100);
    esp_lcd_panel_io_tx_param(s_io, (0x02 << 24) | (0x51 << 8), &v, 1);  // QSPI write, WRDISBV
}

bool display_start(void)
{
    bsp_display_cfg_t cfg = {
        .lv_adapter_cfg = ESP_LV_ADAPTER_DEFAULT_CONFIG(),
        .rotation = ESP_LV_ADAPTER_ROTATE_0,
        .tear_avoid_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_NONE,
        .touch_flags = {.swap_xy = 0, .mirror_x = 1, .mirror_y = 1},
    };
    if (esp_lv_adapter_init(&cfg.lv_adapter_cfg) != ESP_OK) return false;
    esp_lcd_panel_handle_t panel = NULL;
    const bsp_display_config_t dcfg = {.max_transfer_sz = BSP_LCD_H_RES * DRAW_ROWS * 2};
    if (bsp_display_new(&dcfg, &panel, &s_io) != ESP_OK) return false;
    esp_lv_adapter_display_config_t disp_cfg = {
        .panel = panel,
        .panel_io = s_io,
        .profile = {
            .interface = ESP_LV_ADAPTER_PANEL_IF_OTHER,
            .rotation = cfg.rotation,
            .hor_res = BSP_LCD_H_RES,
            .ver_res = BSP_LCD_V_RES,
            .buffer_height = DRAW_ROWS,
            .use_psram = false,
            .enable_ppa_accel = false,
            .require_double_buffer = true,
        },
        .tear_avoid_mode = cfg.tear_avoid_mode,
    };
    lv_display_t *disp = esp_lv_adapter_register_display(&disp_cfg);
    if (!disp) return false;
    lv_display_add_event_cb(disp, rounder_cb, LV_EVENT_INVALIDATE_AREA, NULL);
    esp_lcd_touch_handle_t tp = NULL;
    if (bsp_touch_new(&cfg, &tp) == ESP_OK && tp) {
        const esp_lv_adapter_touch_config_t tcfg = ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(disp, tp);
        if (!esp_lv_adapter_register_touch(&tcfg)) ESP_LOGE(TAG, "touch registration failed");
    } else {
        ESP_LOGE(TAG, "touch init failed");
    }
    display_set_brightness(100);
    if (esp_lv_adapter_start() != ESP_OK) return false;
    ESP_LOGI(TAG, "%dx%d, %d-row internal draw buffers x2", BSP_LCD_H_RES, BSP_LCD_V_RES, DRAW_ROWS);
    return true;
}
