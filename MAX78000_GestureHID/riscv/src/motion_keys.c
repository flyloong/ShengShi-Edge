#include "motion_keys.h"
#include "range_settings.h"

GestureEvent motion_click_update(motion_click_t *click, uint32_t tick, uint32_t hz,
                                 unsigned mask, int pulse)
{
    if (!(mask&MOTION_DOUBLE_CLICK)) {
        click->pending=0;
        return pulse && (mask&MOTION_CLICK) ? GEST_CLICK : GEST_NONE;
    }

    GestureEvent event=GEST_NONE;
    if (click->pending && tick-click->first_tick>hz/10*(MOTION_DOUBLE_CLICK_MS/100)) {
        click->pending=0;
        if (mask&MOTION_CLICK) event=GEST_CLICK;
    }
    if (pulse) {
        if (click->pending) {
            click->pending=0;
            return GEST_DOUBLE_CLICK;
        }
        click->first_tick=tick;
        click->pending=1;
    }
    return event;
}

static float magnitude(float value)
{
    return value < 0 ? -value : value;
}

int air_click_update(air_click_t *click,uint32_t tick,uint32_t hz,float x,float y,
                     int reflected,int swipe_or_rotation)
{
    int visible=x>=0 && x<=9 && y>=0 && y<=5;
    float level=visible && reflected>0?(float)reflected:0;
    click->signal+=(level-click->signal)*.55f;
    if (swipe_or_rotation) {
        click->active=0;
        click->baseline=click->signal;
        click->quiet_until=tick+hz/8;
        return 0;
    }
    if (click->quiet_until && (int32_t)(tick-click->quiet_until)<0) return 0;
    click->quiet_until=0;

    if (!click->active) {
        float rise=click->baseline*.25f;
        if (rise<200.f) rise=200.f;
        if (visible && click->signal>=550.f && click->signal-click->baseline>=rise) {
            click->started=tick;
            click->x=x; click->y=y;
            click->peak=click->signal;
            click->fall_frames=0;
            click->active=1;
        } else {
            float gain=click->signal<click->baseline?.26f:.06f;
            click->baseline+=(click->signal-click->baseline)*gain;
        }
        return 0;
    }

    uint32_t elapsed=tick-click->started;
    if (elapsed>hz/2 || (visible && (magnitude(x-click->x)>1.5f || magnitude(y-click->y)>.9f))) {
        click->active=0;
        click->baseline=click->signal;
        return 0;
    }
    if (click->signal>click->peak) click->peak=click->signal;
    float drop=(click->peak-click->baseline)*.55f;
    if (drop<140.f) drop=140.f;
    if (elapsed>=hz*6/100 && click->peak-click->signal>=drop) {
        if (++click->fall_frames>=2) {
            click->active=0;
            click->baseline=click->signal;
            click->quiet_until=tick+hz/12;
            return 1;
        }
    } else click->fall_frames=0;
    return 0;
}

static motion_sample_t sample_back(const motion_swipe_t *swipe, unsigned offset)
{
    return swipe->samples[(swipe->next+MOTION_ARC_SAMPLES-1-offset)%MOTION_ARC_SAMPLES];
}

static float axis_position(motion_sample_t point, int horizontal)
{
    return horizontal ? point.x : point.y;
}

static float median_axis(const motion_swipe_t *swipe, unsigned offset, int horizontal)
{
    float a=axis_position(sample_back(swipe,offset),horizontal);
    float b=axis_position(sample_back(swipe,offset+1),horizontal);
    float c=axis_position(sample_back(swipe,offset+2),horizontal);
    if ((a<=b && b<=c) || (c<=b && b<=a)) return b;
    return (b<=a && a<=c) || (c<=a && a<=b) ? a : c;
}

static int horizontal_direction(GestureEvent direction)
{
    return direction==GEST_SWIPE_RIGHT || direction==GEST_SWIPE_LEFT;
}

static float direction_sign(GestureEvent direction)
{
    return direction==GEST_SWIPE_RIGHT || direction==GEST_SWIPE_DOWN ? 1.f : -1.f;
}

