#ifndef COMMON_H
#define COMMON_H

#include <stddef.h>
#include <stdint.h>

struct Range {
    uint64_t first;
    uint64_t last;
};

uint64_t read_number(const char *text);
uint64_t multiply_mod(uint64_t a, uint64_t b, uint64_t mod);
struct Range split_range(struct Range range, size_t index, size_t count);
int send_all(int fd, const void *data, size_t size);
int receive_all(int fd, void *data, size_t size);

#endif
