#ifndef DANE_H
#define DANE_H

#include <sys/types.h>
#include "config.h"

#define MAX_M 8    // max monterow

enum { STAN_OK, STAN_AWARIA, STAN_NAPRAWA };

typedef struct {
    int   typ;
    int   stan;      // STAN_OK, STAN_AWARIA albo STAN_NAPRAWA
    pid_t pid;
} wezel_t;

typedef struct {
    int zrodlo;
    int cel;
    int zamknieta;   // 1 = linia zamknieta (przepuszcza), 0 = otwarta (rozlaczona)
} linia_t;

typedef struct {
    long pobrane;    // ile pakietow pobral odbiorca
    int  odlaczony;  // 1 = odlaczony za dlugi
    int  naleznosc;  // ile ma do zaplaty
} licznik_t;

// to jest w pamieci dzielonej, wiec zadnych wskaznikow, tylko indeksy
typedef struct {
    int       n_w;
    int       n_l;
    wezel_t   w[MAX_W];
    linia_t   l[MAX_L];
    licznik_t m[MAX_W];       // licznik wezla o tym samym indeksie
    int       monter_zajety[MAX_M];
} shm_t;

#endif