static GestureEvent swipe_direction(int horizontal, float travel)
{
    if (horizontal) return travel>0 ? GEST_SWIPE_RIGHT : GEST_SWIPE_LEFT;
    return travel>0 ? GEST_SWIPE_DOWN : GEST_SWIPE_UP;
}

/* Rotate a normalized view, then express it in the classifier's 9×5 extent. */
void motion_rotate_view(unsigned quarter_turns, float *x, float *y)
{
    if (!(*x>=0 && *x<=9 && *y>=0 && *y<=5)) return;
    float previous_x=*x, previous_y=*y;
    switch (quarter_turns) {
    case 1: *x=9-previous_y*9/5; *y=previous_x*5/9; break;
    case 2: *x=9-previous_x; *y=5-previous_y; break;
    case 3: *x=previous_y*9/5; *y=5-previous_x*5/9; break;
    }
}

GestureEvent motion_rotate_direction(unsigned quarter_turns, GestureEvent direction)
{
    static const GestureEvent clockwise[]={GEST_SWIPE_UP,GEST_SWIPE_RIGHT,GEST_SWIPE_DOWN,GEST_SWIPE_LEFT};
    for (unsigned i=0;i<4;++i)
        if (direction==clockwise[i]) return clockwise[(i+quarter_turns)%4];
    return direction;
}

static unsigned speed_limit(motion_speed_limits_t limits, GestureEvent direction)
{
    return horizontal_direction(direction)?limits.horizontal:limits.vertical;
}

static uint16_t speed_units(float speed)
{
    return speed>=UINT16_MAX ? UINT16_MAX : (uint16_t)speed;
}

static motion_detection_t consider_swipe(motion_swipe_t *swipe, GestureEvent direction, uint16_t speed,
                                         uint16_t peak, uint32_t tick, unsigned reverse_ratio)
{
    const motion_detection_t none={0};
    if (direction==swipe->latched) return none;

    GestureEvent reference=swipe->reference_direction;
    int reverse=reverse_ratio && reference!=GEST_NONE && direction!=reference &&
                horizontal_direction(direction)==horizontal_direction(reference);
    if (reverse && (uint32_t)peak*100u < (uint32_t)swipe->reference_peak*reverse_ratio) {
        swipe->latched=GEST_NONE;
        swipe->return_direction=direction;
        swipe->return_tick=tick;
        if (speed>swipe->return_speed) swipe->return_speed=speed;
        return none;
    }

    int filtered_return=swipe->return_direction!=GEST_NONE && swipe->return_direction!=direction;
    swipe->return_direction=GEST_NONE;
    swipe->return_speed=0;
    swipe->latched=direction;
    swipe->low_windows=0;
    swipe->reference_direction=direction;
    swipe->reference_tick=tick;
    swipe->reference_peak=peak;
    return (motion_detection_t){direction,speed,0,(uint8_t)filtered_return};
}

/* Use the wider path to distinguish a stroke with a dominant axis from a
   diagonal or one that reverses. Coordinates already share the same scale. */
static GestureEvent curved_swipe(const motion_swipe_t *swipe, motion_sample_t last, uint32_t hz,
                                 unsigned intervals, float *speed)
{
    if (swipe->count<=intervals) return GEST_NONE;
    motion_sample_t first=sample_back(swipe,intervals);
    float dx=last.x-first.x, dy=last.y-first.y;
    int horizontal=magnitude(dx)>magnitude(dy);
    float travel=horizontal?dx:dy;
    float length=magnitude(travel);
    uint32_t elapsed=last.tick-first.tick;
    if (!elapsed || length<.18f || magnitude(horizontal?dy:dx)>.55f*length) return GEST_NONE;

    float side_min=axis_position(first,!horizontal), side_max=side_min;
    float reverse=0, previous=axis_position(first,horizontal);
    float sign=travel>0?1.f:-1.f;
    for (unsigned i=intervals;i>0;--i) {
        motion_sample_t point=sample_back(swipe,i-1);
        float main=axis_position(point,horizontal);
        float side=axis_position(point,!horizontal);
        float advance=(main-previous)*sign;
        if (advance<0) reverse-=advance;
        if (side<side_min) side_min=side;
        if (side>side_max) side_max=side;
        previous=main;
    }
    if (reverse>.12f*length || side_max-side_min>.70f*length) return GEST_NONE;
    *speed=length*100.f*hz/elapsed;
    return swipe_direction(horizontal,travel);
}

