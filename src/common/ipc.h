#ifndef IPC_H
#define IPC_H

#include <sys/types.h>
#include <sys/ipc.h>
#include "dane.h"

// klucz IPC na podstawie istniejacego pliku/katalogu i identyfikatora
key_t ipc_klucz(const char *sciezka, int proj);

// utworzenie i podlaczenie pamieci dzielonej, NULL przy bledzie
shm_t *shm_utworz(key_t klucz);

// podlaczenie do istniejacej pamieci dzielonej, NULL przy bledzie
shm_t *shm_dolacz(key_t klucz);

// odlaczenie pamieci od biezacego procesu, 0 = ok
int shm_odlacz(shm_t *p);

// usuniecie segmentu pamieci z systemu (wywoluje dyspozytor), 0 = ok
int shm_usun(key_t klucz);

// zbior semaforow: nr 0 to mutex pamieci dzielonej, nr 1.. to blokady linii (LOTO i odciecia)
#define SEM_MUTEX 0
#define SEM_LINIA(i) (1 + (i))

// budowa sciezki do FIFO linii o podanym id: <katalog>/L<id>
void fifo_sciezka(const char *katalog, int id, char *buf, size_t rozmiar);

// utworzenie zbioru semaforow o poczatkowej wartosci 1, zwraca id albo -1
int sem_utworz(key_t klucz, int ile);

// podlaczenie do istniejacego zbioru semaforow, zwraca id albo -1
int sem_dolacz(key_t klucz);

// opuszczenie semafora z SEM_UNDO (blokujace), 0 = ok
int sem_lock(int semid, int nr);

// proba opuszczenia semafora bez czekania (IPC_NOWAIT | SEM_UNDO), 0 = ok, -1 = zajety
int sem_trylock(int semid, int nr);

// podniesienie semafora z SEM_UNDO, 0 = ok
int sem_unlock(int semid, int nr);

// jawne ustawienie wartosci semafora (0 albo 1, np. trwale odciecie/podlaczenie dluznika)
int sem_ustaw(int semid, int nr, int wartosc);

// usuniecie zbioru semaforow z systemu, 0 = ok
int sem_usun(int semid);

// kolejki komunikatow: struktura zaczyna sie od long mtype,
// a rozmiar podawany do funkcji to wielkosc struktury bez pola mtype

// utworzenie nowej kolejki komunikatow, zwraca id albo -1
int msg_utworz(key_t klucz);

// podlaczenie do istniejacej kolejki, zwraca id albo -1
int msg_dolacz(key_t klucz);

// wyslanie komunikatu, 0 = ok, -1 = blad (dla IPC_NOWAIT i pelnej kolejki errno == EAGAIN)
int msg_wyslij(int id, const void *msg, size_t rozmiar, int flagi);

// odbior komunikatu o podanym typie (0 = dowolny, <0 = wg priorytetu), zwraca bajty albo -1
ssize_t msg_odbierz(int id, void *msg, size_t rozmiar, long typ, int flagi);

// usuniecie kolejki z systemu, 0 = ok
int msg_usun(int id);

#endif
