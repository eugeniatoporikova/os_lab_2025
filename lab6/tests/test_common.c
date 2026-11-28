#include "common.h"

#include <assert.h>
#include <limits.h>
#include <sys/socket.h>
#include <unistd.h>

int main(void) {
  uint64_t value;
  assert(ParseNumber("18446744073709551615", &value));
  assert(value == UINT64_MAX);
  const char *invalid[] = {"", "-1", "+1", " 1", "1x", "18446744073709551616"};
  for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); i++)
    assert(!ParseNumber(invalid[i], &value));
  assert(MultModulo(UINT64_MAX - 1, UINT64_MAX - 1, UINT64_MAX) == 1);
  struct Task whole = {UINT64_MAX - 2, UINT64_MAX, UINT64_MAX, 0};
  struct Task part;
  SplitTask(&whole, 1, 2, &part);
  assert(part.begin == UINT64_MAX && part.end == UINT64_MAX);
  CalculatePart(&part);
  assert(part.result == 0);
  whole = (struct Task){1, 3, 100, 0};
  SplitTask(&whole, 4, 5, &part);
  assert(part.begin > part.end);
  CalculatePart(&part);
  assert(part.result == 1);
  int sockets[2];
  assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sockets) == 0);
  assert(SendNumber(sockets[0], UINT64_MAX - 1) == 0);
  unsigned char bytes[8];
  assert(recv(sockets[1], bytes, 8, MSG_WAITALL) == 8);
  for (size_t i = 0; i < 7; i++) assert(bytes[i] == 255);
  assert(bytes[7] == 254);
  assert(SendNumber(sockets[1], UINT64_MAX) == 0);
  assert(ReceiveNumber(sockets[0], &value) == 0 && value == UINT64_MAX);
  close(sockets[1]);
  assert(ReceiveNumber(sockets[0], &value) == -1);
  assert(SendNumber(sockets[0], 1) == -1);
  close(sockets[0]);
  return 0;
}
