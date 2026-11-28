#include "common.h"
#include <arpa/inet.h>
#include <getopt.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct Server {
    struct sockaddr_in address;
    struct Range range;
    uint64_t mod;
    uint64_t result;
    pthread_t thread;
};

static void *ask_server(void *data) {
    struct Server *server = data;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0 || connect(fd, (struct sockaddr *)&server->address, sizeof(server->address)) < 0) {
        perror("Connection to server");
        exit(1);
    }

    uint64_t request[] = {server->range.first, server->range.last, server->mod};
    if (send_all(fd, request, sizeof(request)) < 0 ||
        receive_all(fd, &server->result, sizeof(server->result)) < 0) {
        fprintf(stderr, "Could not exchange data with server\n");
        exit(1);
    }
    close(fd);
    return NULL;
}

int main(int argc, char **argv) {
    uint64_t k = 0, mod = 0;
    int have_k = 0;
    const char *path = NULL;
    struct option options[] = {
        {"k", required_argument, NULL, 'k'},
        {"mod", required_argument, NULL, 'm'},
        {"servers", required_argument, NULL, 's'},
        {0, 0, 0, 0}
    };
    int opt;
    while ((opt = getopt_long(argc, argv, "", options, NULL)) != -1) {
        switch (opt) {
            case 'k': k = read_number(optarg); have_k = 1; break;
            case 'm': mod = read_number(optarg); break;
            case 's': path = optarg; break;
            default: return 1;
        }
    }
    if (!have_k || mod == 0 || !path || optind != argc) {
        fprintf(stderr, "Usage: %s --k N --mod M --servers FILE\n", argv[0]);
        return 1;
    }

    FILE *file = fopen(path, "r");
    if (!file) {
        perror(path);
        return 1;
    }
    size_t count = 0;
    struct Server *servers = NULL;
    char line[128];
    while (fgets(line, sizeof(line), file)) {
        char ip[16], port_text[6], extra;
        struct sockaddr_in address = {0};
        if (line[strspn(line, " \t\r\n")] == '\0') continue;
        if (sscanf(line, " %15[^:]:%5[0-9] %c", ip, port_text, &extra) != 2 ||
            inet_pton(AF_INET, ip, &address.sin_addr) != 1) {
            fprintf(stderr, "Expected IPv4:port in %s\n", path);
            return 1;
        }
        uint64_t port = read_number(port_text);
        if (port == 0 || port > 65535) {
            fprintf(stderr, "Invalid port: %s\n", port_text);
            return 1;
        }
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        struct Server *list = realloc(servers, (count + 1) * sizeof(*list));
        if (!list) {
            perror("realloc");
            return 1;
        }
        servers = list;
        servers[count].address = address;
        count++;
    }
    if (ferror(file) || count == 0) {
        fprintf(stderr, "Could not read servers from %s\n", path);
        return 1;
    }
    fclose(file);

    struct Range whole = {1, k};
    for (size_t i = 0; i < count; i++) {
        servers[i].range = split_range(whole, i, count);
        servers[i].mod = mod;
        if (pthread_create(&servers[i].thread, NULL, ask_server, &servers[i]) != 0) {
            fprintf(stderr, "Could not start client thread\n");
            return 1;
        }
    }
    uint64_t answer = 1 % mod;
    for (size_t i = 0; i < count; i++) {
        if (pthread_join(servers[i].thread, NULL) != 0) {
            fprintf(stderr, "Could not join client thread\n");
            return 1;
        }
        answer = multiply_mod(answer, servers[i].result, mod);
    }
    printf("answer: %" PRIu64 "\n", answer);
    free(servers);
    return 0;
}
