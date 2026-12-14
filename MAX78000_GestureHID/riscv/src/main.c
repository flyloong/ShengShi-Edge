#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include "mxc_device.h"
#include "mxc_errors.h"
#include "mxc_sys.h"
#include "uart.h"
#include "tmr.h"
#include "mxc_delay.h"
#include "gesture_ipc.h"
#include "gesture_lib.h"
#include "wire.h"
#include "direction_pad.h"
#include "motion_keys.h"
#include "range_settings.h"
#include "pad_uart.h"
#include "voice_wire.h"
#include "voice_modes.h"

#ifndef APP_UART_BAUD
#define APP_UART_BAUD 921600
#endif
#define PIXEL_FRAME_STRIDE (APP_UART_BAUD>=230400 ? 1u : 2u)

static uint8_t tx_queue[6144];
static unsigned tx_read, tx_write;
static uint32_t tx_drops, processed, gaps, last_sequence, last_tick, frame_period_us;
static unsigned streaming, stream_pixels=1, report_events=1;
static GestureResult result;
static GestureEvent pending_event;
static int latest_pixels[60];
static uint8_t led_level=15;
static direction_pad_t pad;
static motion_keys_t motion_keys;
static motion_swipe_t motion_swipe;
static motion_click_t motion_click;
static air_click_t air_click;
static motion_route_t direction_route;
static unsigned direction_source=DIRECTION_SOURCE_HAND;
static unsigned hand_directions=1;
static uint32_t voice_source_since;
static unsigned extra_gestures;
static GestureEvent last_motion;
static uint32_t motion_count, motion_sequence;
static motion_speed_limits_t min_speed=MOTION_DEFAULT_LIMITS;
static unsigned reverse_ratio=MOTION_DEFAULT_REVERSE_RATIO;
static unsigned orientation;
static uint16_t last_swipe_speed;
static uint32_t slow_swipe_count, return_swipe_count;
static GestureEvent last_swipe;
static uint8_t last_swipe_rejected;
static pad_map_t pad_map = PAD_DEFAULT_MAP;
static uint16_t pad_map_milli[4] = {4500,2500,4500,2500};
static int pad_enabled=1, pad_tracking;
static uint8_t pad_output, pad_test_key;
static uint32_t pad_test_start;
static int pad_send_status;
static int oled_reset_trail=1;
static uint8_t oled_last_hand, oled_last_voice;
static const char *const event_names[] = {"none","click","rotate_cw","rotate_ccw",
    "swipe_left","swipe_right","swipe_up","swipe_down","reserved","wave",
    "linger_to_click","sensor_overrange","error","double_click"};

static int serial_read(void)
{
    uint32_t read=gesture_ipc.debug_rx_read;
    if (read == gesture_ipc.debug_rx_write) return -1;
    ipc_barrier();
    int value=gesture_ipc.debug_rx[read % DEBUG_RX_CAPACITY];
    ipc_barrier();
    gesture_ipc.debug_rx_read=read+1;
    return value;
}

static void serial_pump(void) {
    while (tx_read != tx_write) {
        unsigned length = tx_write>tx_read ? tx_write-tx_read : sizeof(tx_queue)-tx_read;
        unsigned n=MXC_UART_WriteTXFIFO(MXC_UART3, tx_queue+tx_read, length);
        if (!n) break;
        tx_read=(tx_read+n)%sizeof(tx_queue);
    }
}
static int serial_send(const void *data, unsigned length) {
    const uint8_t *p=data;
    serial_pump();
    unsigned free_bytes=(tx_read+sizeof(tx_queue)-tx_write-1)%sizeof(tx_queue);
    if (length>free_bytes) { ++tx_drops; return 0; }
    for (unsigned i=0;i<length;++i) { tx_queue[tx_write]=p[i]; tx_write=(tx_write+1)%sizeof(tx_queue); }
    return 1;
}
static unsigned protocol2, in_command, replies, camera_continuous, camera_discard;
static uint16_t command_seq;
static uint32_t camera_offset;
static const char *const voice_names[]={"SHANG","XIA","ZUO","YOU","Unknown","Silence"};
static const GestureEvent voice_directions[]={GEST_SWIPE_UP,GEST_SWIPE_DOWN,GEST_SWIPE_LEFT,GEST_SWIPE_RIGHT};
static int packet_send(unsigned type,unsigned channel,uint16_t seq,const void *p,unsigned n) {
    uint8_t b[WIRE_MAX+16]; unsigned len=wire_encode(b,type,channel,seq,p,n);
    return len?serial_send(b,len):0;
}

static void clear_gestures(void)
{
    pad = (direction_pad_t){0};
    motion_swipe = (motion_swipe_t){0};
    motion_click = (motion_click_t){0};
    air_click = (air_click_t){0};
    pad_tracking = 0;
    pad_send_status = 1;
}

static void pad_clear(void)
{
    clear_gestures();
    motion_keys = (motion_keys_t){0};
    direction_route = (motion_route_t){0};
}

static uint32_t pad_ack_age(uint32_t now, pad_uart_status_t link)
{
    uint32_t ticks_per_ms = gesture_ipc.tick_hz / 1000;
    return link.ack_count && ticks_per_ms ? (now - link.ack_tick) / ticks_per_ms : UINT32_MAX;
}

static pad_uart_status_t pad_link_status(void)
{
    uint32_t count=gesture_ipc.pad_ack_count;
    ipc_barrier();
    uint32_t key_flags=gesture_ipc.pad_ack_key_flags;
    return (pad_uart_status_t){count,gesture_ipc.pad_ack_tick,(uint8_t)key_flags,(uint8_t)(key_flags>>8)};
}

