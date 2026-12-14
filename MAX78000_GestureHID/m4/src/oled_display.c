#include <stdint.h>
#include <string.h>

#include "i2c.h"
#include "max25405_port.h"
#include "oled_display.h"

enum { PAGES = OLED_HEIGHT / 8, CHUNK = 32 };
static uint8_t sent[OLED_FRAME_BYTES];
static unsigned next_column;

static int timed_out(uint32_t start)
{
    /* TMR2 is independent of the FreeRTOS SysTick. */
    return sensor_ticks()-start>=sensor_tick_hz()/40;
}

static int wait_bus_idle(void)
{
    uint32_t start=sensor_ticks();
    while ((MXC_I2C1->status & MXC_F_I2C_STATUS_BUSY) ||
           (MXC_I2C1->mstctrl & MXC_F_I2C_MSTCTRL_STOP)) {
        if (timed_out(start)) return E_TIME_OUT;
    }
    return E_NO_ERROR;
}

static int write_oled(unsigned address, uint8_t control, const uint8_t *data, unsigned length)
{
    if (length > CHUNK) return E_BAD_PARAM;
    int rc = wait_bus_idle();
    if (rc) return rc;

    uint8_t bytes[CHUNK + 1];
    bytes[0] = control;
    memcpy(bytes + 1, data, length);
    const uint32_t errors = MXC_F_I2C_INTFL0_ARB_ERR | MXC_F_I2C_INTFL0_TO_ERR |
        MXC_F_I2C_INTFL0_ADDR_NACK_ERR | MXC_F_I2C_INTFL0_DATA_ERR |
        MXC_F_I2C_INTFL0_START_ERR | MXC_F_I2C_INTFL0_STOP_ERR;

    /* Reuse the PMIC bus and bound both TX and STOP waits. */
    mxc_i2c_regs_t *bus = MXC_I2C1;
    bus->txctrl0 |= MXC_F_I2C_TXCTRL0_FLUSH;
    uint32_t start=sensor_ticks();
    while (bus->txctrl0 & MXC_F_I2C_TXCTRL0_FLUSH)
        if (timed_out(start)) return E_TIME_OUT;
    bus->intfl0 = bus->intfl0;
    bus->intfl1 = bus->intfl1;
    bus->fifo = address << 1;
    bus->mstctrl |= MXC_F_I2C_MSTCTRL_START;

    unsigned queued = 0;
    int stop_requested = 0;
    rc = E_TIME_OUT;
    start=sensor_ticks();
    for (;;) {
        uint32_t flags = bus->intfl0;
        if (flags & errors) {
            rc = (flags & MXC_F_I2C_INTFL0_ADDR_NACK_ERR) ? E_NO_DEVICE : E_COMM_ERR;
            break;
        }
        if (stop_requested) {
            if ((flags & MXC_F_I2C_INTFL0_DONE) && !(bus->mstctrl & MXC_F_I2C_MSTCTRL_STOP))
                return (flags & MXC_F_I2C_INTFL0_ADDR_ACK) ? E_NO_ERROR : E_NO_DEVICE;
        } else {
            queued += (unsigned)MXC_I2C_WriteTXFIFO(bus, bytes + queued, length + 1 - queued);
            if (queued == length + 1) {
                bus->mstctrl |= MXC_F_I2C_MSTCTRL_STOP;
                stop_requested = 1;
            }
        }
        if (timed_out(start)) break;
    }
    if (!stop_requested) bus->mstctrl |= MXC_F_I2C_MSTCTRL_STOP;
    int idle = wait_bus_idle();
    return idle ? idle : rc;
}

int oled_display_init(unsigned *address, unsigned *scl_hz)
{
    *address = 0;
    *scl_hz = 0;
    uint32_t enabled = MXC_F_I2C_CTRL_EN | MXC_F_I2C_CTRL_MST_MODE;
    if ((MXC_I2C1->ctrl & enabled) != enabled || !sensor_tick_hz()) return E_BAD_STATE;
    int rc = wait_bus_idle();
    if (rc) return rc;
    /* The board initialized the PMIC at 100 kHz. Switch its idle bus to
       Fast-mode once camera and microphone power setup is complete. */
    int frequency = MXC_I2C_SetFrequency(MXC_I2C1, 400000);
    if (frequency < 0) return frequency;
    *scl_hz = (unsigned)frequency;

    const uint8_t probe[] = {0xe3}; /* SSD1315 NOP. */
    rc = write_oled(0x3c, 0x00, probe, sizeof(probe));
    if (rc == E_NO_DEVICE) {
        rc = write_oled(0x3d, 0x00, probe, sizeof(probe));
        if (!rc) *address = 0x3d;
    } else if (!rc) *address = 0x3c;
    if (rc) return rc;

    const uint8_t init[] = {
        0xae,             /* Display off while loading the frame. */
        0xd5, 0x80,       /* Default oscillator and clock divide. */
        0xa8, OLED_HEIGHT - 1, /* Multiplex ratio. */
        0xd3, 0x00, 0x40, /* Display offset and start line. */
        0xa1, 0xc8,       /* Segment remap and COM scan direction. */
        0xda, 0x12,       /* Alternate COM pin configuration for 128x64. */
        0x81, 0x7f, 0xd9, 0x22, 0xdb, 0x20, /* Contrast, precharge, VCOMH. */
        0xa4, 0xa6, 0x2e, /* RAM display, normal polarity, no scrolling. */
        0x20, 0x00,       /* Horizontal RAM addressing. */
        0x21, 0, OLED_WIDTH - 1, 0x22, 0, PAGES - 1
    };
    rc = write_oled(*address, 0x00, init, sizeof(init));
    if (rc) return rc;

    const uint8_t blank[CHUNK] = {0};
    for (unsigned offset = 0; offset < OLED_FRAME_BYTES; offset += CHUNK) {
        rc = write_oled(*address, 0x40, blank, sizeof(blank));
        if (rc) return rc;
    }
    memset(sent, 0, sizeof(sent));
    next_column=0;

    const uint8_t enable[] = {0x8d, 0x14, 0xaf}; /* 7.5 V charge pump, display on. */
    return write_oled(*address, 0x00, enable, sizeof(enable));
}

int oled_display_update(unsigned address, const uint8_t frame[OLED_FRAME_BYTES])
{
    unsigned start=next_column;
    while (sent[start]==frame[start]) {
        start=(start+1)%OLED_FRAME_BYTES;
        if (start==next_column) return 0;
    }
    unsigned page=start/OLED_WIDTH, column=start%OLED_WIDTH;
    unsigned limit=OLED_WIDTH-column;
    if (limit>CHUNK) limit=CHUNK;
    unsigned end=start+limit-1;
    while (sent[end]==frame[end]) --end;
    const uint8_t window[]={0x21,column,end%OLED_WIDTH,0x22,page,page};
    int rc=write_oled(address,0x00,window,sizeof(window));
    if (!rc) rc=write_oled(address,0x40,frame+start,end-start+1);
    if (rc) return rc;
    memcpy(sent+start,frame+start,end-start+1);
    next_column=(end+1)%OLED_FRAME_BYTES;
    return 1;
}
