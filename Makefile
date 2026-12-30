# Makefile
# kazdy plik src/<nazwa>.c robi osobny program bin/<nazwa>
# kod z src/common/*.c jest dolaczany do kazdego programu

CC      := gcc
CFLAGS  := -std=gnu11 -Wall -Wextra -pthread -g -O0 -Isrc/common
LDFLAGS := -pthread

PROGS_SRC := $(wildcard src/*.c)
PROGS     := $(patsubst src/%.c,bin/%,$(PROGS_SRC))
COMMON_SRC := $(wildcard src/common/*.c)
COMMON_OBJ := $(patsubst src/common/%.c,build/common_%.o,$(COMMON_SRC))

# male programy testowe z experiments/*.c
EXP_SRC := $(wildcard experiments/*.c)
EXP     := $(patsubst experiments/%.c,bin/exp_%,$(EXP_SRC))

.PHONY: all clean clean-ipc check-ipc test

# domyslny cel to all (bez tego pierwszy cel w pliku, ktory moze byc inny)
.DEFAULT_GOAL := all

# uruchamia testy
test: all
	@bash tests/test0_smoke.sh
	@bash tests/test_sygnaly.sh
	@bash tests/test_lokalizacja.sh
	@bash tests/test1_awaria.sh
	@bash tests/test2_blackout.sh
	@bash tests/test3_biling.sh
	@bash tests/test4_lampy.sh
	@bash tests/test5_loto.sh

all: $(PROGS) $(EXP)

bin/%: src/%.c $(COMMON_OBJ) | bin
	$(CC) $(CFLAGS) $< $(COMMON_OBJ) -o $@ $(LDFLAGS)

bin/exp_%: experiments/%.c $(COMMON_OBJ) | bin
	$(CC) $(CFLAGS) $< $(COMMON_OBJ) -o $@ $(LDFLAGS)

build/common_%.o: src/common/%.c $(wildcard src/common/*.h) | build
	$(CC) $(CFLAGS) -c $< -o $@

bin build logs:
	mkdir -p $@

clean:
	rm -rf bin build logs

# usuwa zasoby IPC, ktore zostaly po crashu
clean-ipc:
	@bash scripts/clean_ipc.sh

# sprawdza czy po uruchomieniu nic nie zostalo
check-ipc:
	@bash scripts/check_ipc.sh
