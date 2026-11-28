#include "common.h"

#include <errno.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/time.h>

int ParseNumber(const char *text, uint64_t *value) {
  if (*text < '0' || *text > '9') return 0;
  char *end;
  errno = 0;
  unsigned long long number = strtoull(text, &end, 10);
  if (errno || *end || number > UINT64_MAX) return 0;
  *value = (uint64_t)number;
  return 1;
}

uint64_t MultModulo(uint64_t a, uint64_t b, uint64_t mod) {
  return (uint64_t)((__uint128_t)a * b % mod);
}

void SplitTask(const struct Task *whole, size_t index, size_t count,
               struct Task *part) {
  *part = (struct Task){1, 0, whole->mod, 1 % whole->mod};
  if (whole->begin > whole->end) return;
  uint64_t length = whole->end - whole->begin + 1;
  uint64_t base = length / count;
  uint64_t rest = length % count;
  uint64_t size = base + (index < rest);
  if (!size) return;
  part->begin = whole->begin + base * index + (index < rest ? index : rest);
  part->end = part->begin + size - 1;
}

void *CalculatePart(void *data) {
  struct Task *task = data;
  task->result = 1 % task->mod;
  for (uint64_t i = task->begin; i <= task->end; i++) {
    task->result = MultModulo(task->result, i, task->mod);
    if (task->result == 0 || i == task->end) break;
  }
  return NULL;
}

int SetTimeout(int socket_fd) {
  struct timeval timeout = {10, 0};
  if (setsockopt(socket_fd, SOL_SOCKET, SO_RCVTIMEO,
                 &timeout, sizeof(timeout)) == -1) return -1;
  return setsockopt(socket_fd, SOL_SOCKET, SO_SNDTIMEO,
                    &timeout, sizeof(timeout));
}

int SendNumber(int socket_fd, uint64_t value) {
  unsigned char bytes[8];
  for (size_t i = 0; i < 8; i++) {
    bytes[7 - i] = (unsigned char)(value & 255);
    value >>= 8;
  }
  size_t sent = 0;
  while (sent < sizeof(bytes)) {
    ssize_t count = send(socket_fd, bytes + sent, sizeof(bytes) - sent, MSG_NOSIGNAL);
    if (count == -1 && errno == EINTR) continue;
    if (count <= 0) return -1;
    sent += (size_t)count;
  }
  return 0;
}

int ReceiveNumber(int socket_fd, uint64_t *value) {
  unsigned char bytes[8];
  size_t received = 0;
  while (received < sizeof(bytes)) {
    ssize_t count = recv(socket_fd, bytes + received, sizeof(bytes) - received, 0);
    if (count == -1 && errno == EINTR) continue;
    if (count <= 0) return -1;
    received += (size_t)count;
  }
  *value = 0;
  for (size_t i = 0; i < 8; i++) *value = (*value << 8) | bytes[i];
  return 0;
}
