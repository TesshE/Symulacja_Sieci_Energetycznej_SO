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

// probuje opuscic semafor bez czekania, 0 = udalo sie, -1 = zajety (EAGAIN) albo blad
int sem_trylock(int semid, int nr);

// podnosi semafor, 0 = ok
int sem_unlock(int semid, int nr);

// usuwa zbior z systemu (robi to tylko dyspozytor), 0 = ok
int sem_usun(int semid);

// kolejki komunikatow. Komunikat to struktura zaczynajaca sie od long mtype,
// a "rozmiar" to rozmiar struktury BEZ tego pola (patrz komunikaty.h)

// tworzy kolejke, zwraca id albo -1
int msg_utworz(key_t klucz);

// podlacza sie do istniejacej kolejki, zwraca id albo -1
int msg_dolacz(key_t klucz);

// wysyla komunikat, 0 = ok, -1 = blad (z IPC_NOWAIT i pelna kolejka errno to EAGAIN)
int msg_wyslij(int id, const void *msg, size_t rozmiar, int flagi);

// odbiera komunikat o danym typie (0 = dowolny), zwraca liczbe bajtow albo -1
// przy przerwaniu sygnalem zwraca -1 i errno == EINTR (bez komunikatu o bledzie)
ssize_t msg_odbierz(int id, void *msg, size_t rozmiar, long typ, int flagi);

// usuwa kolejke z systemu, 0 = ok
int msg_usun(int id);

#endif