static void oled_publish(int frame, int visible)
{
    volatile oled_view_t *view=&gesture_ipc.oled_view;
    uint32_t now=MXC_TMR_GetCount(MXC_TMR2);
    pad_uart_status_t link=pad_link_status();
    ++view->revision;
    ipc_barrier();
    view->source=(uint8_t)direction_source;
    view->orientation=(uint8_t)orientation;
    view->sensor=(uint8_t)gesture_ipc.state;
    view->link_ready=pad_ack_age(now,link)<250 && (link.ack_flags&VW_READY);
    view->output_enabled=pad_enabled!=0;
    view->hand=oled_last_hand;
    view->voice=oled_last_voice;
    view->voice_state=(uint8_t)gesture_ipc.kws_state;
    if (oled_reset_trail) {
        view->trail_head=view->trail_count=0;
        view->point=(oled_point_t){-1,-1};
        oled_reset_trail=0;
    }
    if (frame) {
        view->peak=(int16_t)result.maxpixel;
        if (visible) {
            /* Match Gesture Studio's rotated pixel grid. The classifier uses
               a different normalized extent and M4 already applies 180°. */
            float x=result.x, y=result.y;
            if (orientation==1) { x=5-result.y; y=result.x; }
            if (orientation==3) { x=result.y; y=9-result.x; }
            oled_point_t point={(int16_t)(x*1000+.5f),(int16_t)(y*1000+.5f)};
            if (view->point.x<0) view->trail_head=view->trail_count=0;
            view->trail[view->trail_head]=point;
            view->trail_head=(view->trail_head+1)%OLED_TRAIL_POINTS;
            if (view->trail_count<OLED_TRAIL_POINTS) ++view->trail_count;
            view->point=point;
        } else view->point=(oled_point_t){-1,-1};
    } else if (view->sensor!=SENSOR_OK || now-last_tick>=gesture_ipc.tick_hz*8/100) {
        view->point=(oled_point_t){-1,-1};
    }
    ipc_barrier();
    ++view->revision;
}

static void pad_service(void)
{
    static uint32_t last_report, last_request;
    uint32_t hz = gesture_ipc.tick_hz;
    if (!hz) return;
    uint32_t now = MXC_TMR_GetCount(MXC_TMR2);
    if (gesture_ipc.state != SENSOR_OK || now - last_tick >= hz * 8 / 100) {
        if (!(direction_source&DIRECTION_SOURCE_VOICE) && (motion_keys.usage || motion_keys.count))
            pad_clear();
        else if (pad_tracking || motion_swipe.count || motion_click.pending || air_click.active)
            clear_gestures();
    }
    if (pad_test_key && now - pad_test_start >= hz / 8) pad_test_key = 0;
    uint8_t usage = pad_test_key ? pad_test_key : pad_enabled ? motion_keys_poll(&motion_keys,now,hz) : 0;
    if (usage != pad_output || now-last_request >= hz/100) {
        if (usage != pad_output) pad_send_status = 1;
        gesture_ipc.pad_request_usage = usage;
        ipc_barrier();
        gesture_ipc.pad_request_tick = now;
        last_request = now;
    }
    pad_output = usage;
    if (!protocol2 || (!pad_send_status && now - last_report < hz / 10)) return;

    pad_uart_status_t link = pad_link_status();
    uint8_t b[92] = {9};
    b[1] = (pad_enabled ? 1 : 0) | (pad_tracking ? 2 : 0) |
           (pad_test_key ? 4 : 0) | (!gesture_ipc.pad_uart_error ? 8 : 0);
    b[2] = pad.candidate; b[3] = pad.active; b[4] = usage;
    b[5] = link.ack_key; b[6] = link.ack_flags; b[7] = pad.stable;
    wire_u32(b+8,last_sequence);
    wire_u16(b+12,pad_tracking ? (uint16_t)(result.x*1000) : (uint16_t)-1);
    wire_u16(b+14,pad_tracking ? (uint16_t)(result.y*1000) : (uint16_t)-1);
    wire_u32(b+16,(uint32_t)result.maxpixel);
    wire_u32(b+20,pad_ack_age(now,link));
    wire_u32(b+24,link.ack_count);
    for (unsigned i=0;i<4;++i) wire_u16(b+28+2*i,pad_map_milli[i]);
    b[36] = last_motion;
    b[37] = result.state;
    b[38] = (gesture_ipc.context&MOTION_MODE_FLAG)!=0;
    wire_u32(b+40,motion_count);
    wire_u32(b+44,motion_sequence);
    wire_u16(b+48,(uint16_t)min_speed.horizontal);
    wire_u16(b+50,last_swipe_speed);
    wire_u32(b+52,slow_swipe_count);
    b[56] = last_swipe;
    b[57] = last_swipe_rejected!=0;
    wire_u16(b+60,(uint16_t)min_speed.vertical);
    b[62] = (uint8_t)orientation;
    uint32_t optics=gesture_ipc.optical_settings;
    wire_u16(b+64,(uint16_t)range_integration(optics));
    wire_u16(b+66,(uint16_t)range_start(optics));
    wire_u16(b+68,(uint16_t)range_hold(optics));
    wire_u16(b+70,(uint16_t)gesture_ipc.optical_period_us);
    b[72] = (uint8_t)reverse_ratio;
    b[73] = last_swipe_rejected==MOTION_REJECT_RETURN;
    wire_u32(b+76,return_swipe_count);
    b[80] = (uint8_t)extra_gestures;
    b[81] = PIXEL_FRAME_STRIDE;
    wire_u32(b+84,APP_UART_BAUD);
    b[88] = (uint8_t)hand_directions;
    b[89] = (uint8_t)direction_source;
    b[90] = (uint8_t)gesture_ipc.kws_state;
    if (packet_send(3,4,(uint16_t)last_sequence,b,sizeof(b))) {
        pad_send_status = 0;
        last_report = now;
    }
}
static void textf(const char *fmt, ...) {
    char buffer[600]; va_list ap; va_start(ap,fmt);
    int n=vsnprintf(buffer,sizeof(buffer),fmt,ap); va_end(ap);
    if (n>0) {
        unsigned len=(unsigned)n<sizeof(buffer)?(unsigned)n:sizeof(buffer)-1;
        if(protocol2) { packet_send(in_command?2:3,0,in_command?command_seq:0,buffer,len); if(in_command) replies++; }
        else serial_send(buffer,len);
    }
}
static int rpc(unsigned op, unsigned address, unsigned length, unsigned value, uint8_t *data) {
    if (gesture_ipc.request!=gesture_ipc.response) return -1;
    gesture_ipc.operation=op; gesture_ipc.address=address;
    gesture_ipc.length=length; gesture_ipc.value=value;
    uint32_t id=gesture_ipc.request+1;
    ipc_barrier(); gesture_ipc.request=id;
    unsigned attempts=0;
    while (gesture_ipc.response!=id) {
        serial_pump();
        pad_service();
        if (++attempts>2000) return -2;
        MXC_Delay(100);
    }
    ipc_barrier();
    if (data && !gesture_ipc.rpc_result)
        for (unsigned i=0;i<length;++i) data[i]=gesture_ipc.rpc_data[i];
    return gesture_ipc.rpc_result;
}
static int number(const char *s, unsigned max, unsigned *out) {
    if (!s || !*s || *s=='-') return 0;
    char *end; unsigned long v=strtoul(s,&end,0);
    if (*end || v>max) return 0;
    *out=(unsigned)v; return 1;
}

