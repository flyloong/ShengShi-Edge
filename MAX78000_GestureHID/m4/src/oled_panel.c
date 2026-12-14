#include <stdlib.h>
#include <string.h>

#include "gpio.h"
#include "gesture_ipc.h"
#include "oled_display.h"
#include "oled_panel.h"

enum { UP=1, DOWN=2, LEFT=4, RIGHT=8, CENTER=16 };
enum { TRACK_X=1, TRACK_Y=20, TRACK_WIDTH=70, TRACK_HEIGHT=42 };
static uint8_t framebuffer[OLED_FRAME_BYTES];
static oled_view_t view={.point={-1,-1}};
static int display_available;
static struct {
    TickType_t changed, center_started;
    uint32_t pending;
    uint8_t raw, stable, center_long;
    uint8_t open, row, draft[2], dirty[2];
    int apply_result; /* 0 idle, 1 saved, -1 rejected. */
} ui;

void oled_panel_init_keys(void)
{
    display_available=gesture_ipc.oled_address && !gesture_ipc.oled_error;
    const mxc_gpio_cfg_t inputs[]={
        {MXC_GPIO2, MXC_GPIO_PIN_3|MXC_GPIO_PIN_4, MXC_GPIO_FUNC_IN,
         MXC_GPIO_PAD_PULL_UP, MXC_GPIO_VSSEL_VDDIOH, MXC_GPIO_DRVSTR_0},
        {MXC_GPIO0, MXC_GPIO_PIN_19|MXC_GPIO_PIN_9, MXC_GPIO_FUNC_IN,
         MXC_GPIO_PAD_PULL_UP, MXC_GPIO_VSSEL_VDDIOH, MXC_GPIO_DRVSTR_0},
        {MXC_GPIO3, MXC_GPIO_PIN_1, MXC_GPIO_FUNC_IN,
         MXC_GPIO_PAD_PULL_UP, MXC_GPIO_VSSEL_VDDIOH, MXC_GPIO_DRVSTR_0}
    };
    for (unsigned i=0;i<sizeof(inputs)/sizeof(inputs[0]);++i) {
        int rc=MXC_GPIO_Config(&inputs[i]);
        if (rc) { gesture_ipc.oled_key_error=rc; break; }
    }
}

static uint8_t read_keys(void)
{
    uint32_t p0=MXC_GPIO_InGet(MXC_GPIO0,MXC_GPIO_PIN_19|MXC_GPIO_PIN_9);
    uint32_t p2=MXC_GPIO_InGet(MXC_GPIO2,MXC_GPIO_PIN_3|MXC_GPIO_PIN_4);
    return ((p2&MXC_GPIO_PIN_3)?0:UP) | ((p2&MXC_GPIO_PIN_4)?0:DOWN) |
           ((p0&MXC_GPIO_PIN_19)?0:LEFT) | ((p0&MXC_GPIO_PIN_9)?0:RIGHT) |
           (MXC_GPIO_InGet(MXC_GPIO3,MXC_GPIO_PIN_1)?0:CENTER);
}

static void read_view(void)
{
    uint32_t revision=gesture_ipc.oled_view.revision;
    if (!revision || (revision&1)) return;
    ipc_barrier();
    oled_view_t snapshot=gesture_ipc.oled_view;
    ipc_barrier();
    if (revision==gesture_ipc.oled_view.revision) view=snapshot;
}

static void confirm_setting(void)
{
    if (!ui.dirty[ui.row]) { ui.apply_result=1; return; }
    uint32_t request=gesture_ipc.oled_request+1;
    if (!request) request=1;
    gesture_ipc.oled_operation=ui.row?OLED_SET_ORIENTATION:OLED_SET_SOURCE;
    gesture_ipc.oled_value=ui.draft[ui.row];
    ipc_barrier();
    gesture_ipc.oled_request=request;
    ui.pending=request;
    ui.apply_result=0;
}

