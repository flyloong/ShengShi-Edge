#include "direction_pad.h"

static pad_direction_t classify(pad_direction_t active, const pad_map_t *map, float x, float y)
{
    if (!(x >= 0 && x <= 9 && y >= 0 && y <= 5)) return PAD_NONE;

    float horizontal = (x - map->center_x) / map->span_x;
    float vertical = (y - map->center_y) / map->span_y;
    float abs_x = horizontal < 0 ? -horizontal : horizontal;
    float abs_y = vertical < 0 ? -vertical : vertical;
    pad_direction_t side = horizontal < 0 ? PAD_LEFT : PAD_RIGHT;
    pad_direction_t up_down = vertical < 0 ? PAD_UP : PAD_DOWN;

    if (abs_x >= PAD_ENTER && abs_x - abs_y >= PAD_AXIS_MARGIN) return side;
    if (abs_y >= PAD_ENTER && abs_y - abs_x >= PAD_AXIS_MARGIN) return up_down;
    if (active == side && abs_x >= PAD_EXIT && abs_y - abs_x < PAD_AXIS_MARGIN) return active;
    if (active == up_down && abs_y >= PAD_EXIT && abs_x - abs_y < PAD_AXIS_MARGIN) return active;
    return PAD_NONE;
}

void direction_pad_update_mapped(direction_pad_t *pad, const pad_map_t *map, bool tracking, float x, float y)
{
    pad_direction_t candidate = tracking ? classify(pad->active, map, x, y) : PAD_NONE;
    if (candidate == PAD_NONE) {
        *pad = (direction_pad_t){0};
        return;
    }

    if (candidate != pad->candidate) {
        pad->candidate = candidate;
        pad->stable = 0;
    }
    if (pad->stable < PAD_CONFIRM_FRAMES) ++pad->stable;
    if (pad->stable == PAD_CONFIRM_FRAMES) pad->active = candidate;
}

void direction_pad_update(direction_pad_t *pad, bool tracking, float x, float y)
{
    static const pad_map_t map = PAD_DEFAULT_MAP;
    direction_pad_update_mapped(pad, &map, tracking, x, y);
}

uint8_t direction_pad_usage(pad_direction_t direction)
{
    static const uint8_t usages[] = {0, 0x52, 0x51, 0x50, 0x4f};
    return usages[direction];
}
