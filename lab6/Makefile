CC = gcc
AR = ar
CFLAGS = -O2 -g -std=c11 -Wall -Wextra -Werror -pthread
BUILD = build

.PHONY: all test clean
all: $(BUILD)/client $(BUILD)/server

$(BUILD):
	mkdir -p $@

$(BUILD)/common.o: src/common.c src/common.h | $(BUILD)
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

$(BUILD)/libcommon.a: $(BUILD)/common.o
	$(AR) rcs $@ $<

$(BUILD)/client: src/client.c src/common.h $(BUILD)/libcommon.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) src/client.c -L$(BUILD) -lcommon $(LDLIBS) -o $@

$(BUILD)/server: src/server.c src/common.h $(BUILD)/libcommon.a
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) src/server.c -L$(BUILD) -lcommon $(LDLIBS) -o $@

test: all
	python3 tests/test_lab6.py

clean:
	rm -rf $(BUILD)
