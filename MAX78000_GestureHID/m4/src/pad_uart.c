#include "pad_uart.h"
#include "gesture_ipc.h"
#include "voice_wire.h"
#include "mxc_device.h"
#include "gpio.h"
#include "tmr.h"
#include "uart.h"

static vw_parser parser;
static uint32_t last_tx;
static uint16_t sequence;
static uint8_t tx[VW_SIZE];
static unsigned offset = VW_SIZE;
static uint8_t last_key = UINT8_MAX;
static int initialized;
static volatile uint8_t rx[128];
static volatile unsigned rx_head, rx_tail;

void UART2_IRQHandler(void)
{
    uint32_t flags = MXC_UART_GetFlags(MXC_UART2);
    MXC_UART_ClearFlags(MXC_UART2, flags);
    while (MXC_UART_GetRXFIFOAvailable(MXC_UART2)) {
        int byte = MXC_UART_ReadCharacterRaw(MXC_UART2);
        if (byte < 0) break;
        unsigned next = (rx_head + 1) & 127u;
        if (next != rx_tail) {
            rx[rx_head] = (uint8_t)byte;
            rx_head = next;
        }
    }
}

int pad_uart_init(void)
{
    int rc = MXC_UART_Init(MXC_UART2, VW_BAUD, MXC_UART_APB_CLK);
    if (rc) return rc;
    rc = MXC_GPIO_SetVSSEL(MXC_GPIO1, MXC_GPIO_VSSEL_VDDIOH, MXC_GPIO_PIN_0 | MXC_GPIO_PIN_1);
    if (rc) return rc;
    if (MXC_UART_GetFrequency(MXC_UART2) != VW_BAUD) return E_BAD_STATE;
    MXC_UART_SetRXThreshold(MXC_UART2, 1);
    MXC_UART_ClearFlags(MXC_UART2, UINT32_MAX);
    MXC_UART_EnableInt(MXC_UART2, MXC_F_UART_INT_EN_RX_THD | MXC_F_UART_INT_EN_RX_OV |
                       MXC_F_UART_INT_EN_RX_FERR | MXC_F_UART_INT_EN_RX_PAR);
    NVIC_SetPriority(UART2_IRQn, 3);
    NVIC_ClearPendingIRQ(UART2_IRQn);
    NVIC_EnableIRQ(UART2_IRQn);
    initialized = 1;
    return E_NO_ERROR;
}

void pad_uart_poll(uint32_t now, uint32_t heartbeat_ticks, uint8_t usage)
{
    if (!initialized) return;

    for (unsigned count = 0; count < 64 && rx_tail != rx_head; ++count) {
        uint8_t byte = rx[rx_tail];
        rx_tail = (rx_tail + 1) & 127u;
        vw_frame ack;
        if (vw_feed(&parser, byte, &ack) && ack.type == VW_ACK) {
            gesture_ipc.pad_ack_key_flags = ack.key | ((uint32_t)ack.flags << 8);
            gesture_ipc.pad_ack_tick = now;
            ipc_barrier();
            ++gesture_ipc.pad_ack_count;
        }
    }

    if (offset == VW_SIZE && (usage != last_key || now - last_tx >= heartbeat_ticks)) {
        vw_frame frame = {VW_STATE, usage, 0, sequence++, VW_LEASE_MS};
        vw_encode(tx, &frame);
        offset = 0;
        last_key = usage;
        last_tx = now;
    }
    uint32_t tx_start = MXC_TMR_GetCount(MXC_TMR2);
    while (offset < VW_SIZE && MXC_TMR_GetCount(MXC_TMR2)-tx_start < heartbeat_ticks/400) {
        int written = MXC_UART_WriteTXFIFO(MXC_UART2, tx + offset, VW_SIZE - offset);
        if (written > 0) offset += (unsigned)written;
    }
}

