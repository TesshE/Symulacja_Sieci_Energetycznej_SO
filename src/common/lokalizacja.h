#ifndef LOKALIZACJA_H
#define LOKALIZACJA_H

#include <stdint.h>
#include "config.h"

// Szuka uszkodzonych wezlow na podstawie tego, ktorzy odbiorcy nie maja pradu.
//
// brak - maska odbiorcow bez pradu (bit numer i = wezel o id i)
// stan - stan wezlow z pamieci dzielonej (STAN_OK, ...) albo NULL
//        sluzy tylko do rozstrzygniecia, gdy topologia nie wystarcza
//        (np. lancuch elektrownia -> gpz -> trafo, ktory zasila tych samych odbiorcow)
// wynik - tu trafiaja id podejrzanych wezlow (tablica na min. MAX_W elementow)
//
// zwraca ile wezlow wpisano do wyniku
int lokalizuj(const siec_cfg_t *siec, uint64_t brak, const int *stan, int *wynik);

// maska odbiorcow (wezlow koncowych), do ktorych energia dochodzi z wezla x
// (dla odbiorcy to on sam)
uint64_t lokalizacja_odbiorcy_za(const siec_cfg_t *siec, int x);

#endif
