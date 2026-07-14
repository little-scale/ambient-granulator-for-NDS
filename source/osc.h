#ifndef OSC_H
#define OSC_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define OSC_ADDRESS_CAPACITY 64

typedef enum {
    OSC_ARGUMENT_NONE,
    OSC_ARGUMENT_INT,
    OSC_ARGUMENT_FLOAT,
    OSC_ARGUMENT_BOOL,
} OscArgumentType;

typedef struct {
    char address[OSC_ADDRESS_CAPACITY];
    OscArgumentType argument_type;
    int32_t int_value;
    float float_value;
    bool bool_value;
} OscMessage;

typedef void (*OscMessageCallback)(const OscMessage *message, void *context);

// Dispatches a message or all messages in an OSC bundle. Returns the number of
// messages dispatched, or -1 if the packet is malformed.
int osc_dispatch_packet(const void *packet, size_t length,
                        OscMessageCallback callback, void *context);

#endif
