#include "common.h"

#include <arpa/inet.h>
#include <errno.h>
#include <getopt.h>
#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int Calculate(struct Task *task, size_t count) {
  pthread_t threads[MAX_WORKERS];
  struct Task parts[MAX_WORKERS];
  size_t started = 0;
  for (; started < count; started++) {
    SplitTask(task, started, count, &parts[started]);
    int error = pthread_create(&threads[started], NULL, CalculatePart, &parts[started]);
    if (error) {
      fprintf(stderr, "pthread_create: %s\n", strerror(error));
      break;
    }
  }
  task->result = 1 % task->mod;
  for (size_t i = 0; i < started; i++) {
    int error = pthread_join(threads[i], NULL);
    if (error) {
      fprintf(stderr, "pthread_join: %s\n", strerror(error));
      exit(EXIT_FAILURE);
    }
    task->result = MultModulo(task->result, parts[i].result, task->mod);
  }
  return started == count ? 0 : -1;
}

static void HandleClient(int client_fd, size_t count) {
  struct Task task;
  if (SetTimeout(client_fd) == -1 ||
      ReceiveNumber(client_fd, &task.begin) == -1 ||
      ReceiveNumber(client_fd, &task.end) == -1 ||
      ReceiveNumber(client_fd, &task.mod) == -1 ||
      !task.begin || !task.mod) {
    fprintf(stderr, "Invalid or incomplete request\n");
    return;
  }
  printf("Receive: %" PRIu64 " %" PRIu64 " %" PRIu64 "\n", task.begin, task.end, task.mod);
  if (Calculate(&task, count) == -1 || SendNumber(client_fd, task.result) == -1) {
    fprintf(stderr, "Calculation or send failed\n");
    return;
  }
  printf("Total: %" PRIu64 "\n", task.result);
}

int main(int argc, char **argv) {
  uint64_t port = 0, count = 0;
  struct option options[] = {
      {"port", required_argument, NULL, 'p'},
      {"tnum", required_argument, NULL, 't'},
      {NULL, 0, NULL, 0}};
  int option;
  while ((option = getopt_long(argc, argv, "", options, NULL)) != -1) {
    if (option == 'p') {
      if (!ParseNumber(optarg, &port) || !port || port > 65535) return 1;
    } else if (option == 't') {
      if (!ParseNumber(optarg, &count) || !count || count > MAX_WORKERS) return 1;
    } else {
      return 1;
    }
  }
  if (!port || !count || optind != argc) {
    fprintf(stderr, "Usage: %s --port N --tnum N\n", argv[0]);
    return 1;
  }
  setvbuf(stdout, NULL, _IOLBF, 0);
  int server_fd = socket(AF_INET, SOCK_STREAM, 0);
  if (server_fd == -1) { perror("socket"); return 1; }
  int reuse = 1;
  struct sockaddr_in address = {0};
  address.sin_family = AF_INET;
  address.sin_port = htons((uint16_t)port);
  address.sin_addr.s_addr = htonl(INADDR_ANY);
  if (setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) == -1 ||
      bind(server_fd, (struct sockaddr *)&address, sizeof(address)) == -1 ||
      listen(server_fd, 16) == -1) {
    perror("server setup");
    close(server_fd);
    return 1;
  }
  printf("Server listening at %" PRIu64 "\n", port);
  while (1) {
    int client_fd = accept(server_fd, NULL, NULL);
    if (client_fd == -1) {
      if (errno == EINTR) continue;
      perror("accept");
      close(server_fd);
      return 1;
    }
    HandleClient(client_fd, (size_t)count);
    close(client_fd);
  }
}
