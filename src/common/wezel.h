#ifndef WEZEL_H
#define WEZEL_H

#include <signal.h>
#include "config.h"
#include "dane.h"
#include "pakiet.h"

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
    int        we[MAX_L];   // id linii, ktore do niego wchodza
    int        n_we;
    int        wy[MAX_L];   // id linii, ktore z niego wychodza
    int        n_wy;
} kontekst_t;

// ustawia sie na 1, jak przyjdzie SIGTERM
extern volatile sig_atomic_t g_koniec;

// czyta argumenty, wczytuje config, otwiera log, podlacza pamiec i semafory, ustawia SIGTERM
int wezel_start(int argc, char **argv, kontekst_t *k);

// czeka (bez aktywnego czekania) az przyjdzie SIGTERM
void wezel_czekaj_na_koniec(void);

// otwiera FIFO linii o danym id (flagi np. O_WRONLY | O_NONBLOCK), zwraca fd albo -1
int wezel_otworz_linie(const kontekst_t *k, int linia, int flagi);

// aktualny czas w ms
long czas_ms(void);

// wysyla pakiet na jedno z n wyjsc po kolei (round-robin), pomija pelne FIFO
// zwraca 0 jak wyslano, -1 jak wszystkie wyjscia pelne (pakiet sie gubi)
int wezel_wyslij(const int *fd, int n, int *nastepny, const pakiet_t *p);

// odlacza pamiec i zamyka log
void wezel_stop(kontekst_t *k);

#endif
