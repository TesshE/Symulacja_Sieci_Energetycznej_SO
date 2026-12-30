#ifndef WEZEL_H
#define WEZEL_H

#include <signal.h>
#include "config.h"
#include "dane.h"
#include "pakiet.h"
#include "komunikaty.h"

// wspolny kontekst wszystkich procesow-wezlow (elektrownia, oze, stacja, odbiorca, gmina)
// sposob uruchamiania: ./bin/<program> <katalog> <id> <plik.conf>

typedef struct {
    int        id;
    int        typ;
    char       nazwa[32];
    int        param;
    int        p_awarii;
    int        pogoda_obs;        // 1 = uwzgledniono juz wzrost awaryjnosci po SIGUSR2
    unsigned   seed;              // ziarno dla rand_r unikalne dla procesu
    int        ostatni_stan;      // poprzedni stan wezla do logowania zmian
    int        kol_zgl;           // kolejka zgloszen awarii do dyspozytora
    int        kol_kasa;          // kolejka rozliczeniowa kasa <-> odbiorca/gmina
    char       katalog[64];
    shm_t     *shm;
    int        semid;
    siec_cfg_t siec;              // pelna konfiguracja sieci i linii
    int        we[MAX_L];         // indeksy linii wchodzacych do wezla
    int        n_we;
    int        wy[MAX_L];         // indeksy linii wychodzacych z wezla
    int        n_wy;
    long       zablokowane_loto;  // liczba zapisow wstrzymanych przez semafor linii
} kontekst_t;

// flaga ustawiana na 1 po otrzymaniu SIGTERM
extern volatile sig_atomic_t g_koniec;

// flaga ustawiana na 1 po otrzymaniu SIGUSR1 (zdalny odczyt licznika)
extern volatile sig_atomic_t g_odczyt;

// flaga ustawiana na 1 po otrzymaniu SIGUSR2 (nagle zalamanie pogody / przeciazenie)
extern volatile sig_atomic_t g_pogoda;

// inicjalizacja argumentow, konfiguracji, logu, IPC oraz obslugi sygnalow
int wezel_start(int argc, char **argv, kontekst_t *k);

// uspienie procesu do momentu nadejscia SIGTERM (bez aktywnego czekania)
void wezel_czekaj_na_koniec(void);

// otwarcie pliku FIFO linii o podanym indeksie, zwraca deskryptor albo -1
int wezel_otworz_linie(const kontekst_t *k, int linia, int flagi);

// biezacy czas zegara w milisekundach
long czas_ms(void);

// wyslanie pakietu na kolejne aktywne wyjscie (round-robin) z poszanowaniem LOTO i lacznikow
int wezel_wyslij(kontekst_t *k, const int *fd, int *nastepny, const pakiet_t *p);

// wykonanie kroku losowania awarii (raz na tick); zwraca 1 gdy wezel sprawny, 0 gdy nie
int wezel_tick_awarii(kontekst_t *k);

// wyslanie zgloszenia ZGL_BRAK albo ZGL_POWROT do dyspozytora
void wezel_zglos(kontekst_t *k, int typ);

// odlaczenie pamieci dzielonej i zamkniecie pliku logu
void wezel_stop(kontekst_t *k);

#endif
