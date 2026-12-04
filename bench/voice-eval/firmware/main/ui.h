#pragma once
#include <stdbool.h>

typedef enum { UI_BTN_LISTEN, UI_BTN_ANSWER, UI_BTN_STOP } ui_btn_t;
typedef enum { UI_IDLE, UI_LISTENING, UI_THINKING, UI_SPEAKING } ui_mode_t;
typedef void (*ui_button_cb)(ui_btn_t b);

void ui_init(ui_button_cb cb);
// All setters take the display lock; do not call them from inside an LVGL event callback.
void ui_set_mode(ui_mode_t m);
void ui_set_hearing(bool speech);
void ui_set_transcript(const char *text);
void ui_set_reply(const char *text);
void ui_set_metrics(const char *text);
