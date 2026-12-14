#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "direction_pad.h"
#include "gesture_lib.h"
#include "voice_wire.h"

static void frame(direction_pad_t *pad, float x, float y, unsigned count)
{
    for (unsigned i = 0; i < count; ++i) direction_pad_update(pad, true, x, y);
}

static void tracking_spot(direction_pad_t *pad, float x, float y, unsigned count)
{
    for (unsigned i = 0; i < count; ++i) {
        int pixels[60];
        for (unsigned j = 0; j < 60; ++j) {
            float dx = (j % 10) - x;
            float dy = (j / 10) - y;
            pixels[j] = 100 + (int)(2200 * expf(-(dx*dx + dy*dy)/2.0f));
        }
        GestureResult result;
        runGesture(pixels, &result);
        direction_pad_update(pad, result.state == 1 && result.gesture != GEST_ERROR_OVERRANGE,
                             result.x, result.y);
    }
}

int main(void)
{
    direction_pad_t pad = {0};
    frame(&pad, 4.5f, 2.5f, 4);
    assert(pad.active == PAD_NONE);
    frame(&pad, 4.5f, .3f, 2);
    assert(pad.candidate == PAD_UP && pad.active == PAD_NONE);
    frame(&pad, 4.5f, .3f, 1);
    assert(pad.active == PAD_UP);
    frame(&pad, 4.5f, 1.79f, 4);
    assert(pad.active == PAD_UP);
    frame(&pad, 6.75f, 1.25f, 4);
    assert(pad.active == PAD_UP);
    frame(&pad, 8, 2.5f, 3);
    assert(pad.active == PAD_RIGHT);
    frame(&pad, 4.5f, 4.6f, 3);
    assert(pad.active == PAD_DOWN);
    frame(&pad, 1, 2.5f, 3);
    assert(pad.active == PAD_LEFT);
    frame(&pad, 4.5f, 2.5f, 1);
    assert(pad.active == PAD_NONE);
    frame(&pad, 6.75f, 1.25f, 4);
    assert(pad.active == PAD_NONE);
    frame(&pad, 8, 2.5f, 2);
    direction_pad_update(&pad, false, 8, 2.5f);
    frame(&pad, 8, 2.5f, 1);
    assert(pad.active == PAD_NONE && pad.stable == 1);
    frame(&pad, NAN, 2.5f, 1);
    assert(pad.candidate == PAD_NONE);

    const pad_map_t measured = {4.9f,2.05f,2.8f,1.45f};
    for (unsigned i=0;i<PAD_CONFIRM_FRAMES;++i)
        direction_pad_update_mapped(&pad,&measured,true,3.2f,1.52f);
    assert(pad.active==PAD_LEFT);
    direction_pad_update_mapped(&pad,&measured,true,4.9f,2.05f);
    assert(pad.active==PAD_NONE);
    for (unsigned i=0;i<PAD_CONFIRM_FRAMES;++i)
        direction_pad_update_mapped(&pad,&measured,true,5.12f,2.8f);
    assert(pad.active==PAD_DOWN);

    const float positions[][2] = {{4.5f,.4f},{4.5f,4.6f},{1,2.5f},{8,2.5f}};
    const uint8_t usages[] = {0x52,0x51,0x50,0x4f};
    configGesture(NULL);
    setGestureContext(TRACKING_ENABLE);
    resetGesture();
    forceTrackingCalibration();
    tracking_spot(&pad, -50, -50, 20);
    for (unsigned i = 0; i < 4; ++i) {
        tracking_spot(&pad, positions[i][0], positions[i][1], 90);
        assert(pad.active == (pad_direction_t)(PAD_UP+i));
        assert(direction_pad_usage(pad.active) == usages[i]);
        uint8_t wire[VW_SIZE], report[8];
        vw_frame out = {VW_STATE, direction_pad_usage(pad.active), 0, (uint16_t)i, VW_LEASE_MS};
        vw_frame in = {0};
        vw_parser parser = {0};
        vw_receiver receiver = {0};
        vw_encode(wire, &out);
        for (unsigned j = 0; j < sizeof(wire); ++j) assert(vw_feed(&parser, wire[j], &in) == (j == VW_SIZE-1));
        vw_receive(&receiver, &in, 0);
        vw_keyboard_report(report, receiver.desired);
        assert(report[2] == usages[i]);
        vw_expire(&receiver, VW_LEASE_MS);
        assert(receiver.desired == 0);
        tracking_spot(&pad, 4.5f, 2.5f, 45);
        assert(pad.active == PAD_NONE);
        tracking_spot(&pad, -50, -50, 45);
        assert(pad.active == PAD_NONE);
    }
    puts("PASS: four synthetic IR positions through ADI tracking, direction and HID; center, removal, diagonals, hysteresis, lost-frame reset and lease.");
}
