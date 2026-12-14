/* M4 owns board initialization; these markers also diagnose startup failures. */
#include "soc_init.h"
#include "gesture_ipc.h"
int PreInit(void) { gesture_ipc.rv_stage=1; return 0; }
int PinInit(void) { gesture_ipc.rv_stage=2; return 0; }
int PeripheralInit(void) { gesture_ipc.rv_stage=3; return 0; }
void illegal_insn_handler(void) {
    unsigned pc, cause;
    __asm volatile("csrr %0, mepc" : "=r"(pc));
    __asm volatile("csrr %0, mcause" : "=r"(cause));
    gesture_ipc.fault_pc=pc; gesture_ipc.fault_cause=cause;
    ipc_barrier(); gesture_ipc.rv_stage=0xff;
    while (1) {}
}
