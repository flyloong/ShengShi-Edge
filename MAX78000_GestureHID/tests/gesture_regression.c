#include <stdio.h>
#include <math.h>
#include "gesture_lib.h"
#include "motion_keys.h"

static const motion_speed_limits_t default_limits=MOTION_DEFAULT_LIMITS;

static void image(int pixels[60], double x, double y, int visible)
{
    for (int i=0;i<60;++i) {
        double dx=i%10-x, dy=i/10-y;
        pixels[i]=100;
        if (visible) pixels[i]+=(int)(2600*exp(-(dx*dx+dy*dy)/1.5));
    }
}

static motion_detection_t detect(motion_swipe_t *swipe, int frame, const GestureResult *result)
{
    if (result->state==2 || result->gesture==GEST_ROTATE_CW || result->gesture==GEST_ROTATE_CCW ||
        result->gesture==GEST_ERROR_OVERRANGE) {
        *swipe=(motion_swipe_t){0};
        return (motion_detection_t){0};
    }
    return motion_swipe_update(swipe,(uint32_t)frame*13200,1000000,result->x,result->y,default_limits);
}

static void configure(void)
{
    configGesture(NULL);
    setGestureContext(motion_context(MOTION_ROTATE_CW|MOTION_ROTATE_CCW));
    setAnalogRotationFactor(0);
    forceTrackingCalibration();
}

static int test_swipe(int direction, int duration, int expected_pass) {
    configure();
    static const GestureEvent expected[]={GEST_SWIPE_RIGHT,GEST_SWIPE_LEFT,GEST_SWIPE_DOWN,GEST_SWIPE_UP};
    int accepted=0, rejected=0, unexpected=0, fired_at=-1, valid_until=-1;
    uint16_t speed=0;
    motion_swipe_t swipe={0};
    for(int frame=0;frame<190;frame++) {
        int pixels[60];
        /* Hold a hand inside the array beyond the library's dynamic timeout.
           Move it across interior positions and leave it visible afterward. */
        double t=(frame-100)/(double)duration;
        t=t<0?0:t>1?1:t;
        double x=direction==0 ? 1.3+6.4*t : direction==1 ? 7.7-6.4*t : 4.5;
        double y=direction==2 ? .8+3.4*t : direction==3 ? 4.2-3.4*t : 2.5;
        image(pixels,x,y,frame>=28);
        GestureResult r;runGesture(pixels,&r);
        if (r.x>=0 && r.y>=0) valid_until=frame;
        motion_detection_t stroke=detect(&swipe,frame,&r);
        if (stroke.direction==GEST_NONE) continue;
        if (stroke.direction!=expected[direction] || frame<100) ++unexpected;
        if (stroke.rejected) ++rejected;
        else { ++accepted; fired_at=frame; }
        speed=stroke.speed;
    }
    printf(" direction=%d frames=%d accepted=%d rejected=%d speed=%u fired_at=%d visible_until=%d unexpected=%d\n",
           direction,duration,accepted,rejected,(unsigned)speed,fired_at,valid_until,unexpected);
    return !unexpected && valid_until==189 &&
        (expected_pass?(accepted==1 && !rejected && fired_at<100+duration):(!accepted && rejected==1));
}

static int test_arc(int direction, int duration, int bend_positive, int horizontal) {
    configure();
    motion_swipe_t swipe={0};
    GestureEvent expected=horizontal?(direction>0?GEST_SWIPE_RIGHT:GEST_SWIPE_LEFT):
                                       (direction>0?GEST_SWIPE_DOWN:GEST_SWIPE_UP);
    int accepted=0, rejected=0, unexpected=0, fired_at=-1;
    for (int frame=0;frame<175;++frame) {
        double t=(frame-100)/(double)duration;
        t=t<0?0:t>1?1:t;
        double x=direction>0?3.2+3.6*t:6.8-3.6*t;
        double edge=4.12-.63*t;
        double y=edge-.78*4*t*(1-t);
        if (!bend_positive) y=5-y;
        int pixels[60];
        image(pixels,horizontal?x:y*9/5,horizontal?y:x*5/9,frame>=28);
        GestureResult result;
        runGesture(pixels,&result);
        motion_detection_t stroke=detect(&swipe,frame,&result);
        if (stroke.direction==GEST_NONE) continue;
        if (stroke.direction!=expected || frame<100) ++unexpected;
        if (stroke.rejected) ++rejected;
        else { ++accepted; fired_at=frame; }
    }
    printf(" %s arc: direction=%d frames=%d bend=%d accepted=%d rejected=%d unexpected=%d fired_at=%d\n",
           horizontal?"horizontal":"vertical",direction,duration,bend_positive,accepted,rejected,unexpected,fired_at);
    return !unexpected && (duration<20?(accepted==1 && !rejected && fired_at>=100 && fired_at<=100+duration+5):
                                                    (!accepted && rejected>=1));
}