static int set_voice_mode(unsigned profile)
{
    if (gesture_ipc.kws_profile_request==profile && gesture_ipc.kws_profile_applied==profile) return 0;
    unsigned previous=gesture_ipc.kws_profile_applied;
    voice_source_since=MXC_TMR_GetCount(MXC_TMR2);
    gesture_ipc.kws_profile_request=profile;
    ipc_barrier();
    for (unsigned attempt=0;attempt<2000;++attempt) {
        if (gesture_ipc.kws_profile_applied==profile) return 0;
        serial_pump(); pad_service();
        MXC_Delay(100);
    }
    gesture_ipc.kws_profile_request=previous;
    return E_TIME_OUT;
}
static void discard_frames(void) {
    uint32_t wr=gesture_ipc.write_index; ipc_barrier();
    gesture_ipc.read_index=wr; last_sequence=0; pending_event=GEST_NONE;
    pad_clear();
    last_motion=GEST_NONE;
    motion_sequence=0;
    oled_reset_trail=1;
    oled_last_hand=GEST_NONE;
}

static int set_direction_source(unsigned source)
{
    if (!source || source>3) return E_BAD_PARAM;
    if ((source&DIRECTION_SOURCE_VOICE) && gesture_ipc.kws_error) return gesture_ipc.kws_error;
    if (source!=direction_source) {
        direction_source=source;
        gesture_ipc.kws_enable=(source&DIRECTION_SOURCE_VOICE)!=0;
        ipc_barrier(); ++gesture_ipc.kws_generation;
        voice_source_since=MXC_TMR_GetCount(MXC_TMR2);
        pad_clear();
    }
    pad_send_status=1;
    oled_publish(0,0);
    return 0;
}

static void pad_command(char *a[], unsigned n)
{
    if ((n==3 || n==4) && !strcmp(a[1],"speed")) {
        unsigned horizontal,vertical;
        if (!number(a[2],MOTION_MAX_MIN_SPEED,&horizontal) ||
            (n==4 && !number(a[3],MOTION_MAX_MIN_SPEED,&vertical))) {
            textf("ERR pad speed H [V], 0..1000 (percent of field per second)\n"); return;
        }
        if (n==3) vertical=horizontal;
        min_speed=(motion_speed_limits_t){horizontal,vertical};
        pad_send_status=1;
        if (n==3) textf("OK pad speed %u\n",horizontal);
        else textf("OK pad speed %u %u\n",horizontal,vertical);
    } else if (n>=2 && !strcmp(a[1],"source")) {
        unsigned source;
        if (n==2) textf("pad source %u\n",direction_source);
        else if (n==3 && number(a[2],3,&source) && source) {
            int rc=set_direction_source(source);
            if (rc) textf("ERR voice %d\n",rc);
            else textf("OK pad source %u\n",direction_source);
        } else textf("ERR pad source 1..3 (hand=1 voice=2 both=3)\n");
    } else if (n>=2 && !strcmp(a[1],"hand")) {
        unsigned enabled;
        if (n==2) textf("pad hand %u\n",hand_directions);
        else if (n==3 && number(a[2],1,&enabled)) {
            if (enabled!=hand_directions) pad_clear();
            hand_directions=enabled;
            textf("OK pad hand %u\n",hand_directions);
        } else textf("ERR pad hand 0..1\n");
    } else if (n>=2 && !strcmp(a[1],"gestures")) {
        unsigned mask,hand=hand_directions;
        if (n==2) textf("pad gestures %u\n",extra_gestures);
        else if ((n==3 || n==4) && number(a[2],MOTION_GESTURE_MASK,&mask) &&
                 (n==3 || number(a[3],1,&hand))) {
            if (mask!=extra_gestures && (gesture_ipc.context&MOTION_MODE_FLAG)) {
                int rc=rpc(RPC_CONTEXT,0,0,motion_context(mask),NULL);
                discard_frames();
                if (rc) { textf("ERR pad gestures %d\n",rc); return; }
            }
            if (hand!=hand_directions) pad_clear();
            extra_gestures=mask;
            hand_directions=hand;
            pad_send_status=1;
            textf("OK pad gestures %u\n",extra_gestures);
        } else textf("ERR pad gestures MASK [HAND] (CW=1 CCW=2 click=4 double=8)\n");
    } else if (n>=2 && !strcmp(a[1],"reverse")) {
        unsigned ratio;
        if (n==2) textf("pad reverse %u\n",reverse_ratio);
        else if (n==3 && number(a[2],MOTION_MAX_REVERSE_RATIO,&ratio)) {
            if (ratio!=reverse_ratio) motion_swipe=(motion_swipe_t){0};
            reverse_ratio=ratio;
            pad_send_status=1;
            textf("OK pad reverse %u\n",reverse_ratio);
        } else textf("ERR pad reverse 0..150 (percent; 0 disables)\n");
    } else if (n==6 && !strcmp(a[1],"map")) {
        static const unsigned min_value[]={1000,700,800,600};
        static const unsigned max_value[]={8000,4300,9000,5000};
        unsigned values[4];
        for (unsigned i=0;i<4;++i) {
            if (!number(a[i+2],max_value[i],&values[i]) || values[i]<min_value[i]) {
                textf("ERR pad map X Y SPAN_X SPAN_Y (millipixels)\n"); return;
            }
        }
        pad_enabled=0; pad_test_key=0; pad_clear(); pad_service();
        for (unsigned i=0;i<4;++i) pad_map_milli[i]=(uint16_t)values[i];
        pad_map=(pad_map_t){values[0]/1000.f,values[1]/1000.f,values[2]/1000.f,values[3]/1000.f};
        pad_send_status=1;
        textf("OK pad map %u %u %u %u (HID off)\n",values[0],values[1],values[2],values[3]);
    } else if (n==2 && !strcmp(a[1],"status")) {
        pad_uart_status_t link=pad_link_status();
        uint32_t age=pad_ack_age(MXC_TMR_GetCount(MXC_TMR2),link);
        textf("pad enabled=%d valid=%d candidate=%u active=%u stable=%u usage=0x%02x uart_error=%d ack=%lu ack_age_ms=%lu ack_key=0x%02x ready=%u applied=%u mode=%s motion_mode=%u last_motion=%s motion_count=%lu motion_seq=%lu min_speed=%u min_speed_y=%u orient=%u last_speed=%u rejected_swipes=%lu reverse_ratio=%u return_swipes=%lu\n",
              pad_enabled,pad_tracking,pad.candidate,pad.active,pad.stable,pad_output,(int)gesture_ipc.pad_uart_error,
              (unsigned long)link.ack_count,(unsigned long)age,link.ack_key,
              age<250 && (link.ack_flags&VW_READY),age<250 && (link.ack_flags&VW_APPLIED) && link.ack_key==pad_output,
              !link.ack_count?"unknown":link.ack_flags&VW_RF_MODE?"RF24":"BLE",
              (gesture_ipc.context&MOTION_MODE_FLAG)!=0,event_names[last_motion],
              (unsigned long)motion_count,(unsigned long)motion_sequence,min_speed.horizontal,min_speed.vertical,orientation*90,
              (unsigned)last_swipe_speed,(unsigned long)slow_swipe_count,reverse_ratio,(unsigned long)return_swipe_count);
    } else if (n==2 && !strcmp(a[1],"off")) {
        pad_enabled=0; pad_test_key=0; pad_clear(); pad_service();
        textf("OK pad off\n");
    } else if (n==2 && !strcmp(a[1],"on")) {
        if (gesture_ipc.pad_uart_error || !gesture_ipc.tick_hz ||
            (direction_source==DIRECTION_SOURCE_HAND && gesture_ipc.state!=SENSOR_OK)) {
            textf("ERR pad input or UART2 is unavailable; read status\n"); return;
        }
        if (!(gesture_ipc.context&MOTION_MODE_FLAG)) {
            pad_enabled=0; pad_test_key=0; pad_clear();
            int rc=rpc(RPC_CONTEXT,0,0,motion_context(extra_gestures),NULL);
            discard_frames();
            if (rc) { textf("ERR pad dynamic %d\n",rc); return; }
        }
        pad_test_key=0; pad_enabled=1; pad_send_status=1;
        textf("OK pad on\n");
    } else if (n==3 && !strcmp(a[1],"test")) {
        static const char *const names[]={"", "up", "down", "left", "right"};
        unsigned dir;
        for (dir=PAD_UP;dir<=PAD_RIGHT && strcmp(a[2],names[dir]);++dir) {}
        if (dir>PAD_RIGHT || pad_enabled || pad_test_key || gesture_ipc.pad_uart_error || !gesture_ipc.tick_hz) {
            textf("ERR pad test requires pad off, idle, and UART2 ready\n"); return;
        }
        pad_test_start=MXC_TMR_GetCount(MXC_TMR2);
        pad_test_key=direction_pad_usage((pad_direction_t)dir);
        pad_service();
        textf("OK pad test %s 125ms\n",a[2]);
    } else textf("ERR pad on|off|status|test DIR|speed H [V]|map X Y SPAN_X SPAN_Y\n");
}

