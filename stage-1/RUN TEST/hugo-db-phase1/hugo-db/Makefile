# HUGO DB Makefile — Phase 1
# Chạy:  Windows MinGW:      mingw32-make test

CC      = gcc
CFLAGS  = -Wall -Wextra -O2 -std=c11

# detect môi trường
ifeq ($(OS),Windows_NT)
    IO_SRC = src/core/hugo_io_win.c
    EXE    = .exe
    RM     = del /Q
else
    IO_SRC = src/core/hugo_io_posix.c
    EXE    =
    RM     = rm -f
    CFLAGS += -D_POSIX_C_SOURCE=200809L
endif

CORE_SRC = src/core/checksum.c $(IO_SRC) src/core/page.c

# Phase 1 
test_phase1$(EXE): tests/test_phase1.c $(CORE_SRC)
	$(CC) $(CFLAGS) $^ -o $@

test: test_phase1$(EXE)
	./test_phase1$(EXE)

clean:
	$(RM) test_phase1$(EXE) *.o

.PHONY: test clean