static int test_circle(int direction, int stationary, int duration, double phase) {
    configure();
    int matches=0, unexpected=0, false_swipes=0;
    motion_swipe_t swipe={0};
    for(int frame=0;frame<170;frame++) {
        int pixels[60];
        double angle=phase+direction*6.283185307179586*(frame-40)/duration;
        double x=stationary?4.5:4.5+2.45*cos(angle);
        double y=stationary?2.5:2.5+1.9*sin(angle);
        image(pixels,x,y,frame>=40 && frame<=40+duration);
        GestureResult r;runGesture(pixels,&r);
        motion_detection_t stroke=detect(&swipe,frame,&r);
        if(stroke.direction!=GEST_NONE && !stroke.rejected) ++false_swipes;
        if(r.gesture==GEST_NONE || r.gesture==GEST_ERROR) continue;
        printf(" event=%d frame=%d",r.gesture,frame);
        if(!stationary && r.gesture==(direction>0?GEST_ROTATE_CW:GEST_ROTATE_CCW)) ++matches;
        else ++unexpected;
    }
    printf(" %s direction=%d frames=%d phase=%.2f expected_events=%d unexpected=%d false_swipes=%d\n",
           stationary?"stationary":"circle",direction,duration,phase,matches,unexpected,false_swipes);
    return unexpected==0 && false_swipes==0 && (stationary || matches==1);
}

static int test_arc_reversal(int horizontal)
{
    configure();
    motion_swipe_t swipe={0};
    unsigned count=0;
    GestureEvent forward=horizontal?GEST_SWIPE_RIGHT:GEST_SWIPE_DOWN;
    GestureEvent reverse=horizontal?GEST_SWIPE_LEFT:GEST_SWIPE_UP;
    GestureEvent expected[]={forward,reverse,forward};
    for (int frame=0;frame<168;++frame) {
        double phase=(frame-100)/12.0;
        phase=phase<0?0:phase>3?3:phase;
        int segment=(int)phase;
        double t=phase-segment;
        double x=segment%2?6.8-3.6*t:3.2+3.6*t;
        double y=4.1-.88*4*t*(1-t);
        int pixels[60];
        image(pixels,horizontal?x:y*9/5,horizontal?y:x*5/9,frame>=28);
        GestureResult result;
        runGesture(pixels,&result);
        motion_detection_t stroke=detect(&swipe,frame,&result);
        if (stroke.direction==GEST_NONE || stroke.rejected) continue;
        printf(" %s arc reversal event=%d frame=%d\n",horizontal?"horizontal":"vertical",stroke.direction,frame);
        if (count>=3 || stroke.direction!=expected[count]) return 0;
        ++count;
    }
    return count==3;
}

static int test_diagonal(void)
{
    configure();
    motion_swipe_t swipe={0};
    for (int frame=0;frame<150;++frame) {
        double t=(frame-100)/14.0;
        t=t<0?0:t>1?1:t;
        int pixels[60];
        image(pixels,2+5*t,1.25+2.5*t,frame>=28);
        GestureResult result;
        runGesture(pixels,&result);
        motion_detection_t stroke=detect(&swipe,frame,&result);
        if (stroke.direction!=GEST_NONE && !stroke.rejected) return 0;
    }
    return 1;
}

