#ifndef OLED_DISPLAY_H
#define OLED_DISPLAY_H

#include <stdint.h>

enum { OLED_WIDTH = 128, OLED_HEIGHT = 64, OLED_FRAME_BYTES = OLED_WIDTH * OLED_HEIGHT / 8 };

/* Run after the board has initialized its I2C1 PMIC bus, before the scheduler. */
int oled_display_init(unsigned *address, unsigned *scl_hz);

/* Send at most one changed span. Returns 1 if written, 0 if already current. */
int oled_display_update(unsigned address, const uint8_t frame[OLED_FRAME_BYTES]);

#endif