static void poll_keys(TickType_t now)
{
    if (ui.pending && gesture_ipc.oled_response==ui.pending) {
        ipc_barrier();
        ui.apply_result=gesture_ipc.oled_result?-1:1;
        if (ui.apply_result>0) ui.dirty[ui.row]=0;
        ui.pending=0;
        read_view();
    }
    if (!ui.dirty[0]) ui.draft[0]=view.source?view.source:1;
    if (!ui.dirty[1]) ui.draft[1]=view.orientation;
    if (gesture_ipc.oled_key_error) return;

    uint8_t raw=read_keys();
    if (raw!=ui.raw) { ui.raw=raw; ui.changed=now; }
    uint8_t pressed=0, released=0;
    if (raw!=ui.stable && now-ui.changed>=pdMS_TO_TICKS(25)) {
        pressed=raw&~ui.stable;
        released=ui.stable&~raw;
        ui.stable=raw;
        gesture_ipc.oled_keys=raw;
        if (pressed) ++gesture_ipc.oled_presses;
    }
    if (pressed&CENTER) { ui.center_started=now; ui.center_long=0; }
    if ((ui.stable&CENTER) && (raw&CENTER) && !ui.center_long &&
        now-ui.center_started>=pdMS_TO_TICKS(650)) {
        ui.center_long=1;
        ui.open=0;
        ui.dirty[0]=ui.dirty[1]=0;
    }
    if ((released&CENTER) && !ui.center_long && !ui.pending) {
        if (ui.open) confirm_setting();
        else { ui.open=1; ui.row=0; ui.apply_result=0; }
    }
    if (!ui.open || ui.pending || ((ui.stable|released)&CENTER)) return;
    if ((pressed&(UP|DOWN))==UP || (pressed&(UP|DOWN))==DOWN) ui.row^=1;
    int step=((pressed&RIGHT)!=0)-((pressed&LEFT)!=0);
    if (step) {
        unsigned base=ui.row?0:1, count=ui.row?4:3;
        ui.draft[ui.row]=(uint8_t)((ui.draft[ui.row]-base+count+step)%count+base);
        ui.dirty[ui.row]=ui.draft[ui.row]!=(ui.row?view.orientation:view.source);
        ui.apply_result=0;
    }
}

/* 5x7 ASCII. Chinese direction words have small, dedicated glyphs below. */
static const uint8_t digits[][5]={
    {0x3e,0x51,0x49,0x45,0x3e},{0,0x42,0x7f,0x40,0},{0x42,0x61,0x51,0x49,0x46},
    {0x22,0x41,0x49,0x49,0x36},{0x18,0x14,0x12,0x7f,0x10},{0x27,0x45,0x45,0x45,0x39},
    {0x3c,0x4a,0x49,0x49,0x30},{1,0x71,9,5,3},{0x36,0x49,0x49,0x49,0x36},
    {6,0x49,0x49,0x29,0x1e}
};
static const uint8_t letters[][5]={
    {0x7e,0x11,0x11,0x11,0x7e},{0x7f,0x49,0x49,0x49,0x36},{0x3e,0x41,0x41,0x41,0x22},
    {0x7f,0x41,0x41,0x22,0x1c},{0x7f,0x49,0x49,0x49,0x41},{0x7f,9,9,9,1},
    {0x3e,0x41,0x49,0x49,0x7a},{0x7f,8,8,8,0x7f},{0,0x41,0x7f,0x41,0},
    {0x20,0x40,0x41,0x3f,1},{0x7f,8,0x14,0x22,0x41},{0x7f,0x40,0x40,0x40,0x40},
    {0x7f,2,0x0c,2,0x7f},{0x7f,4,8,0x10,0x7f},{0x3e,0x41,0x41,0x41,0x3e},
    {0x7f,9,9,9,6},{0x3e,0x41,0x51,0x21,0x5e},{0x7f,9,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31},{1,1,0x7f,1,1},{0x3f,0x40,0x40,0x40,0x3f},
    {0x1f,0x20,0x40,0x20,0x1f},{0x3f,0x40,0x38,0x40,0x3f},{0x63,0x14,8,0x14,0x63},
    {7,8,0x70,8,7},{0x61,0x51,0x49,0x45,0x43}
};
/* Rows, MSB at the left. */
static const uint8_t words[][8]={
    {0x10,0x10,0x1e,0x10,0x10,0x10,0x10,0xff}, /* 上 */
    {0xff,0x10,0x10,0x18,0x14,0x12,0x10,0x10}, /* 下 */
    {0x20,0xfe,0x20,0x3e,0x48,0x88,0x08,0x3e}, /* 左 */
    {0x20,0xfe,0x20,0x3c,0x64,0xa4,0x24,0x3c}  /* 右 */
};