static int test_rearm(void)
{
    motion_swipe_t swipe={0};
    int right=0,left=0;
    for (unsigned frame=0;frame<61;++frame) {
        float x=frame<10?1.f:frame<20?1.f+(frame-10)*.32f:
                frame<34?4.2f:frame<44?4.2f+(frame-34)*.32f:
                frame<47?7.4f:7.4f-(frame-47)*.42f;
        motion_detection_t stroke=motion_swipe_update(&swipe,frame*13200,1000000,x,2.5f,default_limits);
        if (stroke.rejected) continue;
        right+=stroke.direction==GEST_SWIPE_RIGHT;
        left+=stroke.direction==GEST_SWIPE_LEFT;
    }
    printf(" continuous view rearm: right=%d left=%d\n",right,left);
    return right==2 && left==1;
}

static int test_output(void) {
    motion_keys_t keys={0};
    motion_keys_add(&keys,GEST_ROTATE_CW);
    motion_keys_add(&keys,GEST_ROTATE_CCW);
    if (motion_keys_poll(&keys,0,1000)) return 0;
    motion_keys_add(&keys,GEST_SWIPE_UP);
    motion_keys_add(&keys,GEST_SWIPE_UP);
    motion_keys_add(&keys,GEST_SWIPE_DOWN);
    motion_keys_add(&keys,GEST_SWIPE_LEFT);
    if (motion_keys_poll(&keys,1,1000)!=0x52 || motion_keys_poll(&keys,125,1000)!=0x52 ||
        motion_keys_poll(&keys,126,1000) || motion_keys_poll(&keys,185,1000) ||
        motion_keys_poll(&keys,186,1000)!=0x52 || motion_keys_poll(&keys,311,1000) ||
        motion_keys_poll(&keys,371,1000)!=0x51 || motion_keys_poll(&keys,496,1000) ||
        motion_keys_poll(&keys,556,1000)!=0x50 || motion_keys_poll(&keys,681,1000)) return 0;
    motion_keys_add(&keys,GEST_SWIPE_RIGHT);
    return motion_keys_poll(&keys,741,1000)==0x4f &&
           motion_keys_poll(&keys,866,1000)==0 &&
           motion_keys_poll(&keys,926,1000)==0;
}

static int test_view(unsigned turns, motion_speed_limits_t limits, int rejected)
{
    static const GestureEvent expected[]={GEST_SWIPE_RIGHT,GEST_SWIPE_DOWN,GEST_SWIPE_LEFT,GEST_SWIPE_UP};
    motion_swipe_t swipe={0};
    unsigned matched=0;
    for (unsigned i=0;i<55;++i) {
        float x=i<10?2.f:i<24?2.f+(i-10)*.32f:6.48f;
        float y=2.5f;
        motion_rotate_view(turns,&x,&y);
        motion_detection_t stroke=motion_swipe_update(&swipe,i*13200,1000000,x,y,limits);
        if (stroke.direction==GEST_NONE) continue;
        if (stroke.direction!=expected[turns] || stroke.rejected!=rejected) return 0;
        ++matched;
    }
    if (motion_rotate_direction(turns,GEST_SWIPE_RIGHT)!=expected[turns] ||
        motion_rotate_direction(turns,GEST_ROTATE_CW)!=GEST_ROTATE_CW ||
        motion_rotate_direction(turns,GEST_ROTATE_CCW)!=GEST_ROTATE_CCW) return 0;
    printf(" orientation=%u limits=%u/%u direction=%d rejected=%d matches=%u\n",
           turns*90,limits.horizontal,limits.vertical,expected[turns],rejected,matched);
    return matched==1;
}

static int test_long_integration_windows(void)
{
    const uint32_t period=19600;
    for(unsigned axis=0;axis<2;++axis) {
        motion_swipe_t swipe={0};
        unsigned matches=0;
        for(unsigned i=0;i<34;++i) {
            float progress=i<5?0.f:i<16?(i-5)*.064f:.704f;
            float x=axis?4.5f:1.35f+9*progress;
            float y=axis?.75f+5*progress:2.5f;
            motion_detection_t stroke=motion_swipe_update_timed(&swipe,i*period,1000000,x,y,default_limits,period);
            if (stroke.direction==GEST_NONE) continue;
            if (stroke.rejected || stroke.direction!=(axis?GEST_SWIPE_DOWN:GEST_SWIPE_RIGHT) || i>=16) return 0;
            ++matches;
        }
        if (matches!=1) return 0;
    }
    return 1;
}

