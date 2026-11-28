#include "common.h"
#include <arpa/inet.h>
#include <errno.h>
#include <getopt.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

struct Worker {
    struct Range range;
    uint64_t mod;
    uint64_t result;
    pthread_t thread;
};

static void *factorial_part(void *data) {
    struct Worker *worker = data;
    uint64_t product = 1 % worker->mod;
    for (uint64_t i = worker->range.first; i <= worker->range.last; i++) {
        product = multiply_mod(product, i, worker->mod);
        if (i == worker->range.last || product == 0) break;
    }
    worker->result = product;
    return NULL;
}

static void handle_client(int fd, struct Worker *workers, size_t count) {
    uint64_t request[3];
    while (receive_all(fd, request, sizeof(request)) == 0) {
        struct Range range = {request[0], request[1]};
        uint64_t mod = request[2];
        if (range.first == 0 || mod == 0) return;

        size_t started = 0;
        for (; started < count; started++) {
            workers[started].range = split_range(range, started, count);
            workers[started].mod = mod;
            if (pthread_create(&workers[started].thread, NULL, factorial_part, &workers[started]) != 0) {
                fprintf(stderr, "Could not start server thread\n");
                break;
            }
        }
        uint64_t result = 1 % mod;
        for (size_t i = 0; i < started; i++) {
            if (pthread_join(workers[i].thread, NULL) != 0) {
                fprintf(stderr, "Could not join server thread\n");
                exit(1);
            }
            result = multiply_mod(result, workers[i].result, mod);
        }
        if (started != count || send_all(fd, &result, sizeof(result)) < 0) return;
    }
}

int main(int argc, char **argv) {
    uint64_t port = 0, count = 0;
    struct option options[] = {
        {"port", required_argument, NULL, 'p'},
        {"tnum", required_argument, NULL, 't'},
        {0, 0, 0, 0}
    };
    int opt;
    while ((opt = getopt_long(argc, argv, "", options, NULL)) != -1) {
        switch (opt) {
            case 'p': port = read_number(optarg); break;
            case 't': count = read_number(optarg); break;
            default: return 1;
        }
    }
    if (port == 0 || port > 65535 || count == 0 || optind != argc) {
        fprintf(stderr, "Usage: %s --port PORT --tnum THREADS\n", argv[0]);
        return 1;
    }
    struct Worker *workers = calloc(count, sizeof(*workers));
    if (!workers) {
        perror("calloc");
        return 1;
    }
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("socket");
        return 1;
    }
    int reuse = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    struct sockaddr_in address = {0};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(fd, (struct sockaddr *)&address, sizeof(address)) < 0 || listen(fd, 16) < 0) {
        perror("Server setup");
        return 1;
    }
    printf("Server listening at %" PRIu64 "\n", port);
    while (1) {
        int client = accept(fd, NULL, NULL);
        if (client < 0) {
            if (errno == EINTR) continue;
            perror("accept");
            break;
        }
        handle_client(client, workers, count);
        close(client);
    }
    close(fd);
    free(workers);
    return 1;
}
