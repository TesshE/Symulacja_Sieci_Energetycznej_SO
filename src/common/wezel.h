#ifndef WEZEL_H
#define WEZEL_H

#include <signal.h>
#include "config.h"
#include "dane.h"
#include "pakiet.h"
#include "komunikaty.h"

// wspolne rzeczy dla wszystkich programow-wezlow (elektrownia, stacja, odbiorca...)
// kazdy z nich jest uruchamiany tak: ./bin/<program> <katalog> <id> <plik.conf>

typedef struct {
    int        id;
    int        typ;
    char       nazwa[32];
    int        param;
    int        p_awarii;
    unsigned   seed;          // dla rand_r, kazdy proces ma swoj
    int        ostatni_stan;  // zeby logowac tylko zmiany stanu
    int        kol_zgl;       // id kolejki zgloszen
    char       katalog[64];
    shm_t     *shm;
    int        semid;
    siec_cfg_t siec;     // cala siec, zeby wezel wiedzial jakie ma linie
    int        we[MAX_L];   // id linii, ktore do niego wchodza
    int        n_we;
    int        wy[MAX_L];   // id linii, ktore z niego wychodza
    int        n_wy;
    long       zablokowane_loto; // ile prob wyslania wstrzymala blokada LOTO
} kontekst_t;

// ustawia sie na 1, jak przyjdzie SIGTERM
extern volatile sig_atomic_t g_koniec;

// ustawia sie na 1, jak przyjdzie SIGUSR1 (zdalny odczyt licznika)
extern volatile sig_atomic_t g_odczyt;

// czyta argumenty, wczytuje config, otwiera log, podlacza pamiec i semafory, ustawia SIGTERM
int wezel_start(int argc, char **argv, kontekst_t *k);

// czeka (bez aktywnego czekania) az przyjdzie SIGTERM
void wezel_czekaj_na_koniec(void);

// otwiera FIFO linii o danym id (flagi np. O_WRONLY | O_NONBLOCK), zwraca fd albo -1
int wezel_otworz_linie(const kontekst_t *k, int linia, int flagi);

// aktualny czas w ms
long czas_ms(void);

// wysyla pakiet na jedno z wyjsc wezla po kolei (round-robin)
// szanuje semafor LOTO danej linii oraz flage zamknieta w shm, pomija pelne FIFO
// zwraca 0 jak wyslano, -1 jak nigdzie sie nie udalo (pakiet sie gubi)
int wezel_wyslij(kontekst_t *k, const int *fd, int *nastepny, const pakiet_t *p);

// odlacza pamiec i zamyka log
void wezel_stop(kontekst_t *k);

// wywolywac raz na tick. Z prawdopodobienstwem p_awarii wezel sie psuje,
// loguje zmiany stanu. Zwraca 1 jak wezel dziala, 0 jak jest w awarii albo naprawie
int wezel_tick_awarii(kontekst_t *k);

// wysyla do dyspozytora zgloszenie (ZGL_BRAK albo ZGL_POWROT) o tym wezle
void wezel_zglos(kontekst_t *k, int typ);

#endif
