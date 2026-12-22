CC_LINUX  ?= gcc
ZIG       ?= zig
CC_WIN    ?= $(ZIG) cc -target x86_64-windows-gnu

CFLAGS    := -O2 -std=c11 -Wall -Wextra -Wno-unused-function
CORE_SRCS := src/pochy_core.c src/pochy_mascot.c

DIST_DIR  := dist
BIN_LINUX := $(DIST_DIR)/pochy-linux-x86_64
BIN_WIN   := $(DIST_DIR)/pochy-windows-x86_64.exe

.PHONY: all linux windows clean

all: linux windows

$(DIST_DIR):
	mkdir -p $(DIST_DIR)

linux: $(BIN_LINUX)

$(BIN_LINUX): $(CORE_SRCS) src/platform_linux.c src/pochy_core.h src/x11_min.h | $(DIST_DIR)
	$(CC_LINUX) $(CFLAGS) $(CORE_SRCS) src/platform_linux.c -o $@ -lm -ldl
	strip $@ || true

windows: $(BIN_WIN)

$(BIN_WIN): $(CORE_SRCS) src/platform_win32.c src/pochy_core.h | $(DIST_DIR)
	$(CC_WIN) $(CFLAGS) -municode -Wl,--subsystem,windows $(CORE_SRCS) src/platform_win32.c -o $@ \
		-luser32 -lgdi32 -lcomdlg32 -lshell32 -lole32 -lm -s

clean:
	rm -rf $(DIST_DIR)
