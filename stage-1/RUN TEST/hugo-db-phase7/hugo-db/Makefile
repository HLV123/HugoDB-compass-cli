# HUGO DB Makefile
# Linux/macOS:        make test
# Windows MinGW:      mingw32-make test
#
# Targets:
#   test1   — Phase 1 (foundation: page manager + CRC)
#   test2   — Phase 2 (B-tree property-based, ~16k ops)
#   stress2 — Phase 2 stress (1 triệu ops)
#   test    — chạy tất cả

CC      = gcc
CFLAGS  = -Wall -Wextra -O2 -std=c11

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

CORE_SRC  = src/core/checksum.c $(IO_SRC) src/core/page.c
BTREE_SRC = src/core/btree.c
DBTREE_SRC = src/core/dbtree.c
BP_SRC = src/core/buffer_pool.c
WAL_SRC = src/core/wal.c
LM_SRC = src/core/lock_manager.c
QUERY_SRC = src/query/tokenizer.c src/query/parser.c
EXEC_SRC = src/query/executor.c src/core/collection.c

test_phase1$(EXE): tests/test_phase1.c $(CORE_SRC)
	$(CC) $(CFLAGS) $^ -o $@

test_phase2$(EXE): tests/test_phase2.c $(BTREE_SRC)
	$(CC) $(CFLAGS) $^ -o $@

test_phase2_stress$(EXE): tests/test_phase2_stress.c $(BTREE_SRC)
	$(CC) $(CFLAGS) $^ -o $@

test_phase2b$(EXE): tests/test_phase2b.c $(CORE_SRC) $(BTREE_SRC) $(DBTREE_SRC)
	$(CC) $(CFLAGS) $^ -o $@

test_phase3$(EXE): tests/test_phase3.c $(CORE_SRC) $(BP_SRC)
	$(CC) $(CFLAGS) $^ -o $@

test_phase4$(EXE): tests/test_phase4.c $(CORE_SRC) $(WAL_SRC)
	$(CC) $(CFLAGS) $^ -o $@

test_phase4_crash$(EXE): tests/test_phase4_crash.c $(CORE_SRC) $(WAL_SRC)
	$(CC) $(CFLAGS) $^ -o $@

test_phase5$(EXE): tests/test_phase5.c $(LM_SRC)
	$(CC) $(CFLAGS) $^ -o $@

test_phase6$(EXE): tests/test_phase6.c $(QUERY_SRC)
	$(CC) $(CFLAGS) -I src/query $^ -o $@

test_phase7$(EXE): tests/test_phase7.c $(QUERY_SRC) $(EXEC_SRC)
	$(CC) $(CFLAGS) -I src/query -I src/core $^ -o $@

hugo$(EXE): src/cli/main.c $(QUERY_SRC) $(EXEC_SRC)
	$(CC) $(CFLAGS) -I src/query -I src/core $^ -o $@

test1: test_phase1$(EXE)
	./test_phase1$(EXE)

test2: test_phase2$(EXE)
	./test_phase2$(EXE)

stress2: test_phase2_stress$(EXE)
	./test_phase2_stress$(EXE) 1000000 7

test2b: test_phase2b$(EXE)
	./test_phase2b$(EXE)

test3: test_phase3$(EXE)
	./test_phase3$(EXE)

test4: test_phase4$(EXE)
	./test_phase4$(EXE)

crash4: test_phase4_crash$(EXE)
	./test_phase4_crash$(EXE) 200 50

test5: test_phase5$(EXE)
	./test_phase5$(EXE)

test6: test_phase6$(EXE)
	./test_phase6$(EXE)

test7: test_phase7$(EXE)
	./test_phase7$(EXE)

cli: hugo$(EXE)
	@echo "Built hugo$(EXE). Run: ./hugo$(EXE)"

test: test1 test2 stress2 test2b test3 test4 crash4 test5 test6 test7

clean:
	$(RM) test_phase1$(EXE) test_phase2$(EXE) test_phase2_stress$(EXE) test_phase2b$(EXE) test_phase3$(EXE) test_phase4$(EXE) test_phase4_crash$(EXE) test_phase5$(EXE) test_phase6$(EXE) test_phase7$(EXE) hugo$(EXE) *.o *.hugo *.hugolog

.PHONY: test test1 test2 stress2 test2b test3 test4 crash4 test5 test6 test7 cli clean
