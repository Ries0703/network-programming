#include "network_utils.h"
#include <sys/socket.h>
#include <unistd.h>

bool sendAll(int fd, const void *data, size_t length) {
  const uint8_t *ptr = static_cast<const uint8_t *>(data);
  size_t remaining = length;

  while (remaining > 0) {
    ssize_t sent = send(fd, ptr, remaining, 0);
    if (sent <= 0)
      return false;

    ptr += sent;
    remaining -= sent;
  }
  return true;
}

bool recvAll(int fd, void *buffer, size_t length) {
  uint8_t *ptr = static_cast<uint8_t *>(buffer);
  size_t remaining = length;

  while (remaining > 0) {
    ssize_t received = recv(fd, ptr, remaining, 0);
    if (received <= 0)
      return false; // 0=Closed, -1=Error

    ptr += received;
    remaining -= received;
  }
  return true;
}

bool sendPacket(int fd, uint16_t type, const void *payload,
                uint16_t payloadSize) {
  PacketHeader header;
  header.type = type;
  header.data_len = payloadSize;

  if (!sendAll(fd, &header, sizeof(PacketHeader))) {
    return false;
  }

  if (payloadSize > 0 && payload != nullptr) {
    if (!sendAll(fd, payload, payloadSize)) {
      return false;
    }
  }

  return true;
}