static int set_orientation(unsigned quarter_turns)
{
    if (quarter_turns>3) return E_BAD_PARAM;
    if (quarter_turns==orientation) { pad_send_status=1; return 0; }
    pad_clear();
    int rc=rpc(RPC_FLIP,0,0,quarter_turns==2,NULL);
    if (rc==0) orientation=quarter_turns;
    discard_frames();
    oled_publish(0,0);
    return rc;
}

static void oled_apply_request(void)
{
    uint32_t request=gesture_ipc.oled_request;
    if (request==gesture_ipc.oled_response) return;
    ipc_barrier();
    unsigned value=gesture_ipc.oled_value;
    int rc;
    switch (gesture_ipc.oled_operation) {
    case OLED_SET_SOURCE: rc=set_direction_source(value); break;
    case OLED_SET_ORIENTATION: rc=set_orientation(value); break;
    default: rc=E_BAD_PARAM; break;
    }
    gesture_ipc.oled_result=rc;
    ipc_barrier();
    gesture_ipc.oled_response=request;
}

static void range_command(char *a[], unsigned n)
{
    unsigned integration,start,hold;
    if (n==2 && !strcmp(a[1],"status")) {
        uint32_t optics=gesture_ipc.optical_settings;
        textf("range integration_us=%u start=%u hold=%u period_us=%lu\n",range_integration(optics),
              range_start(optics),range_hold(optics),(unsigned long)gesture_ipc.optical_period_us);
    } else if (n==5 && !strcmp(a[1],"set") && number(a[2],RANGE_LONG_INTEGRATION_US,&integration) &&
               number(a[3],RANGE_MAX_START,&start) && number(a[4],RANGE_MAX_START,&hold) &&
               range_valid(integration,start,hold)) {
        pad_clear();
        pad_service();
        int rc=rpc(RPC_RANGE,integration,start,hold,NULL);
        discard_frames();
        if (rc) textf("ERR range apply %d\n",rc);
        else textf("OK range %u %u %u\n",integration,start,hold);
    } else {
        textf("ERR range status|set 25/50 START HOLD (51<=HOLD<START<=4095)\n");
    }
}
static void command(char *line) {
    char *a[6]; unsigned n=0,x=0,y=0;
    for (char *s=strtok(line," \t"); s; s=strtok(NULL," \t")) {
        if (n==6) { textf("ERR too many arguments\n"); return; } a[n++]=s;
    }
    if (!n) return;
    if(n==2 && !strcmp(a[0],"oled") && !strcmp(a[1],"status")) {
        textf("oled SSD1315 address=0x%02lx error=%ld size=128x64 scl_hz=%lu draw_us=%lu refreshes=%lu keys=0x%02lx presses=%lu key_error=%ld menu=%lu source=%u orient=%u request=%lu/%lu result=%ld\n",
            (unsigned long)gesture_ipc.oled_address,(long)gesture_ipc.oled_error,
            (unsigned long)gesture_ipc.oled_scl_hz,(unsigned long)gesture_ipc.oled_draw_us,
            (unsigned long)gesture_ipc.oled_refreshes,(unsigned long)gesture_ipc.oled_keys,
            (unsigned long)gesture_ipc.oled_presses,(long)gesture_ipc.oled_key_error,
            (unsigned long)gesture_ipc.oled_menu,direction_source,orientation*90,
            (unsigned long)gesture_ipc.oled_request,(unsigned long)gesture_ipc.oled_response,
            (long)gesture_ipc.oled_result);return;
    }
    if(!strcmp(a[0],"voice")) {
        if(n==3 && !strcmp(a[1],"trace") && (!strcmp(a[2],"on") || !strcmp(a[2],"off"))) {
            if (!protocol2) { textf("ERR requires protocol 2\n"); return; }
            gesture_ipc.kws_trace_enabled=0;
            ipc_barrier(); gesture_ipc.kws_trace_read=gesture_ipc.kws_trace_write;
            ipc_barrier(); gesture_ipc.kws_trace_enabled=!strcmp(a[2],"on");
            textf("OK voice trace %s\n",a[2]); return;
        }
        if(n>=2 && !strcmp(a[1],"mode")) {
            if(n==2) textf("voice mode %lu\n",(unsigned long)gesture_ipc.kws_profile_applied);
            else if(n==3 && number(a[2],VOICE_PROFILE_COUNT-1,&x)) {
                int rc=set_voice_mode(x);
                if(rc) textf("ERR voice mode %d\n",rc);
                else textf("OK voice mode %u\n",x);
            } else textf("ERR voice mode 0..3\n");
            return;
        }
        if(n==2 && !strcmp(a[1],"status")) {
            textf("voice state=%lu error=%ld enabled=%lu selftest=%lu samples=%lu rx_drop=%lu fifo_overrun=%lu level=%lu peak=%lu feature_max_us=%lu inferences=%lu class=%lu confidence_bp=%lu stack_words=%lu event_drop=%lu test=%lu/%lu mode=%lu\n",
                (unsigned long)gesture_ipc.kws_state,(long)gesture_ipc.kws_error,(unsigned long)gesture_ipc.kws_enable,
                (unsigned long)gesture_ipc.kws_selftest,(unsigned long)gesture_ipc.kws_samples,(unsigned long)gesture_ipc.kws_rx_drop,
                (unsigned long)gesture_ipc.kws_fifo_overrun,(unsigned long)gesture_ipc.kws_level,
                (unsigned long)gesture_ipc.kws_level_peak,(unsigned long)gesture_ipc.kws_peak,(unsigned long)gesture_ipc.kws_inferences,
                (unsigned long)gesture_ipc.kws_last_class,(unsigned long)gesture_ipc.kws_confidence,
                (unsigned long)gesture_ipc.kws_stack_free,(unsigned long)gesture_ipc.kws_event_drop,
                (unsigned long)gesture_ipc.kws_test_done,(unsigned long)gesture_ipc.kws_test_request,
                (unsigned long)gesture_ipc.kws_profile_applied);return;
        }
        if(n==2 && !strcmp(a[1],"test")) {
            if(gesture_ipc.kws_error){textf("ERR voice %ld\n",(long)gesture_ipc.kws_error);return;}
            if(gesture_ipc.kws_test_request!=gesture_ipc.kws_test_done){textf("ERR voice busy\n");return;}
            ++gesture_ipc.kws_test_request;textf("OK voice selftest requested\n");return;
        }
        textf("ERR voice status|test|mode [0..3]\n");return;
    }
    if(!strcmp(a[0],"proto") && n==2 && !strcmp(a[1],"2")) {
        textf("PROTO 2 READY\n"); protocol2=1; streaming=0; return;
    }
    if(!strcmp(a[0],"camera") && n==2) {
        if(!protocol2) { textf("ERR requires protocol 2\n"); return; }
        if(!strcmp(a[1],"status")) { textf("camera state=%lu error=%ld frame=%lu size=%lux%lu\n",(unsigned long)gesture_ipc.camera_state,(long)gesture_ipc.camera_error,(unsigned long)gesture_ipc.camera_completed,(unsigned long)gesture_ipc.camera_width,(unsigned long)gesture_ipc.camera_height);return; }
        if(!strcmp(a[1],"off")) { camera_continuous=0; camera_discard=1; textf("OK camera off\n");return; }
        if(strcmp(a[1],"on") && strcmp(a[1],"snap")) {textf("ERR camera command\n");return;}
        if(gesture_ipc.camera_error) {textf("ERR camera %ld\n",(long)gesture_ipc.camera_error);return;}
        if(gesture_ipc.camera_request!=gesture_ipc.camera_release) {textf("ERR camera busy\n");return;}
        camera_continuous=!strcmp(a[1],"on");
        camera_discard=0;
        ipc_barrier(); ++gesture_ipc.camera_request; textf("OK camera requested\n"); return;
    }
    if(!strcmp(a[0],"rtos")) {textf("rtos ticks=%lu fault=%lu gesture_stack_words=%lu camera_stack_words=%lu\n",(unsigned long)gesture_ipc.rtos_ticks,(unsigned long)gesture_ipc.rtos_fault,(unsigned long)gesture_ipc.gesture_stack_free,(unsigned long)gesture_ipc.camera_stack_free);return;}
    if (!strcmp(a[0],"stream") && n>=2) {
        if (!strcmp(a[1],"off") && n==2) { streaming=0; pending_event=GEST_NONE; return; }
        if (!strcmp(a[1],"on") && (n==2 || (n==3 && !strcmp(a[2],"nopixels")))) {
            stream_pixels=n==2; streaming=1; pending_event=GEST_NONE; return;
        }
    }
    /* Never inject text into an active binary stream. Stop it before commands. */
    if (streaming && !protocol2) return;
    if (!strcmp(a[0],"pad")) pad_command(a,n);
    else if (!strcmp(a[0],"range")) range_command(a,n);
    else if (!strcmp(a[0],"ping") && n==1) textf("ack\n");
    else if (!strcmp(a[0],"ver") && n==1) textf("MAX25405 MAX78000 FreeRTOS dual-core port 2.0; Motion HID UART3; Camera raster RGB565; OLED panel; Voice modes; SHANG recovery v2\n");
    else if (!strcmp(a[0],"ser") && n==2 && !strcmp(a[1],"spi")) { /* fixed SPI board */ }
    else if (!strcmp(a[0],"help")) textf("ping; ver; status; rtos; pad on|off|status|speed H [V]|reverse [PCT]|source [1..3]|hand [0..1]|gestures [MASK]|test DIR; range status|set INTEGRATION START HOLD; mode dynamic|tracking|linger; regions COL ROW; gear N; orient 0|90|180|270; flip 0|1; events on|off; stream on [nopixels]|off; poll; forcecal; reset; reg read ADDR LEN; reg write ADDR VALUE; camera snap|on|off|status; voice status|test|mode [0..3]; oled status\n");
    else if (!strcmp(a[0],"status")) textf("state=%lu rv_heartbeat=%lu acquired=%lu processed=%lu queue_drop=%lu spi_errors=%lu last_error=%ld gaps=%lu tx_drop=%lu period_us=%lu algorithm_us=%lu context=0x%lx eoc_without_int=%lu m4_period_us=%lu debug_rx_errors=%lu debug_rx_drops=%lu\n",
        (unsigned long)gesture_ipc.state,(unsigned long)gesture_ipc.heartbeat,
        (unsigned long)gesture_ipc.frames,(unsigned long)processed,(unsigned long)gesture_ipc.dropped,
        (unsigned long)gesture_ipc.spi_errors,(long)gesture_ipc.last_error,(unsigned long)gaps,
        (unsigned long)tx_drops,(unsigned long)frame_period_us,(unsigned long)gesture_ipc.algorithm_us,(unsigned long)gesture_ipc.context,
        (unsigned long)gesture_ipc.eoc_without_int,(unsigned long)gesture_ipc.frame_period_us,
        (unsigned long)gesture_ipc.debug_rx_errors,(unsigned long)gesture_ipc.debug_rx_drops);
    else if (!strcmp(a[0],"events") && n==2 && (!strcmp(a[1],"on") || !strcmp(a[1],"off"))) {
        report_events=!strcmp(a[1],"on"); textf("OK\n");
    } else if (!strcmp(a[0],"gesture") && n==2 && number(a[1],0x11ff,&x)) {
        pad_enabled=0; pad_clear();
        textf("context=%d\n",rpc(RPC_CONTEXT,0,0,x,NULL)); discard_frames();
    } else if (!strcmp(a[0],"mode") && n==2) {
        if (!strcmp(a[1],"dynamic")) x=motion_context(extra_gestures);
        else if (!strcmp(a[1],"tracking")) x=TRACKING_ENABLE;
        else if (!strcmp(a[1],"linger")) x=TRACKING_ENABLE|LINGER_TO_CLICK_ENABLE;
        else { textf("ERR mode\n"); return; }
        if (!(x&MOTION_MODE_FLAG)) pad_enabled=0;
        pad_clear();
        int rc=rpc(RPC_CONTEXT,0,0,x,NULL); discard_frames(); textf("context=%d\n",rc);
    } else if ((!strcmp(a[0],"regions") || !strcmp(a[0],"track")) && n==3 && number(a[1],10,&x) && number(a[2],6,&y) && x && y) {
        pad_clear(); int rc=rpc(RPC_REGIONS,x,0,y,NULL); discard_frames(); textf("regions=%d\n",rc);
    } else if ((!strcmp(a[0],"gear") || !strcmp(a[0],"analog")) && n==2 && number(a[1],100,&x)) {
        textf("gear=%d\n",rpc(RPC_GEAR,0,0,x,NULL));
    } else if (!strcmp(a[0],"flip") && n==2 && number(a[1],1,&x)) {
        textf("flip=%d\n",set_orientation(x*2));
    } else if (!strcmp(a[0],"orient") && n==2 && number(a[1],270,&x) && x%90==0) {
        int rc=set_orientation(x/90);
        if (rc) textf("ERR orient %d\n",rc); else textf("OK orient %u\n",x);
    } else if (!strcmp(a[0],"forcecal") && n==1) {
        pad_clear(); textf("cal=%d\n",rpc(RPC_CAL,0,0,0,NULL)); discard_frames();
    }
    else if (!strcmp(a[0],"reset") && n==1) {
        pad_clear(); int rc=rpc(RPC_RESET,0,0,0,NULL); discard_frames(); led_level=15;
        textf("reset=%d\n",rc);
    } else if (!strcmp(a[0],"poll") && n==1) {
        textf("gesture=%s state=%lu maxpixel=%d x_milli=%ld y_milli=%ld rotation_millirad=%ld region=%d,%d linger_ms=%lu\n",
            event_names[result.gesture],(unsigned long)result.state,result.maxpixel,
            (long)(result.x*1000),(long)(result.y*1000),(long)(result.rotation*1000),
            result.active_region_x,result.active_region_y,(unsigned long)result.time_to_linger_event_ms);
    } else if (!strcmp(a[0],"reg") && n==4 && number(a[2],255,&x)) {
        uint8_t data[120]; int rc;
        if (!strcmp(a[1],"read") && number(a[3],120,&y) && y && x+y<=256) {
            rc=rpc(RPC_READ,x,y,0,data);
            if (rc) textf("ERR read %d\n",rc);
            else { char b[361]; for (unsigned i=0;i<y;++i) snprintf(b+i*3,4,"%02X%c",data[i],i+1==y?'\n':' '); textf("%s",b); }
        } else if (!strcmp(a[1],"write") && number(a[3],255,&y)) {
            /* Keep ADC timing/gain matched to the shipped recognition model. */
            if (x!=6 || y>15) { textf("ERR only LED duty register 6 (0..15) is writable; use reset for tuned defaults\n"); return; }
            pad_clear(); rc=rpc(RPC_WRITE,x,0,y,NULL);
            if (rc) textf("ERR write %d\n",rc); else { led_level=y; discard_frames(); }
        } else textf("ERR reg arguments\n");
    } else textf("ERR command; type help\n");
}
static void framed_commands(void) {
    static uint8_t b[WIRE_MAX+16]; static unsigned used; static uint32_t last_byte;
    if(used && gesture_ipc.rtos_ticks-last_byte>500) used=0;
    for(unsigned count=0;count<256;count++) {
        int c=serial_read();
        if(c<0) break;
        if(used==sizeof(b)) {memmove(b,b+1,--used);}
        b[used++]=(uint8_t)c; last_byte=gesture_ipc.rtos_ticks;
        while(used>=12) {
            unsigned n=wire_get16(b+10);
            if(b[0]!=0xa5 || b[1]!=0x5a || b[2]!=0xc3 || b[3]!=0x3c || b[4]!=1 || b[7]!=0 || n>WIRE_MAX) {memmove(b,b+1,--used);continue;}
            if(used<n+16) break;
            if(wire_get32(b+12+n)!=wire_crc(b+4,n+8)) {memmove(b,b+1,--used);continue;}
            command_seq=wire_get16(b+8); in_command=1; replies=0;
            if(b[5]!=1 || b[6]!=0 || !n || n>=160 || memchr(b+12,0,n)) textf("ERR command packet\n");
            else {char line[160];memcpy(line,b+12,n);line[n]=0;command(line);}
            if(!replies) textf("OK\n");
            in_command=0; used-=n+16;memmove(b,b+n+16,used);
        }
    }
}
static void serial_commands(void) {
    if(protocol2) {framed_commands();return;}
    static char line[160]; static unsigned length, overflow;
    /* Bounded input servicing prevents host floods from starving recognition. */
    for (unsigned i=0;i<64;++i) {
        int c=serial_read();
        if(c<0) break;
        if (c=='\r' || c=='\n') {
            line[length]=0;
            if (!overflow) command(line); else if (!streaming) textf("ERR line too long\n");
            length=overflow=0;
        } else if ((c==8 || c==127) && length) --length;
        else if (c>=32 && c<127) {
            if (length<sizeof(line)-1) line[length++]=(char)c; else overflow=1;
        }
    }
}
static void stream_frame(void) {
    /* At 115200 only, keep enough bandwidth for commands and camera chunks. */
    if (stream_pixels && processed%PIXEL_FRAME_STRIDE) return;
    uint8_t b[160]={255,255};
    b[2]=(uint8_t)pending_event; b[3]=result.state; b[4]=result.n_sample;
    b[6]=(result.maxpixel>>8)&255; b[7]=result.maxpixel; b[8]=led_level;
    /* 180° is already applied by the legacy pixel flip on M4. */
    b[9]=(uint8_t)(orientation&1?orientation:0);
    memcpy(b+10,&result.x,4); b[14]=result.active_region_x;
    memcpy(b+15,&result.y,4); b[19]=result.active_region_y;
    float degrees=result.rotation*57.2957795f;
    memcpy(b+20,&degrees,4); memcpy(b+24,&result.dx,4); memcpy(b+28,&result.dy,4);
    memcpy(b+32,&result.time_to_linger_event_ms,4);
    memcpy(b+36,&last_sequence,4);
    for (unsigned i=0;i<60;++i) { b[40+i*2]=(latest_pixels[i]>>8)&255; b[41+i*2]=latest_pixels[i]; }
    if (protocol2?packet_send(4,1,(uint16_t)last_sequence,b,160):serial_send(b,stream_pixels?160:40)) pending_event=GEST_NONE;
}

