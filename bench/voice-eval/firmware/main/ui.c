// Round 466x466 AMOLED UI: one "Listen" button when idle; "Answer" + "Stop" while listening; "Stop" while speaking.
#include "ui.h"

#include <stdio.h>
#include "bsp/esp-bsp.h"
#include "esp_log.h"
#include "lvgl.h"

static const char *TAG = "ui";

static ui_button_cb s_cb;
static lv_obj_t *s_status, *s_transcript, *s_reply, *s_metrics, *s_ring;
static lv_obj_t *s_btn_listen, *s_btn_answer, *s_btn_stop;

#define C_BG lv_color_hex(0x000000)
#define C_FG lv_color_hex(0xF2F2F2)
#define C_DIM lv_color_hex(0x8A8F98)
#define C_LISTEN lv_color_hex(0x2F6FED)
#define C_ANSWER lv_color_hex(0x1E9E5A)
#define C_STOP lv_color_hex(0xD8413A)
#define C_RING_IDLE lv_color_hex(0x30343B)
#define C_RING_SPEECH lv_color_hex(0x3DDC84)

static void on_click(lv_event_t *e)
{
    const ui_btn_t b = (ui_btn_t)(intptr_t)lv_event_get_user_data(e);
    printf("UI_TOUCH | %s\n", b == UI_BTN_LISTEN ? "listen" : (b == UI_BTN_ANSWER ? "answer" : "stop"));
    if (s_cb) s_cb(b);
}

static lv_obj_t *make_button(lv_obj_t *parent, const char *text, lv_color_t color, int w, int h, const lv_font_t *font,
                             ui_btn_t id)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(b, color, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_white(), 0);
    lv_obj_center(l);
    lv_obj_add_event_cb(b, on_click, LV_EVENT_CLICKED, (void *)(intptr_t)id);
    return b;
}

static lv_obj_t *make_label(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, int width)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_width(l, width);
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    lv_label_set_text(l, "");
    return l;
}

void ui_init(ui_button_cb cb)
{
    s_cb = cb;
    bsp_display_lock(0);
    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, C_BG, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    s_ring = lv_obj_create(scr);  // speech indicator around the edge of the round panel
    lv_obj_set_size(s_ring, 458, 458);
    lv_obj_center(s_ring);
    lv_obj_set_style_radius(s_ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(s_ring, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_ring, 6, 0);
    lv_obj_set_style_border_color(s_ring, C_RING_IDLE, 0);
    lv_obj_clear_flag(s_ring, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);

    s_status = make_label(scr, &lv_font_montserrat_28, C_FG, 300);
    lv_obj_align(s_status, LV_ALIGN_TOP_MID, 0, 62);
    s_transcript = make_label(scr, &lv_font_montserrat_20, C_FG, 330);
    lv_obj_align(s_transcript, LV_ALIGN_TOP_MID, 0, 112);
    s_reply = make_label(scr, &lv_font_montserrat_20, lv_color_hex(0x9CC3FF), 330);
    lv_obj_align(s_reply, LV_ALIGN_TOP_MID, 0, 230);
    s_metrics = make_label(scr, &lv_font_montserrat_14, C_DIM, 280);
    lv_obj_align(s_metrics, LV_ALIGN_BOTTOM_MID, 0, -36);

    s_btn_listen = make_button(scr, "Listen", C_LISTEN, 210, 210, &lv_font_montserrat_40, UI_BTN_LISTEN);
    lv_obj_align(s_btn_listen, LV_ALIGN_CENTER, 0, 20);
    s_btn_answer = make_button(scr, "Answer", C_ANSWER, 150, 84, &lv_font_montserrat_28, UI_BTN_ANSWER);
    lv_obj_align(s_btn_answer, LV_ALIGN_BOTTOM_MID, -82, -78);
    s_btn_stop = make_button(scr, "Stop", C_STOP, 150, 84, &lv_font_montserrat_28, UI_BTN_STOP);
    lv_obj_align(s_btn_stop, LV_ALIGN_BOTTOM_MID, 82, -78);
    bsp_display_unlock();
    ui_set_mode(UI_IDLE);
    ESP_LOGI(TAG, "ready");
}

static void show(lv_obj_t *o, bool on)
{
    if (on) lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

void ui_set_mode(ui_mode_t m)
{
    bsp_display_lock(0);
    show(s_btn_listen, m == UI_IDLE);
    show(s_btn_answer, m == UI_LISTENING);
    show(s_btn_stop, m != UI_IDLE);
    // while speaking, Stop is the only button: centre it
    lv_obj_align(s_btn_stop, LV_ALIGN_BOTTOM_MID, m == UI_LISTENING ? 82 : 0, -78);
    show(s_transcript, m != UI_IDLE);
    show(s_reply, m == UI_SPEAKING || m == UI_THINKING);
    switch (m) {
    case UI_IDLE: lv_label_set_text(s_status, "On-device voice"); break;
    case UI_LISTENING: lv_label_set_text(s_status, "Listening..."); break;
    case UI_THINKING: lv_label_set_text(s_status, "Thinking..."); break;
    case UI_SPEAKING: lv_label_set_text(s_status, "Speaking"); break;
    }
    lv_obj_set_style_border_color(s_ring, C_RING_IDLE, 0);
    bsp_display_unlock();
    printf("UI_MODE | %s\n", m == UI_IDLE ? "idle" : m == UI_LISTENING ? "listening" : m == UI_THINKING ? "thinking" : "speaking");
}

void ui_set_hearing(bool speech)
{
    bsp_display_lock(0);
    lv_obj_set_style_border_color(s_ring, speech ? C_RING_SPEECH : C_RING_IDLE, 0);
    bsp_display_unlock();
}

void ui_set_transcript(const char *text)
{
    bsp_display_lock(0);
    lv_label_set_text(s_transcript, text);
    bsp_display_unlock();
}

void ui_set_reply(const char *text)
{
    bsp_display_lock(0);
    lv_label_set_text(s_reply, text);
    bsp_display_unlock();
}

void ui_set_metrics(const char *text)
{
    bsp_display_lock(0);
    lv_label_set_text(s_metrics, text);
    bsp_display_unlock();
}
