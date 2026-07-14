#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "osc.h"

typedef struct {
    int count;
    OscMessage last;
} Capture;

static void capture_message(const OscMessage *message, void *context)
{
    Capture *capture = context;
    capture->count++;
    capture->last = *message;
}

int main(void)
{
    static const uint8_t integer_message[] = {
        '/', 'g', 'r', 'a', 'i', 'n', '/', 'p', 'i', 't', 'c', 'h', 0, 0, 0, 0,
        ',', 'i', 0, 0,
        0xff, 0xff, 0xff, 0xf4,
    };
    static const uint8_t float_message[] = {
        '/', 'r', 'e', 'v', 'e', 'r', 'b', '/', 'w', 'e', 't', 0,
        ',', 'f', 0, 0,
        0x42, 0x48, 0x00, 0x00,
    };
    static const uint8_t trigger_message[] = {
        '/', 'g', 'r', 'a', 'i', 'n', '/', 't', 'r', 'i', 'g', 'g', 'e', 'r', 0, 0,
        ',', 0, 0, 0,
    };
    uint8_t bundle[64] = {
        '#', 'b', 'u', 'n', 'd', 'l', 'e', 0,
        0, 0, 0, 0, 0, 0, 0, 1,
    };
    Capture capture = { 0 };

    assert(osc_dispatch_packet(integer_message, sizeof(integer_message),
                               capture_message, &capture) == 1);
    assert(strcmp(capture.last.address, "/grain/pitch") == 0);
    assert(capture.last.argument_type == OSC_ARGUMENT_INT);
    assert(capture.last.int_value == -12);

    assert(osc_dispatch_packet(float_message, sizeof(float_message),
                               capture_message, &capture) == 1);
    assert(strcmp(capture.last.address, "/reverb/wet") == 0);
    assert(capture.last.argument_type == OSC_ARGUMENT_FLOAT);
    assert(capture.last.float_value == 50.0f);

    size_t offset = 16;
    bundle[offset + 3] = sizeof(trigger_message);
    offset += 4;
    memcpy(bundle + offset, trigger_message, sizeof(trigger_message));
    assert(osc_dispatch_packet(bundle, offset + sizeof(trigger_message),
                               capture_message, &capture) == 1);
    assert(strcmp(capture.last.address, "/grain/trigger") == 0);
    assert(capture.last.argument_type == OSC_ARGUMENT_NONE);

    assert(osc_dispatch_packet(integer_message, 8,
                               capture_message, &capture) == -1);
    assert(capture.count == 3);
    puts("OSC messages and bundles passed");
    return 0;
}