static void detect_motion(uint32_t tick, uint32_t hz, float x, float y)
{
    if (result.state==2 || result.gesture==GEST_ROTATE_CW || result.gesture==GEST_ROTATE_CCW ||
        result.gesture==GEST_ERROR_OVERRANGE) {
        motion_swipe=(motion_swipe_t){0};
        return;
    }
    /* Tracking coordinates stay available while a hand is held still, even if
       the dynamic rotation state has timed out without a rotation. */
    int visible=x>=0 && x<=9 && y>=0 && y<=5;
    result.state=visible?1:0;
    result.gesture=GEST_NONE;
    if (!hand_directions || !(direction_source&DIRECTION_SOURCE_HAND)) return;
    motion_detection_t stroke=motion_swipe_update_filtered(&motion_swipe,tick,hz,x,y,min_speed,
                                                           gesture_ipc.optical_period_us,reverse_ratio);
    if (stroke.direction==GEST_NONE) return;
    last_swipe=stroke.direction;
    last_swipe_speed=stroke.speed;
    last_swipe_rejected=stroke.rejected;
    pad_send_status=1;
    if (stroke.rejected==MOTION_REJECT_RETURN || stroke.filtered_return) ++return_swipe_count;
    if (stroke.rejected==MOTION_REJECT_SLOW) ++slow_swipe_count;
    if (!stroke.rejected) result.gesture=stroke.direction;
}

