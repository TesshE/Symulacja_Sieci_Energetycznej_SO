# Makefile – Pogotowie Energetyczne
# Kazdy plik src/<nazwa>.c  ->  osobny program bin/<nazwa>
# Wspolny kod (src/common/*.c) jest linkowany do kazdego programu.

CC      := gcc
CFLAGS  := -std=gnu11 -Wall -Wextra -pthread -g -O0 -Isrc/common
LDFLAGS := -pthread

PROGS_SRC := $(wildcard src/*.c)
PROGS     := $(patsubst src/%.c,bin/%,$(PROGS_SRC))
COMMON_SRC := $(wildcard src/common/*.c)
COMMON_OBJ := $(patsubst src/common/%.c,build/common_%.o,$(COMMON_SRC))

# Male programy-eksperymenty (experiments/*.c) - kazdy samodzielny
EXP_SRC := $(wildcard experiments/*.c)
EXP     := $(patsubst experiments/%.c,bin/exp_%,$(EXP_SRC))

.PHONY: all clean clean-ipc check-ipc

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

# Usuwa pozostalosci IPC po ewentualnym crashu (tylko zasoby biezacego uzytkownika)
clean-ipc:
	@bash scripts/clean_ipc.sh

# Sprawdza, czy po przebiegu nic nie zostalo
check-ipc:
	@bash scripts/check_ipc.sh
