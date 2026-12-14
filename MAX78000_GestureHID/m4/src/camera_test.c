#include <stdint.h>
#include "FreeRTOS.h"
#include "task.h"
#include "camera.h"
#include "dma.h"
#include "gesture_ipc.h"
#include "camera_test.h"
#include "oled_panel.h"
extern volatile uint8_t camera_shared[8192];
/* SDK camera/PMIC setup uses MXC_Delay (SysTick), so initialize BEFORE scheduler.
 * Runtime capture uses DMA and RTOS delays; no SDK delay is called after startup. */
void camera_test_init(void) {
    int rc=MXC_DMA_Init();
    int channel=rc?rc:MXC_DMA_AcquireChannel();
    if(!rc && channel<0) rc=channel;
    if(!rc) rc=camera_init(10000000);
    if(!rc) rc=camera_setup(64,64,PIXFORMAT_RGB565,FIFO_FOUR_BYTE,USE_DMA,channel);
    gesture_ipc.camera_error=rc;
    gesture_ipc.camera_state=rc?4:1;
}
void camera_test_task(void *arg) {
    (void)arg;
    int capturing=0;
    TickType_t started=0;
    uint32_t capture_request=0;
    for(;;) {
        TickType_t now=xTaskGetTickCount();
        uint32_t request=gesture_ipc.camera_request;
        ipc_barrier();
        if(!capturing && request!=gesture_ipc.camera_completed &&
           gesture_ipc.camera_release==gesture_ipc.camera_completed) {
            if(!gesture_ipc.camera_error) {
                gesture_ipc.camera_state=2;
                camera_start_capture_image();
                capture_request=request;
                started=now;
                capturing=1;
            } else {
                ipc_barrier(); gesture_ipc.camera_completed=request;
            }
        }
        if(capturing && camera_is_image_rcv()) {
            uint8_t *raw; uint32_t length,w,h;
            camera_get_image(&raw,&length,&w,&h);
            if(length!=8192 || w!=64 || h!=64) gesture_ipc.camera_error=-3;
            else for(unsigned i=0;i<length;i++) camera_shared[i]=raw[i];
            gesture_ipc.camera_address=(uint32_t)camera_shared; gesture_ipc.camera_length=length;
            gesture_ipc.camera_width=w; gesture_ipc.camera_height=h;
            gesture_ipc.camera_state=gesture_ipc.camera_error?4:3;
            capturing=0;
            ipc_barrier(); gesture_ipc.camera_completed=capture_request;
        } else if(capturing && now-started>=pdMS_TO_TICKS(1500)) {
            /* A timeout leaves the possibly DMA-owned buffer unavailable until reset. */
            gesture_ipc.camera_error=-2; gesture_ipc.camera_state=4;
            capturing=0;
            ipc_barrier(); gesture_ipc.camera_completed=capture_request;
        }
        oled_panel_service(now);
        gesture_ipc.camera_stack_free=uxTaskGetStackHighWaterMark(NULL);
        vTaskDelay(1);
    }
}
