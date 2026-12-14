#ifndef OLED_PANEL_H
#define OLED_PANEL_H

#include "FreeRTOS.h"

void oled_panel_init_keys(void);
void oled_panel_service(TickType_t now);

#endif
