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

#endif
