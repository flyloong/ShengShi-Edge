#ifndef MOTION_KEYS_H
#define MOTION_KEYS_H

#include <stdint.h>
#include "gesture_lib.h"

#define MOTION_MODE_FLAG 0x2000u
#define MOTION_CONTEXT (MOTION_MODE_FLAG | TRACKING_ENABLE)
#define MOTION_ROTATE_CW 1u
#define MOTION_ROTATE_CCW 2u
#define MOTION_CLICK 4u
#define MOTION_DOUBLE_CLICK 8u
#define MOTION_GESTURE_MASK 15u
#define MOTION_DOUBLE_CLICK_MS 600u
#define DIRECTION_SOURCE_HAND 1u
#define DIRECTION_SOURCE_VOICE 2u

static inline unsigned motion_context(unsigned mask)
{
    return MOTION_CONTEXT | ((mask&MOTION_ROTATE_CW)?ROTATE_CW_ENABLE:0) |
           ((mask&MOTION_ROTATE_CCW)?ROTATE_CCW_ENABLE:0);
}

typedef struct {
    uint32_t first_tick;
    uint8_t pending;
} motion_click_t;

GestureEvent motion_click_update(motion_click_t *click, uint32_t tick, uint32_t hz,
                                 unsigned mask, int pulse);

typedef struct {
    uint32_t started, quiet_until;
    float x,y,signal,baseline,peak;
    uint8_t active, fall_frames;
} air_click_t;

int air_click_update(air_click_t *click,uint32_t tick,uint32_t hz,float x,float y,
                     int reflected,int swipe_or_rotation);

#define MOTION_KEY_QUEUE 4u
#define MOTION_DEFAULT_MIN_SPEED 200u
#define MOTION_MAX_MIN_SPEED 1000u
#define MOTION_DEFAULT_REVERSE_RATIO 90u
#define MOTION_MAX_REVERSE_RATIO 150u
#define MOTION_WINDOW_SAMPLES 9u
#define MOTION_ARC_SAMPLES 13u

typedef struct {
    uint32_t tick;
    float x, y;
} motion_sample_t;

typedef struct {
    motion_sample_t samples[MOTION_ARC_SAMPLES];
    GestureEvent latched, slow_direction;
    motion_sample_t arc_end;
    GestureEvent arc_direction;
    uint16_t arc_speed;
    uint16_t arc_peak;
    uint16_t slow_speed;
    GestureEvent reference_direction, return_direction;
    uint16_t reference_peak, return_speed;
    uint32_t reference_tick, return_tick;
    uint8_t next, count, low_windows;
} motion_swipe_t;

enum {
    MOTION_REJECT_SLOW = 1,
    MOTION_REJECT_RETURN
};

typedef struct {
    GestureEvent direction;
    uint16_t speed;
    uint8_t rejected;
    uint8_t filtered_return;
} motion_detection_t;

typedef struct {
    unsigned horizontal, vertical;
} motion_speed_limits_t;

#define MOTION_DEFAULT_LIMITS {MOTION_DEFAULT_MIN_SPEED, MOTION_DEFAULT_MIN_SPEED}

void motion_rotate_view(unsigned quarter_turns, float *x, float *y);
GestureEvent motion_rotate_direction(unsigned quarter_turns, GestureEvent direction);
motion_detection_t motion_swipe_update(motion_swipe_t *swipe, uint32_t tick, uint32_t hz,
                                      float x, float y, motion_speed_limits_t limits);
motion_detection_t motion_swipe_update_timed(motion_swipe_t *swipe, uint32_t tick, uint32_t hz,
                                           float x, float y, motion_speed_limits_t limits,
                                           uint32_t period_us);
motion_detection_t motion_swipe_update_filtered(motion_swipe_t *swipe, uint32_t tick, uint32_t hz,
                                               float x, float y, motion_speed_limits_t limits,
                                               uint32_t period_us, unsigned reverse_ratio);

typedef struct {
    uint32_t changed_at;
    uint8_t usage;
    uint8_t releasing;
    uint8_t head;
    uint8_t count;
    uint8_t queued[MOTION_KEY_QUEUE];
} motion_keys_t;

void motion_keys_add(motion_keys_t *keys, GestureEvent gesture);
uint8_t motion_keys_poll(motion_keys_t *keys, uint32_t now, uint32_t hz);

typedef struct {
    GestureEvent direction;
    uint32_t tick;
    unsigned source;
} motion_route_t;

void motion_route_add(motion_route_t *route,motion_keys_t *keys,GestureEvent direction,
                      uint32_t now,uint32_t hz,unsigned source,unsigned enabled_sources);

#endif
