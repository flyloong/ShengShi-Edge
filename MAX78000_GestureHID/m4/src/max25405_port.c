#include "max25405_port.h"
#include "FreeRTOS.h"
#include "task.h"
#include "range_settings.h"
#include "gesture_ipc.h"
#include "mxc_device.h"
#include "mxc_delay.h"
#include "gpio.h"
#include "spi.h"
#include "tmr.h"
#include <string.h>
static uint32_t tick_hz;
static volatile int complete, transfer_result;
static void transfer_done(void *req, int result) {
    (void)req; transfer_result = result; complete = 1;
}
uint32_t sensor_ticks(void) { return MXC_TMR_GetCount(MXC_TMR2); }
uint32_t sensor_tick_hz(void) { return tick_hz; }
int sensor_ready(void) { return !(MXC_GPIO_InGet(MXC_GPIO1, MXC_GPIO_PIN_6)); }
int sensor_bus_init(void) {
    /* TMR2 belongs exclusively to M4; no timer/SPI IRQ routing needed. */
    mxc_tmr_cfg_t t = {0};
    t.pres = TMR_PRES_8; t.mode = TMR_MODE_CONTINUOUS;
    t.bitMode = TMR_BIT_MODE_32; t.clock = MXC_TMR_IBRO_CLK; t.cmp_cnt = 0xffffffffu;
    int rc = MXC_TMR_Init(MXC_TMR2, &t, false);
    if (rc) return rc;
    tick_hz = MXC_TMR_GetPeriod(MXC_TMR2, t.clock, 8, 1);
    if (!tick_hz) return E_BAD_STATE;
    MXC_TMR_DisableInt(MXC_TMR2); MXC_TMR_Start(MXC_TMR2);
    MXC_GPIO_SetConfigLock(MXC_GPIO_CONFIG_UNLOCKED);
    /* Hold SD and SRAM chip selects inactive on the shared SPI bus. */
    mxc_gpio_cfg_t unused = {MXC_GPIO0, MXC_GPIO_PIN_4 | MXC_GPIO_PIN_10,
        MXC_GPIO_FUNC_OUT, MXC_GPIO_PAD_NONE, MXC_GPIO_VSSEL_VDDIOH, MXC_GPIO_DRVSTR_0};
    MXC_GPIO_OutSet(unused.port, unused.mask);
    if ((rc = MXC_GPIO_Config(&unused))) return rc;
    mxc_gpio_cfg_t intb = {MXC_GPIO1, MXC_GPIO_PIN_6, MXC_GPIO_FUNC_IN,
        MXC_GPIO_PAD_NONE, MXC_GPIO_VSSEL_VDDIOH, MXC_GPIO_DRVSTR_0};
    if ((rc = MXC_GPIO_Config(&intb))) return rc;
    /* SS1=P0.11, SCK=P0.7, MOSI=P0.5, MISO=P0.6; all at 3.3V. */
    mxc_spi_pins_t pins = {.clock=true, .ss1=true, .miso=true, .mosi=true, .vddioh=true};
    if ((rc = MXC_SPI_Init(MXC_SPI0, 1, 0, 2, 0, 1000000, pins))) return rc;
    if ((rc = MXC_SPI_SetDataSize(MXC_SPI0, 8))) return rc;
    if ((rc = MXC_SPI_SetWidth(MXC_SPI0, SPI_WIDTH_STANDARD))) return rc;
    return MXC_SPI_SetMode(MXC_SPI0, SPI_MODE_0);
}
static int transfer(uint8_t *tx, uint8_t *rx, unsigned length) {
    mxc_spi_req_t req = {.spi=MXC_SPI0, .ssIdx=1, .ssDeassert=1,
        .txData=tx, .rxData=rx, .txLen=length, .rxLen=length, .completeCB=transfer_done};
    complete = 0;
    int rc = MXC_SPI_MasterTransactionAsync(&req);
    if (rc) return rc;
    uint32_t start = sensor_ticks();
    while (!complete) {
        MXC_SPI_AsyncHandler(MXC_SPI0);
        if ((uint32_t)(sensor_ticks()-start) > tick_hz/100) {
            MXC_SPI_AbortAsync(MXC_SPI0); MXC_SPI_AbortTransmission(MXC_SPI0);
            return E_TIME_OUT;
        }
    }
    return transfer_result;
}
int sensor_read(uint8_t address, uint8_t *data, unsigned length) {
    if (!length || length > 120 || (unsigned)address+length > 256) return E_BAD_PARAM;
    uint8_t tx[122] = {0}, rx[122];
    tx[0] = address; tx[1] = 0x80;
    int rc = transfer(tx, rx, length+2);
    if (!rc) memcpy(data, rx+2, length);
    return rc;
}
int sensor_write(uint8_t address, uint8_t value) {
    uint8_t tx[3] = {address, 0, value}, rx[3];
    return transfer(tx, rx, 3);
}

int sensor_set_integration(unsigned integration_us)
{
    if (integration_us!=RANGE_DEFAULT_INTEGRATION_US && integration_us!=RANGE_LONG_INTEGRATION_US)
        return E_BAD_PARAM;
    uint8_t previous, measured;
    int rc=sensor_read(3,&previous,1);
    if (rc) return rc;
    uint8_t value=(previous & (uint8_t)~0x0e) | (integration_us==RANGE_LONG_INTEGRATION_US?6:4);
    if ((rc=sensor_write(2,0x80))) return rc;
    if ((rc=sensor_write(3,value))) return rc;
    if ((rc=sensor_read(3,&measured,1))) return rc;
    if (measured!=value) return E_COMM_ERR;
    if ((rc=sensor_read(0,&measured,1))) return rc;
    return sensor_write(2,2);
}

int sensor_measure_period(uint32_t *period_us)
{
    uint32_t started=sensor_ticks(), first=0;
    unsigned samples=0;
    while (sensor_ticks()-started < tick_hz/9) {
        uint8_t status;
        int rc=sensor_read(0,&status,1);
        if (rc) return rc;
        if (status&4) {
            uint32_t now=sensor_ticks();
            if (samples==0) first=now;
            if (++samples==3) {
                *period_us=(uint32_t)((uint64_t)(now-first)*500000/tick_hz);
                return *period_us>=9000 && *period_us<=30000 ? E_NO_ERROR : E_BAD_STATE;
            }
        }
        /* Period measurement runs inside the optical task. Yield between polls
         * so changing the integration profile cannot stall the voice task. */
        vTaskDelay(1);
    }
    return E_TIME_OUT;
}
int sensor_defaults(void) {
    /* ADI v1p0 MAX25405 tuning. Configure while shut down. */
    const uint8_t settings[][2] = {{1,4},{3,0x24},{4,0x8c},{5,8},{6,15},
        {0xa5,0x88},{0xa6,0x88},{0xa7,0x88},{0xa8,0x88},{0xa9,0x88},{0xc1,0x0a}};
    int rc = sensor_write(2, 0x80);
    if (rc) return rc;
    for (unsigned i=0; i<sizeof(settings)/sizeof(settings[0]); ++i) {
        uint8_t actual;
        if ((rc=sensor_write(settings[i][0], settings[i][1]))) return rc;
        if ((rc=sensor_read(settings[i][0], &actual, 1))) return rc;
        gesture_ipc.check_address=settings[i][0];
        gesture_ipc.check_expected=settings[i][1];
        gesture_ipc.check_actual=actual;
        if (actual != settings[i][1]) return E_COMM_ERR;
    }
    uint8_t status;
    if ((rc=sensor_read(0, &status, 1))) return rc;
    return sensor_write(2, 2);
}
