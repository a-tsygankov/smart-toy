#include "board.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/i2s_std.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "driver/temperature_sensor.h"
#include "esp_codec_dev.h"
#include "esp_codec_dev_defaults.h"
#include "esp_heap_caps.h"
#include "esp_lcd_co5300.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_touch.h"
#include "esp_lcd_touch_cst9217.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

// A hobby servo's signal pin on the 2.54 mm header, or -1 for none.
// The servo needs its own 5 V supply with a common ground (spec §8).
#ifndef TOY_FRONT_SERVO_GPIO
#define TOY_FRONT_SERVO_GPIO -1
#endif

namespace board {

namespace {

const char* TAG = "board";

// Pins and settings from the board's BSP (waveshare/esp32_s3_touch_amoled_1_75 3.0.1).
constexpr gpio_num_t kI2cScl = GPIO_NUM_14, kI2cSda = GPIO_NUM_15;
constexpr gpio_num_t kI2sMclk = GPIO_NUM_42, kI2sBclk = GPIO_NUM_9, kI2sWs = GPIO_NUM_45;
constexpr gpio_num_t kI2sDout = GPIO_NUM_8, kI2sDin = GPIO_NUM_10, kPowerAmp = GPIO_NUM_46;
constexpr gpio_num_t kLcdCs = GPIO_NUM_12, kLcdClk = GPIO_NUM_38, kLcdRst = GPIO_NUM_39;
constexpr gpio_num_t kLcdD0 = GPIO_NUM_4, kLcdD1 = GPIO_NUM_5, kLcdD2 = GPIO_NUM_6, kLcdD3 = GPIO_NUM_7;
constexpr gpio_num_t kTouchRst = GPIO_NUM_40, kTouchInt = GPIO_NUM_11;
constexpr spi_host_device_t kLcdHost = SPI2_HOST;

// CO5300 start-up sequence for this panel (from the BSP). Columns start at 6.
const uint8_t kFE20[] = {0x20}, k1910[] = {0x10}, k1CA0[] = {0xA0}, kFE00[] = {0x00}, kC480[] = {0x80},
              k3A55[] = {0x55}, k3500[] = {0x00}, k5320[] = {0x20}, k51FF[] = {0xFF}, k63FF[] = {0xFF},
              k2A[] = {0x00, 0x06, 0x01, 0xD7}, k2B[] = {0x00, 0x00, 0x01, 0xD1};
const co5300_lcd_init_cmd_t kLcdInit[] = {
    {0xFE, kFE20, 1, 0}, {0x19, k1910, 1, 0}, {0x1C, k1CA0, 1, 0}, {0xFE, kFE00, 1, 0}, {0xC4, kC480, 1, 0},
    {0x3A, k3A55, 1, 0}, {0x35, k3500, 1, 0}, {0x53, k5320, 1, 0}, {0x51, k51FF, 1, 0}, {0x63, k63FF, 1, 0},
    {0x2A, k2A, 4, 0},   {0x2B, k2B, 4, 600}, {0x11, nullptr, 0, 600}, {0x29, nullptr, 0, 0},
};

i2c_master_bus_handle_t s_i2c = nullptr;
i2s_chan_handle_t s_i2sTx = nullptr, s_i2sRx = nullptr;

constexpr int kStripRows = 16;  // output rows per transfer (466 = 29 x 16 + 2)
constexpr int kMicGainDb = 30;
// The CO5300 takes RGB565 high byte first over QSPI. If colours look wrong on
// a board revision (blue faces), this is the switch to flip.
constexpr bool kSwapBytes = true;

inline uint16_t wire(uint16_t px) { return kSwapBytes ? static_cast<uint16_t>(__builtin_bswap16(px)) : px; }

esp_lcd_panel_handle_t s_panel = nullptr;
esp_lcd_panel_io_handle_t s_io = nullptr;
uint16_t* s_strip[2] = {nullptr, nullptr};
SemaphoreHandle_t s_stripFree = nullptr;  // counts strips the DMA has finished with

esp_codec_dev_handle_t s_spk = nullptr;
esp_codec_dev_handle_t s_mic = nullptr;
esp_lcd_touch_handle_t s_touch = nullptr;
temperature_sensor_handle_t s_temp = nullptr;
float s_dc = 0.0f;

bool IRAM_ATTR onColorDone(esp_lcd_panel_io_handle_t, esp_lcd_panel_io_event_data_t*, void*) {
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(s_stripFree, &woken);
    return woken == pdTRUE;
}

bool initDisplay() {
    s_stripFree = xSemaphoreCreateCounting(2, 2);
    spi_bus_config_t bus = {};  // CO5300_PANEL_BUS_QSPI_CONFIG, spelled out for C++
    bus.sclk_io_num = kLcdClk;
    bus.data0_io_num = kLcdD0;
    bus.data1_io_num = kLcdD1;
    bus.data2_io_num = kLcdD2;
    bus.data3_io_num = kLcdD3;
    bus.max_transfer_sz = kPanel.width * kStripRows * 2;
    if (spi_bus_initialize(kLcdHost, &bus, SPI_DMA_CH_AUTO) != ESP_OK) return false;
    esp_lcd_panel_io_spi_config_t io = CO5300_PANEL_IO_QSPI_CONFIG(kLcdCs, onColorDone, nullptr);
    io.trans_queue_depth = 4;
    if (esp_lcd_new_panel_io_spi(static_cast<esp_lcd_spi_bus_handle_t>(kLcdHost), &io, &s_io) != ESP_OK)
        return false;
    co5300_vendor_config_t vendor = {};
    vendor.init_cmds = kLcdInit;
    vendor.init_cmds_size = sizeof(kLcdInit) / sizeof(kLcdInit[0]);
    vendor.flags.use_qspi_interface = 1;
    esp_lcd_panel_dev_config_t panel = {};
    panel.reset_gpio_num = kLcdRst;
    panel.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
    panel.bits_per_pixel = 16;
    panel.vendor_config = &vendor;
    if (esp_lcd_new_panel_co5300(s_io, &panel, &s_panel) != ESP_OK) return false;
    esp_lcd_panel_set_gap(s_panel, 0x06, 0);
    esp_lcd_panel_reset(s_panel);
    esp_lcd_panel_init(s_panel);
    esp_lcd_panel_disp_on_off(s_panel, true);
    for (auto& s : s_strip) {
        s = static_cast<uint16_t*>(
            heap_caps_malloc(kPanel.width * kStripRows * 2, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
        if (!s) return false;
    }
    // The panel keeps whatever was in its RAM: clear it before turning it up.
    std::memset(s_strip[0], 0, kPanel.width * kStripRows * 2);
    for (int y = 0; y < kPanel.height; y += kStripRows) {
        const int rows = std::min(kStripRows, kPanel.height - y);
        xSemaphoreTake(s_stripFree, portMAX_DELAY);
        esp_lcd_panel_draw_bitmap(s_panel, 0, y, kPanel.width, y + rows, s_strip[0]);
    }
    setBrightness(60);
    ESP_LOGI(TAG, "display %dx%d, %d-row DMA strips", kPanel.width, kPanel.height, kStripRows);
    return true;
}

bool initI2c() {
    if (s_i2c) return true;
    i2c_master_bus_config_t cfg = {};
    cfg.clk_source = I2C_CLK_SRC_DEFAULT;
    cfg.sda_io_num = kI2cSda;
    cfg.scl_io_num = kI2cScl;
    cfg.i2c_port = I2C_NUM_1;
    cfg.flags.enable_internal_pullup = true;
    return i2c_new_master_bus(&cfg, &s_i2c) == ESP_OK;
}

bool initAudio() {
    if (!initI2c()) return false;
    // One I2S port, full duplex: ES8311 (speaker) and ES7210 (mics) share its clocks.
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
    chan.auto_clear = true;  // silence, not old audio, when the speaker starves
    if (i2s_new_channel(&chan, &s_i2sTx, &s_i2sRx) != ESP_OK) return false;
    i2s_std_config_t std = {};
    std.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(kSampleRate);
    std.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_MONO);
    std.gpio_cfg.mclk = kI2sMclk;
    std.gpio_cfg.bclk = kI2sBclk;
    std.gpio_cfg.ws = kI2sWs;
    std.gpio_cfg.dout = kI2sDout;
    std.gpio_cfg.din = kI2sDin;
    i2s_channel_init_std_mode(s_i2sTx, &std);
    i2s_channel_init_std_mode(s_i2sRx, &std);
    i2s_channel_enable(s_i2sTx);
    i2s_channel_enable(s_i2sRx);

    audio_codec_i2s_cfg_t i2sCfg = {};
    i2sCfg.port = I2S_NUM_1;
    i2sCfg.rx_handle = s_i2sRx;
    i2sCfg.tx_handle = s_i2sTx;
    const audio_codec_data_if_t* data = audio_codec_new_i2s_data(&i2sCfg);
    const audio_codec_gpio_if_t* gpio = audio_codec_new_gpio();

    audio_codec_i2c_cfg_t spkI2c = {};
    spkI2c.port = I2C_NUM_1;
    spkI2c.addr = ES8311_CODEC_DEFAULT_ADDR;
    spkI2c.bus_handle = s_i2c;
    es8311_codec_cfg_t es8311 = {};
    es8311.ctrl_if = audio_codec_new_i2c_ctrl(&spkI2c);
    es8311.gpio_if = gpio;
    es8311.codec_mode = ESP_CODEC_DEV_WORK_MODE_DAC;
    es8311.pa_pin = kPowerAmp;
    es8311.use_mclk = true;
    es8311.hw_gain.pa_voltage = 5.0;
    es8311.hw_gain.codec_dac_voltage = 3.3;
    esp_codec_dev_cfg_t spkDev = {};
    spkDev.dev_type = ESP_CODEC_DEV_TYPE_OUT;
    spkDev.codec_if = es8311_codec_new(&es8311);
    spkDev.data_if = data;
    s_spk = spkDev.codec_if ? esp_codec_dev_new(&spkDev) : nullptr;

    audio_codec_i2c_cfg_t micI2c = {};
    micI2c.port = I2C_NUM_1;
    micI2c.addr = ES7210_CODEC_DEFAULT_ADDR;
    micI2c.bus_handle = s_i2c;
    es7210_codec_cfg_t es7210 = {};
    es7210.ctrl_if = audio_codec_new_i2c_ctrl(&micI2c);
    esp_codec_dev_cfg_t micDev = {};
    micDev.dev_type = ESP_CODEC_DEV_TYPE_IN;
    micDev.codec_if = es7210_codec_new(&es7210);
    micDev.data_if = data;
    s_mic = micDev.codec_if ? esp_codec_dev_new(&micDev) : nullptr;
    if (!s_spk || !s_mic) {
        ESP_LOGE(TAG, "codec init failed spk=%p mic=%p", s_spk, s_mic);
        return false;
    }
    // Open both once at 16 kHz and never reconfigure (bench/voice-eval found
    // reopening at run time needs fresh internal DMA memory).
    esp_codec_dev_sample_info_t out = {};
    out.sample_rate = kSampleRate;
    out.channel = 1;
    out.bits_per_sample = 16;
    if (esp_codec_dev_open(s_spk, &out) != ESP_CODEC_DEV_OK) ESP_LOGE(TAG, "speaker open failed");
    esp_codec_dev_set_out_vol(s_spk, 70);
    esp_codec_dev_sample_info_t in = {};
    in.sample_rate = kSampleRate;
    in.channel = 2;
    in.bits_per_sample = 16;
    in.channel_mask = ESP_CODEC_DEV_MAKE_CHANNEL_MASK(0) | ESP_CODEC_DEV_MAKE_CHANNEL_MASK(1);
    if (esp_codec_dev_open(s_mic, &in) != ESP_CODEC_DEV_OK) ESP_LOGE(TAG, "mic open failed");
    esp_codec_dev_set_in_gain(s_mic, kMicGainDb);
    ESP_LOGI(TAG, "audio full duplex at %u Hz (ES8311 out, ES7210 in)", (unsigned)kSampleRate);
    return true;
}

bool initTouch() {
    if (!initI2c()) return false;
    esp_lcd_touch_config_t cfg = {};
    cfg.x_max = kPanel.width;
    cfg.y_max = kPanel.height;
    cfg.rst_gpio_num = kTouchRst;
    cfg.int_gpio_num = kTouchInt;
    cfg.flags.mirror_x = 1;
    cfg.flags.mirror_y = 1;
    esp_lcd_panel_io_handle_t io = nullptr;
    esp_lcd_panel_io_i2c_config_t ioCfg = ESP_LCD_TOUCH_IO_I2C_CST9217_CONFIG();
    ioCfg.scl_speed_hz = 400000;
    if (esp_lcd_new_panel_io_i2c(s_i2c, &ioCfg, &io) != ESP_OK ||
        esp_lcd_touch_new_i2c_cst9217(io, &cfg, &s_touch) != ESP_OK || !s_touch) {
        ESP_LOGE(TAG, "touch init failed");
        return false;
    }
    return true;
}

void initButton() {
    gpio_config_t io = {};
    io.pin_bit_mask = 1ULL << GPIO_NUM_0;  // BOOT
    io.mode = GPIO_MODE_INPUT;
    io.pull_up_en = GPIO_PULLUP_ENABLE;
    gpio_config(&io);
}

void initTemperature() {
    temperature_sensor_config_t cfg = TEMPERATURE_SENSOR_CONFIG_DEFAULT(20, 100);
    if (temperature_sensor_install(&cfg, &s_temp) == ESP_OK) temperature_sensor_enable(s_temp);
}

void initServo() {
    if (TOY_FRONT_SERVO_GPIO < 0) return;
    ledc_timer_config_t t = {};
    t.speed_mode = LEDC_LOW_SPEED_MODE;
    t.duty_resolution = LEDC_TIMER_14_BIT;
    t.timer_num = LEDC_TIMER_1;
    t.freq_hz = 50;
    t.clk_cfg = LEDC_AUTO_CLK;
    ledc_timer_config(&t);
    ledc_channel_config_t c = {};
    c.gpio_num = TOY_FRONT_SERVO_GPIO;
    c.speed_mode = LEDC_LOW_SPEED_MODE;
    c.channel = LEDC_CHANNEL_1;
    c.timer_sel = LEDC_TIMER_1;
    c.duty = 0;  // no pulses: released
    ledc_channel_config(&c);
}

}  // namespace

bool init() {
    initButton();
    initTemperature();
    bool ok = initDisplay();
    ok = initAudio() && ok;
    ok = initTouch() && ok;
    initServo();
    return ok;
}

void present(const uint16_t* fb, int width, int height, int scale) {
    if (!s_panel) return;
    const int outW = width * scale, outH = height * scale;
    int which = 0;
    for (int y0 = 0; y0 < outH; y0 += kStripRows) {
        const int rows = std::min(kStripRows, outH - y0);
        xSemaphoreTake(s_stripFree, portMAX_DELAY);  // this strip's last transfer is done
        uint16_t* dst = s_strip[which];
        for (int r = 0; r < rows; ++r) {
            const uint16_t* src = fb + static_cast<size_t>((y0 + r) / scale) * width;
            uint16_t* row = dst + static_cast<size_t>(r) * outW;
            if (scale == 1) {
                for (int x = 0; x < outW; ++x) row[x] = wire(src[x]);
            } else {
                for (int x = 0; x < width; ++x) {
                    const uint16_t px = wire(src[x]);
                    for (int k = 0; k < scale; ++k) row[x * scale + k] = px;
                }
            }
        }
        esp_lcd_panel_draw_bitmap(s_panel, 0, y0, outW, y0 + rows, dst);
        which ^= 1;
    }
}

void setBrightness(int percent) {
    if (!s_io) return;
    // CO5300 brightness register 0x51 (WRDISBV), sent as a QSPI write command.
    const uint8_t v = static_cast<uint8_t>(std::clamp(percent, 0, 100) * 255 / 100);
    esp_lcd_panel_io_tx_param(s_io, static_cast<int>((0x02u << 24) | (0x51u << 8)), &v, 1);
}

size_t micRead(int16_t* out, size_t n) {
    static int16_t raw[2 * 320];
    n = std::min<size_t>(n, 320);
    if (!s_mic || esp_codec_dev_read(s_mic, raw, static_cast<int>(n * 4)) != ESP_CODEC_DEV_OK) return 0;
    for (size_t i = 0; i < n; ++i) {  // interleaved (MIC1, MIC2): send MIC1, without its DC offset
        const float x = static_cast<float>(raw[2 * i]);
        s_dc += 0.001f * (x - s_dc);
        const float y = x - s_dc;
        out[i] = static_cast<int16_t>(std::clamp(y, -32768.0f, 32767.0f));
    }
    return n;
}

void speakerWrite(const int16_t* pcm, size_t n) {
    if (s_spk) esp_codec_dev_write(s_spk, const_cast<int16_t*>(pcm), static_cast<int>(n * 2));
}

void setVolume(int percent) {
    if (s_spk) esp_codec_dev_set_out_vol(s_spk, std::clamp(percent, 0, 100));
}

namespace {
int s_touchX = 0, s_touchY = 0;
}  // namespace

bool touchPressed() {
    if (!s_touch) return false;
    esp_lcd_touch_read_data(s_touch);
    uint16_t x[1], y[1], strength[1];
    uint8_t count = 0;
    // get_coordinates works on every esp_lcd_touch 1.x (get_data only from 1.2).
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
    const bool got = esp_lcd_touch_get_coordinates(s_touch, x, y, strength, &count, 1);
#pragma GCC diagnostic pop
    if (got && count > 0) {
        s_touchX = x[0];
        s_touchY = y[0];
    }
    return got && count > 0;
}

void touchPoint(int& x, int& y) {
    x = s_touchX;
    y = s_touchY;
}

bool bootPressed() { return gpio_get_level(GPIO_NUM_0) == 0; }

float temperatureC() {
    float c = -1000.0f;
    if (s_temp) temperature_sensor_get_celsius(s_temp, &c);
    return c;
}

bool hasServo() { return TOY_FRONT_SERVO_GPIO >= 0; }

void servoDegrees(float deg) {
    if (!hasServo()) return;
    // 0.5 ms .. 2.5 ms pulse in a 20 ms period, 14-bit duty
    const float us = 500.0f + std::clamp(deg, 0.0f, 180.0f) / 180.0f * 2000.0f;
    const uint32_t duty = static_cast<uint32_t>(us / 20000.0f * 16383.0f);
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1);
}

void servoOff() {
    if (!hasServo()) return;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, 0);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1);
}

}  // namespace board
