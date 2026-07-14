#ifndef NETWORK_H
#define NETWORK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define NETWORK_OSC_PORT 9000

typedef enum {
    NETWORK_OFF,
    NETWORK_CONNECTING,
    NETWORK_READY,
    NETWORK_NO_ACCESS_POINT,
    NETWORK_SOCKET_ERROR,
} NetworkStatus;

typedef struct {
    NetworkStatus status;
    int socket_fd;
    char ip_address[16];
    uint32_t packets_received;
    uint32_t invalid_packets;
} NetworkState;

void network_initialize(NetworkState *state);
bool network_update(NetworkState *state);
void network_retry(NetworkState *state);
int network_receive(NetworkState *state, void *buffer, size_t capacity);

#endif
