#include "osc.h"

#include <string.h>

#define OSC_BUNDLE_HEADER_SIZE 16
#define OSC_MAX_BUNDLE_DEPTH 4

static uint32_t read_u32_be(const uint8_t *data)
{
    return ((uint32_t)data[0] << 24)
         | ((uint32_t)data[1] << 16)
         | ((uint32_t)data[2] << 8)
         | (uint32_t)data[3];
}

static bool read_padded_string(const uint8_t *packet, size_t length,
                               size_t *offset, char *destination,
                               size_t capacity)
{
    size_t start = *offset;
    size_t end = start;

    while (end < length && packet[end] != 0)
        end++;
    if (end >= length || end - start + 1 > capacity)
        return false;

    memcpy(destination, packet + start, end - start);
    destination[end - start] = '\0';

    size_t padded = (end + 4) & ~(size_t)3;
    if (padded > length)
        return false;
    *offset = padded;
    return true;
}

static int dispatch_message(const uint8_t *packet, size_t length,
                            OscMessageCallback callback, void *context)
{
    OscMessage message;
    char type_tags[32];
    size_t offset = 0;

    memset(&message, 0, sizeof(message));
    if (!read_padded_string(packet, length, &offset, message.address,
                            sizeof(message.address)))
        return -1;
    if (message.address[0] != '/')
        return -1;

    if (!read_padded_string(packet, length, &offset, type_tags,
                            sizeof(type_tags)))
        return -1;
    if (type_tags[0] != ',')
        return -1;

    message.argument_type = OSC_ARGUMENT_NONE;
    if (type_tags[1] == 'i') {
        if (offset + 4 > length)
            return -1;
        message.argument_type = OSC_ARGUMENT_INT;
        message.int_value = (int32_t)read_u32_be(packet + offset);
    } else if (type_tags[1] == 'f') {
        if (offset + 4 > length)
            return -1;
        uint32_t bits = read_u32_be(packet + offset);
        if ((bits & 0x7f800000) == 0x7f800000)
            return -1;
        message.argument_type = OSC_ARGUMENT_FLOAT;
        memcpy(&message.float_value, &bits, sizeof(bits));
    } else if (type_tags[1] == 'T' || type_tags[1] == 'F') {
        message.argument_type = OSC_ARGUMENT_BOOL;
        message.bool_value = type_tags[1] == 'T';
    } else if (type_tags[1] != '\0') {
        return -1;
    }

    if (callback != NULL)
        callback(&message, context);
    return 1;
}

static int dispatch_packet_depth(const uint8_t *packet, size_t length,
                                 OscMessageCallback callback, void *context,
                                 int depth)
{
    static const uint8_t bundle_header[8] = {
        '#', 'b', 'u', 'n', 'd', 'l', 'e', 0
    };

    if (length >= sizeof(bundle_header)
            && memcmp(packet, bundle_header, sizeof(bundle_header)) == 0) {
        if (length < OSC_BUNDLE_HEADER_SIZE || depth >= OSC_MAX_BUNDLE_DEPTH)
            return -1;

        size_t offset = OSC_BUNDLE_HEADER_SIZE;
        int total = 0;
        while (offset < length) {
            if (offset + 4 > length)
                return -1;
            uint32_t element_length = read_u32_be(packet + offset);
            offset += 4;
            if (element_length == 0 || element_length > length - offset)
                return -1;
            int count = dispatch_packet_depth(packet + offset, element_length,
                                              callback, context, depth + 1);
            if (count < 0)
                return -1;
            total += count;
            offset += element_length;
        }
        return total;
    }

    return dispatch_message(packet, length, callback, context);
}

int osc_dispatch_packet(const void *packet, size_t length,
                        OscMessageCallback callback, void *context)
{
    if (packet == NULL || length == 0)
        return -1;
    return dispatch_packet_depth(packet, length, callback, context, 0);
}