static motion_detection_t finish_arc(motion_swipe_t *swipe, motion_sample_t last, uint32_t hz,
                                     motion_speed_limits_t limits, unsigned settle_intervals,
                                     unsigned reverse_ratio)
{
    const motion_detection_t none={0};
    if (swipe->arc_direction==GEST_NONE) return none;

    int horizontal=horizontal_direction(swipe->arc_direction);
    float sign=direction_sign(swipe->arc_direction);
    float advance=axis_position(last,horizontal)-axis_position(swipe->arc_end,horizontal);
    float side=axis_position(last,!horizontal)-axis_position(swipe->arc_end,!horizontal);
    if (last.tick-swipe->arc_end.tick>hz/5 || advance*sign<-.045f || magnitude(side)>.12f) {
        swipe->arc_direction=GEST_NONE;
        return none;
    }

    motion_sample_t recent=sample_back(swipe,settle_intervals);
    /* A circle continues on the other axis after crossing a tangent. Confirm
       the curved swipe when the hand settles or turns back inside the view. */
    int settled=magnitude(last.x-recent.x)<=.035f && magnitude(last.y-recent.y)<=.035f;
    motion_sample_t turning=sample_back(swipe,1);
    motion_sample_t before=sample_back(swipe,2);
    float incoming=(axis_position(turning,horizontal)-axis_position(before,horizontal))*sign;
    float outgoing=(axis_position(last,horizontal)-axis_position(turning,horizontal))*sign;
    float turn_side=axis_position(last,!horizontal)-axis_position(before,!horizontal);
    int reversed=incoming>=.008f && outgoing<=-.008f && magnitude(turn_side)<=.035f;
    if (!settled && !reversed) return none;

    GestureEvent direction=swipe->arc_direction;
    swipe->arc_direction=GEST_NONE;
    swipe->slow_direction=GEST_NONE;
    swipe->slow_speed=0;
    if (direction==swipe->latched) return none;
    if (swipe->arc_speed<speed_limit(limits,direction))
        return (motion_detection_t){direction,swipe->arc_speed,MOTION_REJECT_SLOW};
    return consider_swipe(swipe,direction,swipe->arc_speed,swipe->arc_peak,last.tick,reverse_ratio);
}

static unsigned window_intervals(uint32_t target_us, uint32_t period_us, unsigned max_intervals)
{
    unsigned intervals=(target_us+period_us/2)/period_us;
    if (intervals<2) return 2;
    return intervals<max_intervals ? intervals : max_intervals;
}

