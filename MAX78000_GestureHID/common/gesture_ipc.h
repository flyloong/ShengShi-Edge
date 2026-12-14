/* Single-producer/single-consumer transport. Each index has exactly one writer. */
#ifndef GESTURE_IPC_H
#define GESTURE_IPC_H
#include <stdint.h>
#include "gesture_lib.h"
#define IPC_MAGIC 0x47455331u
#define IPC_FRAMES 16u
#define SENSOR_PIXELS 60u
#define DEBUG_RX_CAPACITY 256u
enum { SENSOR_BOOT = 0, SENSOR_OK = 1, SENSOR_CONFIG_ERROR = 2,
       SENSOR_NO_FRAMES = 3, SENSOR_SPI_ERROR = 4 };
enum { RPC_READ = 1, RPC_WRITE, RPC_RESET, RPC_CONTEXT, RPC_REGIONS, RPC_GEAR, RPC_FLIP, RPC_CAL, RPC_RANGE };
#define KWS_EVENTS 8u
#define KWS_TRACE_ROWS 32u
enum { KWS_TRACE_ENERGY = 1, KWS_TRACE_REJECT = 2, KWS_TRACE_SHANG_RECOVERY = 4 };
typedef struct {
    uint32_t sample;
    uint16_t level, floor;
    int16_t cnn[6], verifier_q8[4];
    int8_t candidate, active;
    uint8_t flags, mode;
} kws_trace_t;
_Static_assert(sizeof(kws_trace_t)==32, "KWS trace row layout");
typedef struct { uint32_t sequence,tick,class_id,confidence,raw_class,inference_us,flags; } kws_result_t;
typedef struct { uint32_t sequence, tick; int16_t pixels[SENSOR_PIXELS]; GestureResult result; } sensor_frame_t;
#define OLED_TRAIL_POINTS 32u
enum { OLED_SET_SOURCE = 1, OLED_SET_ORIENTATION };
typedef struct { int16_t x, y; } oled_point_t; /* Display coordinates in thousandths of a cell. */
typedef struct {
    uint32_t revision;
    oled_point_t point;
    int16_t peak;
    uint8_t source, orientation, sensor, link_ready, output_enabled;
    uint8_t hand, voice, voice_state, trail_head, trail_count;
    oled_point_t trail[OLED_TRAIL_POINTS];
} oled_view_t;
typedef struct {
    uint32_t magic, write_index, read_index;
    uint32_t state, heartbeat, frames, dropped, spi_errors, tick_hz;
    int32_t last_error;
    uint32_t context, frame_period_us, algorithm_us, gaps;
    uint32_t request, response, operation, address, length, value;
    int32_t rpc_result;
    uint8_t rpc_data[120];
    sensor_frame_t queue[IPC_FRAMES];
    uint32_t rv_stage, uart_owner, fault_pc, fault_cause;
    uint32_t check_address, check_expected, check_actual;
    uint32_t eoc_without_int;
    uint32_t camera_request, camera_completed, camera_release;
    uint32_t camera_address, camera_length, camera_width, camera_height;
    int32_t camera_error;
    uint32_t camera_state, rtos_ticks, gesture_stack_free, camera_stack_free;
    uint32_t rtos_fault;
    uint32_t kws_enable,kws_threshold,kws_test_request,kws_test_done;
    uint32_t kws_state; int32_t kws_error;
    uint32_t kws_samples,kws_rx_drop,kws_fifo_overrun,kws_level,kws_peak;
    uint32_t kws_inferences,kws_stack_free,kws_selftest,kws_last_class,kws_confidence;
    uint32_t kws_write,kws_read,kws_event_drop;
    kws_result_t kws_events[KWS_EVENTS];
    uint32_t kws_vad,kws_level_peak; /* packed high:16 low:16; atomic configuration */
    uint32_t pad_request_usage, pad_request_tick;
    uint32_t pad_ack_count, pad_ack_tick, pad_ack_key_flags;
    int32_t pad_uart_error;
    uint32_t debug_rx_write, debug_rx_read, debug_rx_errors, debug_rx_drops;
    uint8_t debug_rx[DEBUG_RX_CAPACITY];
    uint32_t optical_settings, optical_period_us;
    uint32_t kws_generation;
    uint32_t oled_address;
    int32_t oled_error;
    uint32_t oled_scl_hz, oled_draw_us;
    oled_view_t oled_view; /* RISC-V publishes this snapshot with an odd/even revision. */
    uint32_t oled_request, oled_operation, oled_value; /* M4 writes. */
    uint32_t oled_response;
    int32_t oled_result; /* RISC-V acknowledges after applying the setting. */
    uint32_t oled_refreshes, oled_keys, oled_menu, oled_presses;
    int32_t oled_key_error;
    uint32_t kws_profile_request, kws_profile_applied;
    uint32_t kws_trace_address, kws_trace_write, kws_trace_read, kws_trace_enabled;
} gesture_ipc_t;
extern volatile gesture_ipc_t gesture_ipc;
static inline void ipc_barrier(void) {
#ifdef __riscv
    /* MAX78000 RV traps on FENCE (confirmed on hardware). Shared SRAM is
       uncached; use volatile accesses and a compiler barrier on this core. */
    __asm volatile("" ::: "memory");
#else
    __asm volatile("dmb sy" ::: "memory");
#endif
}
_Static_assert(sizeof(gesture_ipc_t) <= 0xff8, "IPC memory overflow");
#endif
