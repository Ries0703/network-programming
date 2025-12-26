#ifndef NETWORK_UTILS_H
#define NETWORK_UTILS_H

#include "protocol.h"
#include <cstddef>
#include <cstdint>

// Returns true if all bytes sent, false on error/close
bool sendAll(int fd, const void *data, size_t length);

// Returns true if all bytes received, false on error/close
bool recvAll(int fd, void *buffer, size_t length);

// Helper to send a full packet (Header + Payload)
// If payload is NULL, length should be 0
bool sendPacket(int fd, uint16_t type, const void *payload,
                uint16_t payloadSize);

#endif // NETWORK_UTILS_H
