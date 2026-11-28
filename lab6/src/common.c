#include "common.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>

uint64_t read_number(const char *text) {
    char *end;
    errno = 0;
    unsigned long long value = strtoull(text, &end, 10);
    if (text[0] < '0' || text[0] > '9' || *end != '\0' || errno == ERANGE) {
        fprintf(stderr, "Invalid number: %s\n", text);
        exit(1);
    }
    return value;
}

uint64_t multiply_mod(uint64_t a, uint64_t b, uint64_t mod) {
    return (unsigned __int128)a * b % mod;
}

struct Range split_range(struct Range range, size_t index, size_t count) {
    struct Range empty = {1, 0};
    if (range.first > range.last) return empty;

    uint64_t length = range.last - range.first + 1;
    uint64_t each = length / count;
    uint64_t extra = length % count;
    uint64_t size = each + (index < extra);
    if (size == 0) return empty;

    uint64_t first = range.first + index * each;
    if (index < extra)
        first += index;
    else
        first += extra;

    struct Range part = {first, first + (size - 1)};
    return part;
}

int send_all(int fd, const void *data, size_t size) {
    const char *bytes = data;
    while (size > 0) {
        ssize_t n = send(fd, bytes, size, MSG_NOSIGNAL);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return -1;
        bytes += n;
        size -= n;
    }
    return 0;
}

int receive_all(int fd, void *data, size_t size) {
    char *bytes = data;
    while (size > 0) {
        ssize_t n = recv(fd, bytes, size, 0);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return -1;
        bytes += n;
        size -= n;
    }
    return 0;
}
