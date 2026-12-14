#ifndef PAD_UART_H
#define PAD_UART_H

#include <stdint.h>

typedef struct {
    uint32_t ack_count;
    uint32_t ack_tick;
    uint8_t ack_key;
    uint8_t ack_flags;
} pad_uart_status_t;

int pad_uart_init(void);
void pad_uart_poll(uint32_t now, uint32_t heartbeat_ticks, uint8_t usage);

#endif
