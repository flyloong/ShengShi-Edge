#include "gesture_ipc.h"
volatile gesture_ipc_t gesture_ipc __attribute__((section(".gesture_ipc"), aligned(4)));
