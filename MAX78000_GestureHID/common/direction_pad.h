#ifndef DIRECTION_PAD_H
#define DIRECTION_PAD_H

#include <stdbool.h>
#include <stdint.h>

typedef enum { PAD_NONE, PAD_UP, PAD_DOWN, PAD_LEFT, PAD_RIGHT } pad_direction_t;

#define PAD_ENTER 0.34f
#define PAD_EXIT 0.24f
#define PAD_AXIS_MARGIN 0.12f
#define PAD_CONFIRM_FRAMES 3u

typedef struct {
    pad_direction_t active;
    pad_direction_t candidate;
    uint8_t stable;
} direction_pad_t;

typedef struct {
    float center_x, center_y, span_x, span_y;
} pad_map_t;

#define PAD_DEFAULT_MAP {4.5f, 2.5f, 4.5f, 2.5f}

void direction_pad_update(direction_pad_t *pad, bool tracking, float x, float y);
void direction_pad_update_mapped(direction_pad_t *pad, const pad_map_t *map, bool tracking, float x, float y);
uint8_t direction_pad_usage(pad_direction_t direction);

#endif
