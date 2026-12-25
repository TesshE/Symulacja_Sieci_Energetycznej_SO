#ifndef WEZEL_H
#define WEZEL_H

#include <signal.h>
#include "config.h"
#include "dane.h"

// wspolne rzeczy dla wszystkich programow-wezlow (elektrownia, stacja, odbiorca...)
// kazdy z nich jest uruchamiany tak: ./bin/<program> <katalog> <id> <plik.conf>

typedef struct {
    int        id;
    int        typ;
    char       nazwa[32];
    int        param;
    char       katalog[64];
    shm_t     *shm;
    int        semid;
    siec_cfg_t siec;     // cala siec, zeby wezel wiedzial jakie ma linie
} kontekst_t;

// ustawia sie na 1, jak przyjdzie SIGTERM
extern volatile sig_atomic_t g_koniec;

// czyta argumenty, wczytuje config, otwiera log, podlacza pamiec i semafory, ustawia SIGTERM
int wezel_start(int argc, char **argv, kontekst_t *k);

// czeka (bez aktywnego czekania) az przyjdzie SIGTERM
void wezel_czekaj_na_koniec(void);

// odlacza pamiec i zamyka log
void wezel_stop(kontekst_t *k);

#endif