motion_detection_t motion_swipe_update_filtered(motion_swipe_t *swipe, uint32_t tick, uint32_t hz,
                                               float x, float y, motion_speed_limits_t limits,
                                               uint32_t period_us, unsigned reverse_ratio)
{
    const motion_detection_t none = {0};
    if (!hz || !(x>=0 && x<=9 && y>=0 && y<=5)) {
        *swipe = (motion_swipe_t){0};
        return none;
    }

    motion_sample_t last = {tick,x/9.f,y/5.f};
    swipe->samples[swipe->next] = last;
    swipe->next = (swipe->next + 1) % MOTION_ARC_SAMPLES;
    if (swipe->count < MOTION_ARC_SAMPLES) ++swipe->count;
    if (!period_us) period_us=RANGE_DEFAULT_PERIOD_US;
    unsigned straight_intervals=window_intervals(105000,period_us,MOTION_WINDOW_SAMPLES-1);
    unsigned arc_intervals=window_intervals(158000,period_us,MOTION_ARC_SAMPLES-1);
    unsigned settle_intervals=window_intervals(39500,period_us,3);
    if (swipe->count<=straight_intervals) return none;

    motion_sample_t first=sample_back(swipe,straight_intervals);
    motion_sample_t middle=sample_back(swipe,straight_intervals/2);
    uint32_t elapsed=tick-first.tick;
    if (!elapsed) return none;
    float dx=last.x-first.x, dy=last.y-first.y;
    int horizontal=magnitude(dx)>magnitude(dy);
    float net=horizontal?dx:dy;
    float distance=magnitude(net);
    float scale=100.f*hz/elapsed;
    float speed=distance*scale;
    /* Compare two short medians on the same 105 ms baseline. The classifier's
       geometry still uses the unfiltered points and keeps its existing timing. */
    float ratio_dx=dx, ratio_dy=dy;
    if (reverse_ratio && swipe->count>straight_intervals+2) {
        ratio_dx=median_axis(swipe,0,1)-median_axis(swipe,straight_intervals,1);
        ratio_dy=median_axis(swipe,0,0)-median_axis(swipe,straight_intervals,0);
        elapsed=sample_back(swipe,1).tick-sample_back(swipe,straight_intervals+1).tick;
        if (elapsed) scale=100.f*hz/elapsed;
    }
    GestureEvent reference=swipe->reference_direction;
    if (reverse_ratio && reference!=GEST_NONE) {
        float along=(horizontal_direction(reference)?ratio_dx:ratio_dy)*direction_sign(reference)*scale;
        if (along>=60 && swipe->return_direction==GEST_NONE) {
            uint16_t peak=speed_units(along);
            if (peak>swipe->reference_peak) swipe->reference_peak=peak;
            swipe->reference_tick=tick;
        } else if (tick-swipe->reference_tick>hz/2 && swipe->return_direction==GEST_NONE) {
            swipe->reference_direction=GEST_NONE;
        }
    }
    if (swipe->return_direction!=GEST_NONE && tick-swipe->return_tick>hz/12) {
        motion_detection_t returned={swipe->return_direction,swipe->return_speed,MOTION_REJECT_RETURN};
        swipe->return_direction=GEST_NONE;
        swipe->return_speed=0;
        return returned;
    }

    motion_detection_t arc=finish_arc(swipe,last,hz,limits,settle_intervals,reverse_ratio);
    if (arc.direction!=GEST_NONE) return arc;

    /* Rearm only after slowing down; a long stroke yields one key press. */
    unsigned rearm=(swipe->latched!=GEST_NONE?speed_limit(limits,swipe->latched):
                    horizontal?limits.horizontal:limits.vertical)*3/5;
    if (rearm>100) rearm=100;
    if (rearm<35) rearm=35;
    if (speed<rearm) {
        if (swipe->low_windows<3 && ++swipe->low_windows==3) {
            motion_detection_t slow={swipe->slow_direction,swipe->slow_speed,MOTION_REJECT_SLOW};
            swipe->latched=GEST_NONE;
            swipe->slow_direction=GEST_NONE;
            swipe->slow_speed=0;
            if (slow.direction!=GEST_NONE) return slow;
        }
    } else {
        swipe->low_windows=0;
    }

    float first_main=horizontal?middle.x-first.x:middle.y-first.y;
    float last_main=net-first_main;
    float first_side=horizontal?middle.y-first.y:middle.x-first.x;
    float last_side=(horizontal?dy:dx)-first_side;
    /* Both halves must point the same way. Reject sideways motion and the
       changing tangent of a curved stroke before considering its speed. */
    int straight=distance>=.14f && first_main*last_main>0 &&
        magnitude(first_side)<=.32f*magnitude(first_main) &&
        magnitude(last_side)<=.32f*magnitude(last_main) &&
        magnitude(first_side*last_main-last_side*first_main)<=.28f*magnitude(first_main*last_main);
    GestureEvent direction=GEST_NONE;
    if (straight) {
        direction=swipe_direction(horizontal,net);
    } else {
        direction=curved_swipe(swipe,last,hz,arc_intervals,&speed);
    }
    if (direction==GEST_NONE) return none;
    if (direction==swipe->latched) return none;
    uint16_t measured=speed_units(speed);
    float projected=(horizontal_direction(direction)?ratio_dx:ratio_dy)*direction_sign(direction)*scale;
    uint16_t peak=projected>0?speed_units(projected):0;
    if (!straight) {
        int arc_horizontal=horizontal_direction(direction);
        float progress=axis_position(last,arc_horizontal)-axis_position(sample_back(swipe,settle_intervals),arc_horizontal);
        if (progress*direction_sign(direction)>=.035f) {
            if (swipe->arc_direction!=direction) {
                swipe->arc_speed=measured;
                swipe->arc_peak=peak;
            } else {
                if (measured>swipe->arc_speed) swipe->arc_speed=measured;
                if (peak>swipe->arc_peak) swipe->arc_peak=peak;
            }
            swipe->arc_direction=direction;
            swipe->arc_end=last;
        }
        return none;
    }
    if (swipe->arc_direction==direction) swipe->arc_direction=GEST_NONE;
    if (measured<speed_limit(limits,direction)) {
        /* Wait for the segment to end before reporting it as slow; the hand
           may still be accelerating through the first qualifying window. */
        if (direction!=swipe->slow_direction || measured>swipe->slow_speed) {
            swipe->slow_direction=direction;
            swipe->slow_speed=measured;
        }
        return none;
    }
    swipe->slow_direction=GEST_NONE;
    swipe->slow_speed=0;
    return consider_swipe(swipe,direction,measured,peak,tick,reverse_ratio);
}

