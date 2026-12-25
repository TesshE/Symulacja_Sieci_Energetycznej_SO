#ifndef IPC_H
#define IPC_H

#include <sys/types.h>
#include <sys/ipc.h>
#include "dane.h"

// robi klucz IPC z istniejacego pliku/katalogu i numerka
key_t ipc_klucz(const char *sciezka, int proj);

// tworzy pamiec dzielona i ja podlacza, NULL jak blad
shm_t *shm_utworz(key_t klucz);

// podlacza sie do pamieci, ktora juz istnieje, NULL jak blad
shm_t *shm_dolacz(key_t klucz);

// odlacza pamiec od tego procesu, 0 = ok
int shm_odlacz(shm_t *p);

// usuwa pamiec z systemu (robi to tylko dyspozytor), 0 = ok
int shm_usun(key_t klucz);

// zbior semaforow: nr 0 to mutex na pamiec dzielona, nr 1.. to blokady linii (LOTO)
#define SEM_MUTEX 0
#define SEM_LINIA(i) (1 + (i))

// robi sciezke do FIFO linii o danym id: <katalog>/L<id>
void fifo_sciezka(const char *katalog, int id, char *buf, size_t rozmiar);

// tworzy zbior semaforow, kazdy ma wartosc 1, zwraca id zbioru albo -1
int sem_utworz(key_t klucz, int ile);

// podlacza sie do istniejacego zbioru, zwraca id albo -1
int sem_dolacz(key_t klucz);

// opuszcza semafor (czeka jak jest 0), 0 = ok
int sem_lock(int semid, int nr);

// podnosi semafor, 0 = ok
int sem_unlock(int semid, int nr);

// usuwa zbior z systemu (robi to tylko dyspozytor), 0 = ok
int sem_usun(int semid);

#endif