static void pixel(int x,int y)
{
    if ((unsigned)x<OLED_WIDTH && (unsigned)y<OLED_HEIGHT)
        framebuffer[(y/8)*OLED_WIDTH+x]|=1u<<(y%8);
}

static void text_at(int x,int y,const char *text)
{
    for (;*text;++text,x+=6) {
        unsigned c=(unsigned char)*text;
        const uint8_t *columns=c>='0'&&c<='9'?digits[c-'0']:c>='A'&&c<='Z'?letters[c-'A']:NULL;
        if (columns) {
            for (int col=0;col<5;++col)
                for (int row=0;row<7;++row)
                    if (columns[col]&(1u<<row)) pixel(x+col,y+row);
        } else switch (c) {
        case ':': pixel(x+2,y+2); pixel(x+2,y+4); break;
        case '-': pixel(x+1,y+3); pixel(x+2,y+3); pixel(x+3,y+3); break;
        case '+': pixel(x+1,y+3); pixel(x+2,y+3); pixel(x+3,y+3);
                  pixel(x+2,y+2); pixel(x+2,y+4); break;
        case '.': pixel(x+2,y+6); break;
        case '?': pixel(x+1,y+1); pixel(x+2,y); pixel(x+3,y+1);
                  pixel(x+3,y+2); pixel(x+2,y+3); pixel(x+2,y+5); break;
        case '>': pixel(x+1,y+1); pixel(x+2,y+2); pixel(x+3,y+3);
                  pixel(x+2,y+4); pixel(x+1,y+5); break;
        case '*': pixel(x+1,y+1); pixel(x+2,y+2); pixel(x+3,y+3);
                  pixel(x+3,y+1); pixel(x+1,y+3); break;
        }
    }
}

static void word_at(int x,int y,unsigned word)
{
    if (word<1 || word>4) { text_at(x,y,"--"); return; }
    for (int row=0;row<8;++row)
        for (int col=0;col<8;++col)
            if (words[word-1][row]&(0x80u>>col)) pixel(x+col,y+row);
}

static void number_at(int x,int y,int value)
{
    char buffer[8];
    char *text=buffer+sizeof(buffer)-1;
    *text='\0';
    unsigned magnitude=(unsigned)(value<0?-value:value);
    do { *--text=(char)('0'+magnitude%10); magnitude/=10; } while (magnitude);
    if (value<0) *--text='-';
    text_at(x,y,text);
}

static void coordinate_at(int x,int y,int milli)
{
    if (milli<0) { text_at(x,y,"--"); return; }
    unsigned tenths=(milli+50)/100;
    char text[]={(char)('0'+tenths/10),'.',(char)('0'+tenths%10),'\0'};
    text_at(x,y,text);
}

static void line(int x,int y,int x1,int y1)
{
    int dx=abs(x1-x),dy=-abs(y1-y),sx=x<x1?1:-1,sy=y<y1?1:-1;
    int error=dx+dy;
    for (;;) {
        pixel(x,y);
        if (x==x1 && y==y1) break;
        int twice=2*error;
        if (twice>=dy) { error+=dy; x+=sx; }
        if (twice<=dx) { error+=dx; y+=sy; }
    }
}

static oled_point_t plot_point(oled_point_t point)
{
    int rotated=view.orientation&1;
    int pitch=rotated?4:7, width=rotated?6:10, height=rotated?10:6;
    return (oled_point_t){TRACK_X+(TRACK_WIDTH-width*pitch)/2+pitch/2+(point.x*pitch+500)/1000,
                          TRACK_Y+(TRACK_HEIGHT-height*pitch)/2+pitch/2+(point.y*pitch+500)/1000};
}

static const char *source_name(unsigned source)
{
    const char *const names[]={"--","HAND","VOICE","BOTH"};
    return names[source<=3?source:0];
}

