#ifndef COMMON_H
#define COMMON_H

#include <stddef.h>
#include <stdint.h>

#define MAX_WORKERS 256

struct Task {
  uint64_t begin;
  uint64_t end;
  uint64_t mod;
  uint64_t result;
};

int ParseNumber(const char *text, uint64_t *value);
uint64_t MultModulo(uint64_t a, uint64_t b, uint64_t mod);
void SplitTask(const struct Task *whole, size_t index, size_t count,
               struct Task *part);
void *CalculatePart(void *data);
int SetTimeout(int socket_fd);
int SendNumber(int socket_fd, uint64_t value);
int ReceiveNumber(int socket_fd, uint64_t *value);

#endif
