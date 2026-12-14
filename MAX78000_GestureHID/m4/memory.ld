/**
 * Configuration for MAX78000-CTBGA.
 *
 * This file was generated using Analog Devices CodeFusion Studio.
 * https://github.com/analogdevicesinc/codefusion-studio
 *
 * Generated at: 2026-09-06T13:44:28.859Z *
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) 2026 Analog Devices, Inc.
 */


MEMORY {
    ROM         (rx)  : ORIGIN = 0x00000000, LENGTH = 0x00010000 /* 64kB ROM */
    FLASH       (rx)  : ORIGIN = 0x10000000, LENGTH = 0x00080000 /* FLASH  */
    SRAM        (rw)  : ORIGIN = 0x20000000, LENGTH = 0x00010000 /* SRAM   */
    AUDIO       (rw)  : ORIGIN = 0x20017000, LENGTH = 0x00004000
    CAMERA      (rw)  : ORIGIN = 0x2001C000, LENGTH = 0x00002000
    VOICE_STFT  (rw)  : ORIGIN = 0x2001E000, LENGTH = 0x00002000
    IPC         (rw)  : ORIGIN = 0x2001B000, LENGTH = 0x00000FF8
    SHARED      (rw)  : ORIGIN = 0x2001BFF8, LENGTH = 0x00000008 /* SHARED */
}

__shared_origin = ORIGIN(SHARED);
__shared_length = LENGTH(SHARED);

SECTIONS { .gesture_ipc (NOLOAD) : { KEEP(*(.gesture_ipc)) } > IPC }
ASSERT(SIZEOF(.gesture_ipc) <= LENGTH(IPC), "Gesture IPC overflow")

SECTIONS { .camera_shared (NOLOAD) : { KEEP(*(.camera_shared)) } > CAMERA }
ASSERT(SIZEOF(.camera_shared) <= LENGTH(CAMERA), "Camera shared overflow")
SECTIONS { .voice_stft (NOLOAD) : { KEEP(*(.voice_stft)) } > VOICE_STFT }
SECTIONS { .voice_rx (NOLOAD) : { KEEP(*(.voice_rx)) } > VOICE_STFT }
SECTIONS { .voice_trace (NOLOAD) : { KEEP(*(.voice_trace)) } > VOICE_STFT }
ASSERT(SIZEOF(.voice_stft) + SIZEOF(.voice_rx) + SIZEOF(.voice_trace) <= LENGTH(VOICE_STFT), "Voice work area overflow")
SECTIONS { .kws_audio (NOLOAD) : { KEEP(*(.kws_audio)) } > AUDIO }
ASSERT(SIZEOF(.kws_audio) == 16384, "KWS audio size mismatch")
INCLUDE port_sections.ld