static void render_track(void)
{
    text_at(0,1,view.sensor==SENSOR_OK?"RUN":view.sensor==SENSOR_BOOT?"BOOT":
        view.sensor==SENSOR_NO_FRAMES?"WAIT":"ERR");
    text_at(28,1,view.link_ready?(view.output_enabled?"HID+":"HID-"):"HID?");
    text_at(62,1,source_name(view.source));
    number_at(106,1,view.orientation*90);
    pixel(125,1); pixel(126,0); pixel(127,1); pixel(126,2);

    text_at(0,10,"G:");
    if (view.hand>=GEST_SWIPE_LEFT && view.hand<=GEST_SWIPE_DOWN) {
        const uint8_t directions[]={3,4,1,2};
        word_at(13,9,directions[view.hand-GEST_SWIPE_LEFT]);
    } else {
        const char *hand="--";
        switch (view.hand) {
        case GEST_CLICK: case GEST_LINGER_TO_CLICK: hand="CLICK"; break;
        case GEST_DOUBLE_CLICK: hand="2X"; break;
        case GEST_ROTATE_CW: hand="CW"; break;
        case GEST_ROTATE_CCW: hand="CCW"; break;
        case GEST_WAVE: hand="WAVE"; break;
        }
        text_at(13,10,hand);
    }
    text_at(61,10,"V:");
    if (view.voice) word_at(74,9,view.voice);
    const char *voice_status=view.voice_state==4?"OFF":view.voice_state==5?"ERR":
        view.voice_state==3?"TEST":view.voice_state==6?"WAIT":view.voice?"":"--";
    text_at(view.voice?85:74,10,voice_status);

    line(0,TRACK_Y-1,71,TRACK_Y-1); line(0,TRACK_Y+TRACK_HEIGHT,71,TRACK_Y+TRACK_HEIGHT);
    line(0,TRACK_Y-1,0,TRACK_Y+TRACK_HEIGHT); line(71,TRACK_Y-1,71,TRACK_Y+TRACK_HEIGHT);
    unsigned first=(view.trail_head+OLED_TRAIL_POINTS-view.trail_count)%OLED_TRAIL_POINTS;
    oled_point_t previous={0,0};
    for (unsigned i=0;i<view.trail_count;++i) {
        oled_point_t point=plot_point(view.trail[(first+i)%OLED_TRAIL_POINTS]);
        if (i) line(previous.x,previous.y,point.x,point.y);
        else pixel(point.x,point.y);
        previous=point;
    }
    if (view.point.x>=0) {
        oled_point_t point=plot_point(view.point);
        line(point.x-1,point.y,point.x+1,point.y);
        line(point.x,point.y-1,point.x,point.y+1);
    }
    text_at(76,23,"X:"); coordinate_at(90,23,view.point.x);
    text_at(76,37,"Y:"); coordinate_at(90,37,view.point.y);
    text_at(76,51,"P:"); number_at(90,51,view.peak);
}

static void render_menu(void)
{
    text_at(4,3,"SETTINGS");
    line(0,13,127,13);
    text_at(3,ui.row?34:19,">");
    text_at(13,19,"SOURCE");
    text_at(80,19,source_name(ui.draft[0]));
    text_at(13,34,"ROTATION");
    number_at(80,34,ui.draft[1]*90);
    pixel(101,34); pixel(102,33); pixel(103,34); pixel(102,35);
    if (ui.dirty[0]) text_at(117,19,"*");
    if (ui.dirty[1]) text_at(117,34,"*");
    line(0,46,127,46);
    text_at(3,53,ui.pending?"WAIT":ui.apply_result<0?"ERROR":ui.apply_result>0?"SAVED":"OK:SET");
    text_at(66,53,"HOLD:BACK");
}

void oled_panel_service(TickType_t now)
{
    static TickType_t last_render, failure;
    static int waiting;
    read_view();
    poll_keys(now);
    gesture_ipc.oled_menu=ui.open?(uint32_t)ui.row+1:0;
    if (!display_available || (waiting && now-failure<pdMS_TO_TICKS(1000))) return;
    if (now-last_render>=pdMS_TO_TICKS(40)) {
        last_render=now;
        memset(framebuffer,0,sizeof(framebuffer));
        if (ui.open) render_menu();
        else render_track();
    }
    int rc=oled_display_update(gesture_ipc.oled_address,framebuffer);
    waiting=rc<0;
    if (waiting) {
        gesture_ipc.oled_error=rc;
        failure=now;
    } else {
        gesture_ipc.oled_error=0;
        if (rc) ++gesture_ipc.oled_refreshes;
    }
}