static int test_reverse_ratio(unsigned axis, uint32_t period, unsigned ratio, unsigned returning_frames,
                              unsigned expected_reverse, unsigned expected_filtered)
{
    motion_swipe_t swipe={0};
    unsigned outbound_frames=period>15000?7:10;
    unsigned outbound=0, reverse=0, filtered=0;
    GestureEvent first=axis?GEST_SWIPE_UP:GEST_SWIPE_LEFT;
    GestureEvent back=axis?GEST_SWIPE_DOWN:GEST_SWIPE_RIGHT;
    /* The return overshoots the first starting point by 7% of the view. */
    for (unsigned i=0;i<90;++i) {
        int frame=(int)i-16;
        float position=.72f;
        if (frame>=0 && (unsigned)frame<outbound_frames) position-=.56f*frame/outbound_frames;
        else if (frame>=0) {
            unsigned after=(unsigned)frame-outbound_frames;
            if (after<returning_frames) position=.16f+.63f*after/returning_frames;
            else {
                after-=returning_frames;
                position=after<outbound_frames?.79f-.60f*after/outbound_frames:.19f;
            }
        }
        motion_detection_t result=motion_swipe_update_filtered(&swipe,i*period,1000000,
            axis?4.5f:position*9,axis?position*5:2.5f,default_limits,period,ratio);
        if (result.direction==first && !result.rejected) ++outbound;
        if (result.direction==back && !result.rejected) ++reverse;
        if ((result.direction==back && result.rejected==MOTION_REJECT_RETURN) || result.filtered_return) ++filtered;
    }
    printf(" reverse ratio=%u axis=%u period=%u return_frames=%u accepted=%u/%u filtered=%u\n",
           ratio,axis,period,returning_frames,outbound,reverse,filtered);
    return outbound==2 && reverse==expected_reverse && filtered==expected_filtered;
}

static int test_click_sequences(void)
{
    motion_click_t click={0};
    const unsigned both=MOTION_CLICK|MOTION_DOUBLE_CLICK;
    return MOTION_DEFAULT_REVERSE_RATIO==90 && motion_context(0)==MOTION_CONTEXT &&
           motion_context(MOTION_ROTATE_CW)==(MOTION_CONTEXT|ROTATE_CW_ENABLE) &&
           motion_context(MOTION_ROTATE_CCW)==(MOTION_CONTEXT|ROTATE_CCW_ENABLE) &&
           motion_context(MOTION_DOUBLE_CLICK)==MOTION_CONTEXT &&
           motion_click_update(&click,0,1000,0,1)==GEST_NONE &&
           motion_click_update(&click,10,1000,MOTION_CLICK,1)==GEST_CLICK &&
           motion_click_update(&click,100,1000,both,1)==GEST_NONE &&
           motion_click_update(&click,700,1000,both,1)==GEST_DOUBLE_CLICK &&
           motion_click_update(&click,900,1000,both,1)==GEST_NONE &&
           motion_click_update(&click,1501,1000,both,0)==GEST_CLICK &&
           motion_click_update(&click,2000,1000,MOTION_DOUBLE_CLICK,1)==GEST_NONE &&
           motion_click_update(&click,2601,1000,MOTION_DOUBLE_CLICK,0)==GEST_NONE &&
           motion_click_update(&click,3000,1000,both,1)==GEST_NONE &&
           motion_click_update(&click,3601,1000,both,1)==GEST_CLICK &&
           motion_click_update(&click,4000,1000,both,1)==GEST_DOUBLE_CLICK;
}

static int test_air_clicks(int moving)
{
    const unsigned period=13200, hz=1000000;
    motion_click_t click={0};
    air_click_t air={0};
    unsigned pulses=0,doubles=0,singles=0;
    for (unsigned frame=0;frame<132;++frame) {
        unsigned step=frame>=20?(frame-20)%28:28;
        int level=450;
        float x=1.2f;
        if (frame>=20 && frame<76 && step<12) {
            level+=step<6?(int)step*100:(12-(int)step)*100;
            if (moving) x+=(float)step*.6f;
        }
        int pulse=air_click_update(&air,frame*period,hz,x,2.5f,level,0);
        if (pulse) ++pulses;
        GestureEvent event=motion_click_update(&click,frame*period,hz,MOTION_CLICK|MOTION_DOUBLE_CLICK,pulse);
        if (event==GEST_DOUBLE_CLICK) ++doubles;
        if (event==GEST_CLICK) ++singles;
    }
    printf(" Optical click waveform: moving=%d pulses=%u double=%u single=%u\n",moving,pulses,doubles,singles);
    return pulses==(moving?0u:2u) && doubles==(moving?0u:1u) && singles==0;
}