static int consume_frame(void) {
    uint32_t rd=gesture_ipc.read_index;
    if (rd==gesture_ipc.write_index) return 0;
    ipc_barrier();
    volatile sensor_frame_t *f=&gesture_ipc.queue[rd%IPC_FRAMES];
    uint32_t seq=f->sequence, tick=f->tick;
    for (unsigned i=0;i<60;++i) latest_pixels[i]=f->pixels[i];
    memcpy(&result,(const void *)&f->result,sizeof(result));
    ipc_barrier(); gesture_ipc.read_index=rd+1;
    uint32_t hz=gesture_ipc.tick_hz;
    int fresh=hz && MXC_TMR_GetCount(MXC_TMR2)-tick < hz*8/100;
    if (!fresh || result.gesture==GEST_ERROR_OVERRANGE ||
        (last_sequence && (seq-last_sequence!=1 ||
          (hz && tick-last_tick>(uint64_t)hz*range_gap_us(gesture_ipc.optical_period_us)/1000000)))) {
        if (direction_source&DIRECTION_SOURCE_VOICE) clear_gestures();
        else pad_clear();
        oled_reset_trail=1;
    }
    int motion_mode=(gesture_ipc.context&MOTION_MODE_FLAG)!=0;
    unsigned view_rotation=orientation&1?orientation:0;
    float view_x=result.x, view_y=result.y;
    motion_rotate_view(view_rotation,&view_x,&view_y);
    pad_tracking=fresh && !motion_mode &&
        (gesture_ipc.context & TRACKING_ENABLE) && result.state==1 &&
        result.gesture!=GEST_ERROR_OVERRANGE && result.x>=0 && result.x<=9 && result.y>=0 && result.y<=5;
    direction_pad_update_mapped(&pad,&pad_map,pad_tracking,view_x,view_y);
    if (motion_mode) {
        if (fresh) {
            detect_motion(tick,hz,view_x,view_y);
            if (extra_gestures&(MOTION_CLICK|MOTION_DOUBLE_CLICK)) {
                int pulse=air_click_update(&air_click,tick,hz,view_x,view_y,result.maxpixel,
                                           result.gesture!=GEST_NONE || result.state==2);
                if (result.gesture==GEST_NONE)
                    result.gesture=motion_click_update(&motion_click,tick,hz,extra_gestures,pulse);
            }
        } else result.gesture=GEST_NONE;
    } else result.gesture=motion_rotate_direction(view_rotation,result.gesture);
    if (fresh && motion_mode &&
        (result.gesture==GEST_CLICK || result.gesture==GEST_DOUBLE_CLICK ||
         (result.gesture>=GEST_ROTATE_CW && result.gesture<=GEST_SWIPE_DOWN))) {
        last_motion=result.gesture;
        motion_sequence=seq;
        ++motion_count;
        pad_send_status=1;
        if (pad_enabled)
            motion_route_add(&direction_route,&motion_keys,result.gesture,tick,hz,DIRECTION_SOURCE_HAND,direction_source);
    }
    last_sequence=seq; last_tick=tick;
    frame_period_us=gesture_ipc.frame_period_us; gaps=gesture_ipc.gaps;
    ++processed;
    if (fresh && ((result.gesture>=GEST_CLICK && result.gesture<=GEST_SWIPE_DOWN) ||
        result.gesture==GEST_DOUBLE_CLICK || result.gesture==GEST_LINGER_TO_CLICK ||
        result.gesture==GEST_WAVE)) oled_last_hand=(uint8_t)result.gesture;
    oled_publish(1,fresh && result.state!=0 && result.gesture!=GEST_ERROR_OVERRANGE &&
        result.x>=0 && result.x<=9 && result.y>=0 && result.y<=5);
    if (result.gesture!=GEST_NONE) pending_event=result.gesture;
    if (streaming) stream_frame();
    else if (report_events && result.gesture!=GEST_NONE) {
        /* Suppress repetitive saturation reports while preserving discrete gestures. */
        static GestureEvent previous;
        if (result.gesture!=GEST_ERROR_OVERRANGE || previous!=result.gesture)
            textf("GESTURE %s seq=%lu max=%d\n",event_names[result.gesture],(unsigned long)seq,result.maxpixel);
        previous=result.gesture;
    }
    return 1;
}
static void camera_transmit(void) {
    /* Keep headroom on the shared 115200 link (~2.9 kB/s camera plus
     * ~6.7 kB/s gesture). Avoid a permanently full UART/USB bridge. */
    static uint32_t last_chunk_tick;
    if(!protocol2) return;
    uint32_t frame=gesture_ipc.camera_completed;
    ipc_barrier();
    if(frame==gesture_ipc.camera_release) return;
    if(camera_discard) {camera_offset=0;ipc_barrier();gesture_ipc.camera_release=frame;return;}
    if(gesture_ipc.camera_error) {
        textf("ERR camera capture %ld; reset board to recover\n",(long)gesture_ipc.camera_error);
        camera_continuous=0; gesture_ipc.camera_release=frame; return;
    }
    unsigned free_bytes=(tx_read+sizeof(tx_queue)-tx_write-1)%sizeof(tx_queue);
    if(free_bytes<2048) return; // leave headroom for gesture and command responses
    uint32_t now=gesture_ipc.rtos_ticks;
    if((uint32_t)(now-last_chunk_tick)<50) return;
    uint32_t total=gesture_ipc.camera_length;
    if(total!=8192 || gesture_ipc.camera_width!=64 || gesture_ipc.camera_height!=64) {
        textf("ERR camera dimensions\n"); camera_continuous=0;gesture_ipc.camera_release=frame;return;
    }
    uint8_t payload[144];unsigned n=total-camera_offset;if(n>128)n=128;
    wire_u32(payload,frame);wire_u16(payload+4,64);wire_u16(payload+6,64);
    wire_u32(payload+8,camera_offset);wire_u32(payload+12,total);
    /* DMA already provides row-major RGB565 BE. Preserve the pixel order. */
    const uint8_t *raw=(const uint8_t *)gesture_ipc.camera_address;
    memcpy(payload+16,raw+camera_offset,n);
    if(packet_send(4,2,(uint16_t)frame,payload,n+16)) {
        last_chunk_tick=now;
        camera_offset+=n;
        if(camera_offset==total) {
            camera_offset=0;ipc_barrier();gesture_ipc.camera_release=frame;
            if(camera_continuous) {ipc_barrier();gesture_ipc.camera_request=frame+1;}
        }
    }
}
static void voice_transmit(void) {
    uint32_t rd=gesture_ipc.kws_read,wr=gesture_ipc.kws_write;ipc_barrier();
    if(rd==wr)return;
    unsigned free_bytes=(tx_read+sizeof(tx_queue)-tx_write-1)%sizeof(tx_queue);
    if(free_bytes<256)return;
    kws_result_t result;memcpy(&result,(const void *)&gesture_ipc.kws_events[rd%KWS_EVENTS],sizeof(result));
    if(protocol2) {
        uint8_t b[28];wire_u32(b,result.sequence);wire_u32(b+4,result.tick);wire_u32(b+8,result.class_id);
        wire_u32(b+12,result.confidence);wire_u32(b+16,result.raw_class);wire_u32(b+20,result.inference_us);wire_u32(b+24,result.flags);
        if(!packet_send(3,5,(uint16_t)result.sequence,b,sizeof(b)))return;
    } else if(report_events && !streaming) {
        textf("VOICE %s %s confidence=%lu.%02lu%% raw=%s inference_us=%lu\n",(result.flags&1)?"TEST":"MIC",
            voice_names[result.class_id<6?result.class_id:4],(unsigned long)(result.confidence/100),
            (unsigned long)(result.confidence%100),voice_names[result.raw_class<6?result.raw_class:4],(unsigned long)result.inference_us);
    }
    if (pad_enabled && result.flags==2 && result.class_id<4 &&
        (int32_t)(result.tick-voice_source_since)>=0)
        motion_route_add(&direction_route,&motion_keys,voice_directions[result.class_id],
                         result.tick,gesture_ipc.tick_hz,DIRECTION_SOURCE_VOICE,direction_source);
    if (result.flags==2 && result.class_id<4 && (int32_t)(result.tick-voice_source_since)>=0) {
        oled_last_voice=(uint8_t)(result.class_id+1);
        oled_publish(0,0);
    }
    ipc_barrier();gesture_ipc.kws_read=rd+1;
}

