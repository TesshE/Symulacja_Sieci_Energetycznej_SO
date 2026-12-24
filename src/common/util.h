#ifndef UTIL_H
#define UTIL_H

#include <stdio.h>
#include <stdlib.h>

// jak funkcja zwroci -1, to wypisz blad i zakoncz program
#define SPRAWDZ(wyr, opis) \
    do { \
        if ((wyr) == -1) { \
            perror(opis); \
            exit(EXIT_FAILURE); \
        } \
    } while (0)

// to samo, tylko ze blad to NULL (np. fopen, malloc)
#define SPRAWDZ_PTR(wyr, opis) \
    do { \
        if ((wyr) == NULL) { \
            perror(opis); \
            exit(EXIT_FAILURE); \
        } \
    } while (0)

#endif
