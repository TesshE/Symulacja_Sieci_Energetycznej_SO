#ifndef DANE_H
#define DANE_H

#include <sys/types.h>
#include "config.h"

#define MAX_M 8    // maksymalna liczba brygad monterow

enum { STAN_OK, STAN_AWARIA, STAN_NAPRAWA };

typedef struct {
    int   typ;
    int   stan;      // STAN_OK, STAN_AWARIA albo STAN_NAPRAWA
    pid_t pid;
} wezel_t;

typedef struct {
    int zrodlo;
    int cel;
    int zamknieta;   // 1 = linia przewodzi, 0 = otwarta (rozciecie pierscienia)
} linia_t;

typedef struct {
    long pobrane;    // suma jednostek energii pobranych przez odbiorce/gmine
    int  odlaczony;  // 1 = fizycznie odlaczony za zaleglosci w platnosciach
    int  naleznosc;  // aktualna kwota pozostala do zaplaty w zl
} licznik_t;

// struktura w pamieci dzielonej - wylacznie tablice o stalym rozmiarze i indeksy
typedef struct {
    int       n_w;
    int       n_l;
    wezel_t   w[MAX_W];
    linia_t   l[MAX_L];
    licznik_t m[MAX_W];       // licznik wezla o tym samym indeksie
    int       monter_zajety[MAX_M];
} shm_t;

#endif