motion_detection_t motion_swipe_update_timed(motion_swipe_t *swipe, uint32_t tick, uint32_t hz,
                                           float x, float y, motion_speed_limits_t limits,
                                           uint32_t period_us)
{
    return motion_swipe_update_filtered(swipe,tick,hz,x,y,limits,period_us,0);
}

motion_detection_t motion_swipe_update(motion_swipe_t *swipe, uint32_t tick, uint32_t hz,
                                      float x, float y, motion_speed_limits_t limits)
{
    return motion_swipe_update_timed(swipe,tick,hz,x,y,limits,RANGE_DEFAULT_PERIOD_US);
}

void motion_route_add(motion_route_t *route,motion_keys_t *keys,GestureEvent direction,
                      uint32_t now,uint32_t hz,unsigned source,unsigned enabled_sources)
{
    if (!(source&enabled_sources) || direction<GEST_SWIPE_LEFT || direction>GEST_SWIPE_DOWN) return;
    if (route->source!=source && route->direction==direction && now-route->tick<hz/6) return;
    motion_keys_add(keys,direction);
    *route=(motion_route_t){direction,now,source};
}

void motion_keys_add(motion_keys_t *keys, GestureEvent gesture)
{
    uint8_t usage;
    switch (gesture) {
    case GEST_SWIPE_UP:    usage = 0x52; break;
    case GEST_SWIPE_DOWN:  usage = 0x51; break;
    case GEST_SWIPE_LEFT:  usage = 0x50; break;
    case GEST_SWIPE_RIGHT: usage = 0x4f; break;
    default: return;
    }

    if (keys->count == MOTION_KEY_QUEUE) return;
    keys->queued[(keys->head + keys->count) % MOTION_KEY_QUEUE] = usage;
    ++keys->count;
}

uint8_t motion_keys_poll(motion_keys_t *keys, uint32_t now, uint32_t hz)
{
    if (keys->usage) {
        if (now - keys->changed_at < hz / 8) return keys->usage;
        keys->usage = 0;
        keys->releasing = 1;
        keys->changed_at = now;
        return 0;
    }

    /* A repeat of the same swipe needs a zero report between both presses. */
    if (keys->releasing && now - keys->changed_at < hz * 60 / 1000) return 0;
    keys->releasing = 0;
    if (keys->count) {
        keys->usage = keys->queued[keys->head];
        keys->head = (keys->head + 1) % MOTION_KEY_QUEUE;
        --keys->count;
        keys->changed_at = now;
    }
    return keys->usage;
}
