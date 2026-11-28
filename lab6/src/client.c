#include "common.h"

#include <arpa/inet.h>
#include <getopt.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct ServerTask {
  struct sockaddr_in address;
  struct Task task;
  int error;
};

static int ReadServers(const char *path, struct ServerTask *servers) {
  FILE *file = fopen(path, "r");
  if (!file) { perror("servers file"); return -1; }
  char line[128];
  int count = 0;
  while (fgets(line, sizeof(line), file)) {
    if (line[strspn(line, " \t\r\n")] == '\0') continue;
    char ip[16], port_text[6], extra;
    uint64_t port;
    if (count == MAX_WORKERS ||
        sscanf(line, "%15[^:]:%5[0-9] %c", ip, port_text, &extra) != 2 ||
        !ParseNumber(port_text, &port) || !port || port > 65535) {
      fprintf(stderr, "Invalid server line: %s", line);
      fclose(file);
      return -1;
    }
    servers[count].address.sin_family = AF_INET;
    servers[count].address.sin_port = htons((uint16_t)port);
    if (inet_pton(AF_INET, ip, &servers[count].address.sin_addr) != 1) {
      fprintf(stderr, "Invalid IPv4 address: %s\n", ip);
      fclose(file);
      return -1;
    }
    count++;
  }
  int failed = ferror(file);
  fclose(file);
  if (failed || !count) {
    fprintf(stderr, "Cannot read a nonempty server list\n");
    return -1;
  }
  return count;
}

static void *RequestServer(void *data) {
  struct ServerTask *server = data;
  server->error = 1;
  int socket_fd = socket(AF_INET, SOCK_STREAM, 0);
  if (socket_fd == -1) return NULL;
  if (SetTimeout(socket_fd) == 0 &&
      connect(socket_fd, (struct sockaddr *)&server->address,
              sizeof(server->address)) == 0 &&
      SendNumber(socket_fd, server->task.begin) == 0 &&
      SendNumber(socket_fd, server->task.end) == 0 &&
      SendNumber(socket_fd, server->task.mod) == 0 &&
      ReceiveNumber(socket_fd, &server->task.result) == 0 &&
      server->task.result < server->task.mod) {
    server->error = 0;
  }
  close(socket_fd);
  return NULL;
}

int main(int argc, char **argv) {
  struct Task whole = {1, 0, 0, 0};
  int have_k = 0;
  const char *path = NULL;
  struct option options[] = {
      {"k", required_argument, NULL, 'k'},
      {"mod", required_argument, NULL, 'm'},
      {"servers", required_argument, NULL, 's'},
      {NULL, 0, NULL, 0}};
  int option;
  while ((option = getopt_long(argc, argv, "", options, NULL)) != -1) {
    if (option == 'k') {
      have_k = ParseNumber(optarg, &whole.end);
      if (!have_k) return 1;
    } else if (option == 'm') {
      if (!ParseNumber(optarg, &whole.mod) || !whole.mod) return 1;
    } else if (option == 's') {
      path = optarg;
    } else {
      return 1;
    }
  }
  if (!have_k || !whole.mod || !path || optind != argc) {
    fprintf(stderr, "Usage: %s --k N --mod N --servers FILE\n", argv[0]);
    return 1;
  }

  struct ServerTask servers[MAX_WORKERS] = {0};
  pthread_t threads[MAX_WORKERS];
  int count = ReadServers(path, servers);
  if (count == -1) return 1;
  int started = 0;
  for (; started < count; started++) {
    SplitTask(&whole, (size_t)started, (size_t)count, &servers[started].task);
    int error = pthread_create(&threads[started], NULL, RequestServer, &servers[started]);
    if (error) {
      fprintf(stderr, "pthread_create: %s\n", strerror(error));
      break;
    }
  }
  int failed = started != count;
  uint64_t answer = 1 % whole.mod;
  for (int i = 0; i < started; i++) {
    int error = pthread_join(threads[i], NULL);
    if (error) {
      fprintf(stderr, "pthread_join: %s\n", strerror(error));
      exit(EXIT_FAILURE);
    }
    if (servers[i].error) {
      fprintf(stderr, "Server %d: connection or response failed\n", i + 1);
      failed = 1;
    } else {
      answer = MultModulo(answer, servers[i].task.result, whole.mod);
    }
  }
  if (failed) return 1;
  printf("answer: %" PRIu64 "\n", answer);
  return 0;
}
