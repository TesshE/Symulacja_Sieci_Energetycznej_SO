#ifndef LOKALIZACJA_H
#define LOKALIZACJA_H

#include <stdint.h>
#include "config.h"

// wyznaczenie uszkodzonych wezlow na podstawie maski odbiorcow bez zasilania
// zamknieta - tablica stanu lacznikow linii (1 = zamknieta, 0 = otwarta) albo NULL (wszystkie zamkniete)
// brak      - maska bitowa odbiorcow zglaszajacych brak pradu
// stan      - stany wezlow z pamieci dzielonej albo NULL
// wynik     - tablica wyjsciowa na indeksy zlokalizowanych wezlow (rozmiar >= MAX_W)
int lokalizuj_aktywne(const siec_cfg_t *siec, const int *zamknieta,
                      uint64_t brak, const int *stan, int *wynik);

// wersja zakladajaca, ze wszystkie linie z konfiguracji sa zamkniete
int lokalizuj(const siec_cfg_t *siec, uint64_t brak, const int *stan, int *wynik);

// maska odbiorcow osiagalnych z wezla x po aktualnie zamknietych liniach
uint64_t lokalizacja_odbiorcy_aktywne(const siec_cfg_t *siec, const int *zamknieta, int x);

// maska odbiorcow osiagalnych z wezla x po wszystkich liniach z konfiguracji
uint64_t lokalizacja_odbiorcy_za(const siec_cfg_t *siec, int x);

#endif