static int test_direction_route(void)
{
    motion_route_t route={0};
    motion_keys_t keys={0};
    motion_route_add(&route,&keys,GEST_SWIPE_UP,100,1000,DIRECTION_SOURCE_VOICE,DIRECTION_SOURCE_HAND);
    if (keys.count) return 0;
    motion_route_add(&route,&keys,GEST_SWIPE_LEFT,200,1000,DIRECTION_SOURCE_HAND,DIRECTION_SOURCE_VOICE);
    if (keys.count) return 0;
    motion_route_add(&route,&keys,GEST_SWIPE_LEFT,200,1000,DIRECTION_SOURCE_HAND,3);
    motion_route_add(&route,&keys,GEST_SWIPE_LEFT,250,1000,DIRECTION_SOURCE_VOICE,3);
    if (keys.count!=1) return 0;
    motion_route_add(&route,&keys,GEST_SWIPE_LEFT,300,1000,DIRECTION_SOURCE_HAND,3);
    motion_route_add(&route,&keys,GEST_SWIPE_DOWN,350,1000,DIRECTION_SOURCE_VOICE,3);
    return keys.count==3 && keys.queued[2]==0x51;
}

int main(void) {
    int passed=0;
    for(int repeat=0;repeat<2;repeat++) for(int d=0;d<4;d++) passed+=test_swipe(d,17,1);
    for(int d=0;d<4;d++) passed+=test_swipe(d,32,0);
    passed+=test_circle(1,0,52,0);
    passed+=test_circle(-1,0,52,0);
    passed+=test_circle(1,0,39,0);
    passed+=test_circle(-1,0,39,0);
    passed+=test_circle(1,1,52,0);
    passed+=test_circle(1,0,52,1.5707963268);
    passed+=test_circle(-1,0,52,1.5707963268);
    for (int axis=0;axis<2;++axis) {
        for(int d=-1;d<=1;d+=2) {
            passed+=test_arc(d,12,1,axis);
            passed+=test_arc(d,12,0,axis);
            passed+=test_arc(d,25,1,axis);
        }
        passed+=test_arc_reversal(axis);
    }
    passed+=test_diagonal();
    passed+=test_rearm();
    for (unsigned turns=0;turns<4;++turns) {
        passed+=test_view(turns,(motion_speed_limits_t){200,350},turns&1);
        passed+=test_view(turns,(motion_speed_limits_t){350,200},!(turns&1));
    }
    int extended=test_long_integration_windows();
    int output=test_output();
    int reverse=1;
    for (unsigned axis=0;axis<2;++axis) {
        reverse &= test_reverse_ratio(axis,13167,63,21,0,1);
        reverse &= test_reverse_ratio(axis,19889,63,14,0,1);
        reverse &= test_reverse_ratio(axis,13167,63,13,1,0);
        reverse &= test_reverse_ratio(axis,13167,0,21,1,0);
        reverse &= test_reverse_ratio(axis,13167,90,13,0,1);
    }
    printf("%s %d/43 synthetic cases (four-direction swipes/arcs, rearm, circles, four orientations, independent axis thresholds), extended integration windows=%s, HID queue=%s\n",
           passed==43 && output && extended?"PASS":"FAIL",passed,extended?"PASS":"FAIL",output?"PASS":"FAIL");
    printf("Reverse ratio regression: %s\n",reverse?"PASS":"FAIL");
    int clicks=test_click_sequences() && test_air_clicks(0) && test_air_clicks(1);
    printf("Click and gesture configuration: %s\n",clicks?"PASS":"FAIL");
    int routing=test_direction_route();
    printf("Dual-input direction routing: %s\n",routing?"PASS":"FAIL");
    return passed==43 && output && extended && reverse && clicks && routing?0:1;
}
