#pragma once
#include <stdbool.h>

// Panel + touch + LVGL with small internal draw buffers (replaces bsp_display_start). Lock with bsp_display_lock().
bool display_start(void);
void display_set_brightness(int percent);
