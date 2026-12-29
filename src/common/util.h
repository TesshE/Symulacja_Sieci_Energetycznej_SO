#ifndef UTIL_H
#define UTIL_H

#include <stdio.h>
#include <stdlib.h>

// wypisanie bledu i zakonczenie programu, gdy wyrazenie zwraca -1
#define SPRAWDZ(wyr, opis) \
    do { \
        if ((wyr) == -1) { \
            perror(opis); \
            exit(EXIT_FAILURE); \
        } \
    } while (0)

// analogiczne sprawdzenie dla funkcji zwracajacych NULL przy bledzie
#define SPRAWDZ_PTR(wyr, opis) \
    do { \
        if ((wyr) == NULL) { \
            perror(opis); \
            exit(EXIT_FAILURE); \
        } \
    } while (0)

#endif
