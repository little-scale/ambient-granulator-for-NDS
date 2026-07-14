#include "network.h"

#include <arpa/inet.h>
#include <dswifi9.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>

static void close_udp_socket(NetworkState *state)
{
    if (state->socket_fd >= 0) {
        closesocket(state->socket_fd);
        state->socket_fd = -1;
    }
}

static bool open_udp_socket(NetworkState *state)
{
    int socket_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (socket_fd < 0)
        return false;

    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_len = sizeof(address);
    address.sin_family = AF_INET;
    address.sin_port = htons(NETWORK_OSC_PORT);
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(socket_fd, (const struct sockaddr *)&address,
             sizeof(address)) < 0) {
        closesocket(socket_fd);
        return false;
    }

    state->socket_fd = socket_fd;
    struct in_addr ip;
    ip.s_addr = Wifi_GetIP();
    snprintf(state->ip_address, sizeof(state->ip_address), "%s", inet_ntoa(ip));
    return true;
}

void network_initialize(NetworkState *state)
{
    memset(state, 0, sizeof(*state));
    state->socket_fd = -1;
    state->status = NETWORK_OFF;

    if (!Wifi_InitDefault(INIT_ONLY))
        return;

    Wifi_AutoConnect();
    state->status = NETWORK_CONNECTING;
}

bool network_update(NetworkState *state)
{
    NetworkStatus previous = state->status;

    if (state->status == NETWORK_CONNECTING) {
        int association = Wifi_AssocStatus();
        if (association == ASSOCSTATUS_ASSOCIATED) {
            state->status = open_udp_socket(state)
                ? NETWORK_READY : NETWORK_SOCKET_ERROR;
        } else if (association == ASSOCSTATUS_CANNOTCONNECT) {
            state->status = NETWORK_NO_ACCESS_POINT;
        }
    }

    return state->status != previous;
}

void network_retry(NetworkState *state)
{
    if (!Wifi_CheckInit()) {
        network_initialize(state);
        return;
    }

    close_udp_socket(state);
    state->ip_address[0] = '\0';
    Wifi_AutoConnect();
    state->status = NETWORK_CONNECTING;
}

int network_receive(NetworkState *state, void *buffer, size_t capacity)
{
    if (state->status != NETWORK_READY || state->socket_fd < 0)
        return 0;

    int received = recvfrom(state->socket_fd, buffer, capacity, MSG_DONTWAIT,
                            NULL, NULL);
    if (received <= 0)
        return 0;
    state->packets_received++;
    return received;
}
