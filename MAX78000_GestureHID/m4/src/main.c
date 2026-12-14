#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include "uart.h"
#include "gpio.h"
#include "mxc_device.h"
#include "mxc_sys.h"
#include "mxc_delay.h"
#include "gesture_ipc.h"
#include "gesture_lib.h"
#include "max25405_port.h"
#include "pad_uart.h"
#include "motion_keys.h"
#include "range_settings.h"
#include "FreeRTOS.h"
#include "task.h"
#include "camera_test.h"
#include "oled_display.h"
#include "oled_panel.h"
#include "voice_port.h"
#ifndef APP_UART_BAUD
#define APP_UART_BAUD 921600
#endif

/* Only M4 writes UART during boot, before handing ownership to RISC-V. */
static void boot_log(const char *fmt, ...) {
    char buf[240]; va_list ap; va_start(ap,fmt);
    int n=vsnprintf(buf,sizeof(buf),fmt,ap); va_end(ap);
    if(n<0) return;
    unsigned len=(unsigned)n<sizeof(buf)?(unsigned)n:sizeof(buf)-1, sent=0;
    for(unsigned retry=0; sent<len && retry<2000; ++retry) {
        sent+=MXC_UART_WriteTXFIFO(MXC_UART3,(uint8_t *)buf+sent,len-sent);
        MXC_Delay(100);
    }
}
static unsigned flip_pixels;
static int configured;
static int sampling_restarted;

static void set_range_algorithm(unsigned integration, unsigned start, unsigned hold, uint32_t period,
                                int recalibrate)
{
    GestureConfig cfg;
    getGestureConfig(&cfg);
    cfg.trackingConfig.start_detection_threshold=(int)start;
    cfg.trackingConfig.end_detection_threshold=(int)hold;
    if (recalibrate) {
        cfg.adc_full_scale=integration==RANGE_LONG_INTEGRATION_US ? 16384 : 8192;
        cfg.sample_period_ms=integration==RANGE_LONG_INTEGRATION_US ? period/1000.f : 12.5f;
        cfg.hold_gesture_state_n=(uint32_t)(62.5f/cfg.sample_period_ms+.5f);
        cfg.hold_rotation_state_n=(uint32_t)(187.5f/cfg.sample_period_ms+.5f);
    }
    configGesture(&cfg);
    if (recalibrate) forceTrackingCalibration();
    gesture_ipc.optical_period_us=period;
    gesture_ipc.optical_settings=range_pack(integration,start,hold);
}

static int apply_range(unsigned integration, unsigned start, unsigned hold)
{
    if (!configured) return E_BAD_STATE;
    if (!range_valid(integration,start,hold)) return E_BAD_PARAM;
    uint32_t previous=gesture_ipc.optical_settings;
    if (previous==range_pack(integration,start,hold)) return E_NO_ERROR;
    unsigned old_integration=range_integration(previous);
    uint32_t period=gesture_ipc.optical_period_us;
    int changed=integration!=old_integration;
    if (changed) {
        sampling_restarted=1;
        int rc=sensor_set_integration(integration);
        if (!rc) rc=sensor_measure_period(&period);
        if (rc) {
            if (sensor_set_integration(old_integration)) {
                configured=0;
                gesture_ipc.state=SENSOR_CONFIG_ERROR;
            }
            resetGesture();
            gesture_ipc.last_error=rc;
            return rc;
        }
        if (integration==RANGE_DEFAULT_INTEGRATION_US) period=RANGE_DEFAULT_PERIOD_US;
    }
    set_range_algorithm(integration,start,hold,period,changed);
    gesture_ipc.last_error=0;
    return E_NO_ERROR;
}

/* UART3 receives on M4 so a full heatmap transmit on RV cannot starve RX. */
void UART3_IRQHandler(void)
{
    uint32_t flags=MXC_UART_GetFlags(MXC_UART3);
    MXC_UART_ClearFlags(MXC_UART3,flags);
    if (flags & (MXC_F_UART_INT_FL_RX_OV | MXC_F_UART_INT_FL_RX_FERR | MXC_F_UART_INT_FL_RX_PAR))
        ++gesture_ipc.debug_rx_errors;
    while (MXC_UART_GetRXFIFOAvailable(MXC_UART3)) {
        int byte=MXC_UART_ReadCharacterRaw(MXC_UART3);
        if (byte < 0) break;
        uint32_t write=gesture_ipc.debug_rx_write;
        if (write-gesture_ipc.debug_rx_read >= DEBUG_RX_CAPACITY) {
            ++gesture_ipc.debug_rx_drops;
        } else {
            gesture_ipc.debug_rx[write % DEBUG_RX_CAPACITY]=(uint8_t)byte;
            ipc_barrier();
            gesture_ipc.debug_rx_write=write+1;
        }
    }
}

