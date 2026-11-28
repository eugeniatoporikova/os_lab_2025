CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -pthread

.PHONY: all clean
all: client server

client: client.c common.h libcommon.a
	$(CC) $(CFLAGS) client.c libcommon.a -o client

server: server.c common.h libcommon.a
	$(CC) $(CFLAGS) server.c libcommon.a -o server

libcommon.a: common.o
	$(AR) rcs $@ common.o

common.o: common.c common.h
	$(CC) $(CFLAGS) -c common.c

clean:
	$(RM) client server common.o libcommon.a
