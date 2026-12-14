#include <stdint.h>
/* SRAM2, addressable by BOTH cores. DMA buffer stays private to M4. */
__attribute__((section(".camera_shared"),aligned(4))) volatile uint8_t camera_shared[8192];