static void voice_trace_transmit(void)
{
    if (!gesture_ipc.kws_trace_enabled) return;
    uint32_t read=gesture_ipc.kws_trace_read;
    if (read==gesture_ipc.kws_trace_write) return;
    if ((tx_read+sizeof(tx_queue)-tx_write-1)%sizeof(tx_queue)<256) return;
    ipc_barrier();
    const kws_trace_t *rows=(const kws_trace_t *)gesture_ipc.kws_trace_address;
    if (packet_send(3,6,(uint16_t)read,&rows[read%KWS_TRACE_ROWS],sizeof(*rows))) {
        ipc_barrier(); gesture_ipc.kws_trace_read=read+1;
    }
}
int main(void) {
    gesture_ipc.rv_stage=4;
    while (gesture_ipc.uart_owner!=1) {}
    while (gesture_ipc.magic!=IPC_MAGIC) {}
    ipc_barrier();
    gesture_ipc.rv_stage=5;
    textf("MAX25405 Direction HID ready: UART3 debug; UART2 CH582 init=%d. Type help.\n",(int)gesture_ipc.pad_uart_error);
    uint32_t old_state=0xffffffffu;
    uint32_t last_oled_status=0;
    for (;;) {
        ++gesture_ipc.heartbeat; serial_pump(); pad_service(); serial_commands();
        oled_apply_request();
        for (unsigned i=0;i<4 && consume_frame();++i) {}
        pad_service();
        if (gesture_ipc.state!=old_state) {
            old_state=gesture_ipc.state;
            if (!streaming) textf("SENSOR state=%lu (0 boot,1 OK,2 config,3 no frames,4 SPI)\n",(unsigned long)old_state);
        }
        uint32_t tick=gesture_ipc.rtos_ticks;
        if (tick-last_oled_status>=40) { last_oled_status=tick; oled_publish(0,0); }
        voice_transmit();voice_trace_transmit();camera_transmit();
    }
}