static void service_rpc(void) {
    uint32_t request=gesture_ipc.request;
    if (request==gesture_ipc.response) return;
    ipc_barrier();
    uint8_t data[120]; unsigned length=gesture_ipc.length;
    int rc=0;
    switch (gesture_ipc.operation) {
    case RPC_READ:
        rc=sensor_read(gesture_ipc.address,data,length);
        if (!rc) for (unsigned i=0;i<length;++i) gesture_ipc.rpc_data[i]=data[i];
        break;
    case RPC_WRITE:
        rc=sensor_write(gesture_ipc.address,gesture_ipc.value); resetGesture(); break;
    case RPC_RESET:
        rc=sensor_defaults(); configured=!rc;
        gesture_ipc.last_error=rc;
        gesture_ipc.state=rc?SENSOR_CONFIG_ERROR:SENSOR_OK;
        sampling_restarted=1;
        if (!rc) set_range_algorithm(RANGE_DEFAULT_INTEGRATION_US,RANGE_DEFAULT_START,RANGE_DEFAULT_HOLD,
                                     RANGE_DEFAULT_PERIOD_US,1);
        break;
    case RPC_RANGE:
        rc=apply_range(gesture_ipc.address,gesture_ipc.length,gesture_ipc.value);
        break;
    case RPC_CONTEXT:
        setGestureContext(gesture_ipc.value);
        if (gesture_ipc.value&MOTION_MODE_FLAG) setAnalogRotationFactor(0);
        resetGesture();
        break;
    case RPC_REGIONS: setTrackingRegionSelection(gesture_ipc.address,gesture_ipc.value); resetGesture(); break;
    case RPC_GEAR: setAnalogRotationFactor(gesture_ipc.value); break;
    case RPC_FLIP: flip_pixels=gesture_ipc.value; resetGesture(); break;
    case RPC_CAL:
        if (getGestureConfigPtr()->context&MOTION_MODE_FLAG) resetGesture();
        if (getGestureConfigPtr()->context & TRACKING_ENABLE) forceTrackingCalibration();
        else resetGesture();
        break;
    default: rc=E_BAD_PARAM;
    }
    gesture_ipc.context=getGestureConfigPtr()->context;
    gesture_ipc.rpc_result=rc;
    ipc_barrier(); gesture_ipc.response=request;
}
static void gesture_task(void *arg) {
    (void)arg;
    int rc;
    uint32_t last_frame=sensor_ticks(), last_poll=last_frame;
    for (;;) {
        service_rpc();
        int int_active=sensor_ready();
        uint32_t request_tick=gesture_ipc.pad_request_tick;
        ipc_barrier();
        uint32_t now=sensor_ticks();
        uint8_t usage=now-request_tick < sensor_tick_hz()*8/100 ? (uint8_t)gesture_ipc.pad_request_usage : 0;
        pad_uart_poll(now,sensor_tick_hz()/20,usage);
        if (configured && (int_active || (uint32_t)(now-last_poll)>=sensor_tick_hz()/1000)) {
            last_poll=now;
            uint8_t data[120], status;
            rc=sensor_read(0,&status,1);
            if (!rc && (status&4)) {
                if (!int_active) ++gesture_ipc.eoc_without_int;
                rc=sensor_read(0x10,data,sizeof(data));
                if (!rc) {
                    uint32_t tick=sensor_ticks(), seq=++gesture_ipc.frames;
                    uint32_t us=(uint32_t)((uint64_t)(tick-last_frame)*1000000/sensor_tick_hz());
                    last_frame=tick;
                    if (sampling_restarted) {
                        sampling_restarted=0;
                        gesture_ipc.frame_period_us=0;
                    } else if (seq>1) {
                        gesture_ipc.frame_period_us=us;
                        if (us>range_gap_us(gesture_ipc.optical_period_us) || us<5000) {
                            ++gesture_ipc.gaps; resetGesture();
                        }
                    }
                    int pixels[60], work[60];
                    for (unsigned i=0;i<60;++i) {
                        unsigned j=flip_pixels?59-i:i;
                        uint16_t raw=((uint16_t)data[2*j]<<8)|data[2*j+1];
                        pixels[i]=(raw&0x8000u)?(int32_t)raw-65536:raw;
                    }
                    memcpy(work,pixels,sizeof(work));
                    GestureResult result;
                    uint32_t start=sensor_ticks();
                    runGesture(work,&result);
                    gesture_ipc.algorithm_us=(uint32_t)((uint64_t)(sensor_ticks()-start)*1000000/sensor_tick_hz());
                    /* Recognition always runs, even when a slow host fills the result queue. */
                    uint32_t wr=gesture_ipc.write_index, rd=gesture_ipc.read_index;
                    ipc_barrier();
                    if ((uint32_t)(wr-rd)<IPC_FRAMES) {
                        volatile sensor_frame_t *f=&gesture_ipc.queue[wr%IPC_FRAMES];
                        f->sequence=seq; f->tick=tick;
                        for (unsigned i=0;i<60;++i) f->pixels[i]=pixels[i];
                        memcpy((void *)&f->result,&result,sizeof(result));
                        ipc_barrier(); gesture_ipc.write_index=wr+1;
                    } else ++gesture_ipc.dropped;
                    gesture_ipc.state=SENSOR_OK;
                }
            }
            if (rc) { ++gesture_ipc.spi_errors; gesture_ipc.last_error=rc; gesture_ipc.state=SENSOR_SPI_ERROR; }
        }
        if (gesture_ipc.state==SENSOR_OK && (uint32_t)(sensor_ticks()-last_frame)>sensor_tick_hz()/2)
            gesture_ipc.state=SENSOR_NO_FRAMES;
        /* Yield to camera/idle; TMR2 retains sub-millisecond acquisition timing.
           No MXC_Delay here: FreeRTOS owns SysTick. */
        gesture_ipc.rtos_ticks=xTaskGetTickCount();
        gesture_ipc.gesture_stack_free=uxTaskGetStackHighWaterMark(NULL);
        vTaskDelay(1);
    }
}
int main(void) {
    /* Also handle a debugger restarting M4 while an old RISC-V image is active. */
    MXC_SYS_RISCVShutdown();
    /* The SDK's 8-byte mailbox/SystemCoreClock region is NOT cleared here. */
    memset((void *)&gesture_ipc,0,sizeof(gesture_ipc));
    /* Match the 100 MHz CPU clock used by the verified VoiceHID v24 feature pipeline. */
    MXC_SYS_ClockSourceEnable(MXC_SYS_CLOCK_IPO);
    MXC_SYS_Clock_Select(MXC_SYS_CLOCK_IPO);
    MXC_GCR->pm &= ~MXC_F_GCR_PM_IPO_PD;
    SystemCoreClockUpdate();
    MXC_GPIO_SetConfigLock(MXC_GPIO_CONFIG_UNLOCKED);
    if (MXC_UART_Init(MXC_UART3,APP_UART_BAUD,MXC_UART_IBRO_CLK) ||
        MXC_GPIO_SetVSSEL(MXC_GPIO2,MXC_GPIO_VSSEL_VDDIOH,MXC_GPIO_PIN_6|MXC_GPIO_PIN_7))
        while (1) {}
    MXC_UART_SetRXThreshold(MXC_UART3,1);
    MXC_UART_ClearFlags(MXC_UART3,UINT32_MAX);
    MXC_UART_EnableInt(MXC_UART3,MXC_F_UART_INT_EN_RX_THD | MXC_F_UART_INT_EN_RX_OV |
                       MXC_F_UART_INT_EN_RX_FERR | MXC_F_UART_INT_EN_RX_PAR);
    NVIC_SetPriority(UART3_IRQn,4);
    NVIC_ClearPendingIRQ(UART3_IRQn);
    NVIC_EnableIRQ(UART3_IRQn);
    boot_log("\r\n[BOOT] MAX25405 Direction HID; UART3 %lu 8N1 RX=P2.6 TX=P2.7\r\n",(unsigned long)APP_UART_BAUD);
    configGesture(NULL); setGestureContext(MOTION_CONTEXT);
    setAnalogRotationFactor(0); resetGesture();
    gesture_ipc.optical_period_us=RANGE_DEFAULT_PERIOD_US;
    gesture_ipc.optical_settings=range_pack(RANGE_DEFAULT_INTEGRATION_US,RANGE_DEFAULT_START,RANGE_DEFAULT_HOLD);
    gesture_ipc.context=getGestureConfigPtr()->context;
    int rc=sensor_bus_init();
    gesture_ipc.tick_hz=sensor_tick_hz();
    gesture_ipc.last_error=rc;
    if (!rc) {
        rc=sensor_defaults(); configured=!rc;
        gesture_ipc.last_error=rc;
        gesture_ipc.state=rc?SENSOR_CONFIG_ERROR:SENSOR_OK;
    } else gesture_ipc.state=SENSOR_SPI_ERROR;
    boot_log("[TEST] SPI/timer: tick_hz=%lu; sensor state=%lu error=%ld\r\n",
        (unsigned long)gesture_ipc.tick_hz,(unsigned long)gesture_ipc.state,(long)gesture_ipc.last_error);
    if (gesture_ipc.state==SENSOR_CONFIG_ERROR)
        boot_log("[FAIL] MAX25405 register 0x%02lx expected=0x%02lx actual=0x%02lx; check power/CS/SPI\r\n",
            (unsigned long)gesture_ipc.check_address,(unsigned long)gesture_ipc.check_expected,(unsigned long)gesture_ipc.check_actual);
    camera_test_init();
    boot_log("[TEST] camera init error=%ld; RGB565 64x64\r\n",(long)gesture_ipc.camera_error);
    voice_init();
    gesture_ipc.pad_uart_error=pad_uart_init();
    boot_log("[TEST] VoiceHID ZH v33: selftest=%lu (1=PASS), error=%ld; I2S 16000Hz\r\n",
        (unsigned long)gesture_ipc.kws_selftest,(long)gesture_ipc.kws_error);
    unsigned oled_address, oled_scl_hz;
    uint32_t oled_started=sensor_ticks();
    gesture_ipc.oled_error=oled_display_init(&oled_address,&oled_scl_hz);
    gesture_ipc.oled_address=oled_address;
    gesture_ipc.oled_scl_hz=oled_scl_hz;
    if(gesture_ipc.tick_hz)
        gesture_ipc.oled_draw_us=(uint32_t)((uint64_t)(sensor_ticks()-oled_started)*1000000/gesture_ipc.tick_hz);
    boot_log("[TEST] SSD1315: address=0x%02x error=%ld scl=%u Hz draw=%lu us\r\n",
        oled_address,(long)gesture_ipc.oled_error,oled_scl_hz,(unsigned long)gesture_ipc.oled_draw_us);
    oled_panel_init_keys();
    boot_log("[TEST] Starting RISC-V\r\n");
    ipc_barrier(); gesture_ipc.magic=IPC_MAGIC; ipc_barrier();
    MXC_SYS_RISCVRun();
    for(unsigned wait=0;wait<1000 && gesture_ipc.rv_stage!=4 && gesture_ipc.rv_stage!=0xff;++wait) MXC_Delay(1000);
    if(gesture_ipc.rv_stage!=4) {
        MXC_SYS_RISCVShutdown();
        while(1) {
            boot_log("[FAIL] RISC-V startup stage=%lu pc=0x%08lx cause=0x%08lx; reset required\r\n",
                (unsigned long)gesture_ipc.rv_stage,(unsigned long)gesture_ipc.fault_pc,(unsigned long)gesture_ipc.fault_cause);
            MXC_Delay(2000000);
        }
    }
    boot_log("[PASS] RISC-V ready; UART handoff. Commands: help, ping, status, reset\r\n");
    MXC_Delay(20000); ipc_barrier(); gesture_ipc.uart_owner=1;
    for(unsigned wait=0;wait<1000 && !gesture_ipc.heartbeat;++wait) MXC_Delay(1000);
    if(!gesture_ipc.heartbeat) {
        MXC_SYS_RISCVShutdown();
        while(1) {
            boot_log("[FAIL] RISC-V has no heartbeat; stage=%lu pc=0x%08lx cause=%lu\r\n",
                (unsigned long)gesture_ipc.rv_stage,(unsigned long)gesture_ipc.fault_pc,(unsigned long)gesture_ipc.fault_cause);
            MXC_Delay(2000000);
        }
    }
    if (!gesture_ipc.tick_hz) while (1) { MXC_Delay(1000); }
    if (xTaskCreate(gesture_task,"gesture",2048,NULL,3,NULL)!=pdPASS ||
        xTaskCreate(voice_task,"voice",768,NULL,2,NULL)!=pdPASS ||
        xTaskCreate(camera_test_task,"camera",768,NULL,1,NULL)!=pdPASS) {
        gesture_ipc.rtos_fault=1; while(1) {}
    }
    vTaskStartScheduler();
    gesture_ipc.rtos_fault=2; while(1) {}
}

void vApplicationMallocFailedHook(void) { gesture_ipc.rtos_fault=3; taskDISABLE_INTERRUPTS(); while(1) {} }
void vApplicationStackOverflowHook(TaskHandle_t task, char *name) {
    (void)task; (void)name; gesture_ipc.rtos_fault=4; taskDISABLE_INTERRUPTS(); while(1) {}
}
