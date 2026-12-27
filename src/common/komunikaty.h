#ifndef KOMUNIKATY_H
#define KOMUNIKATY_H

// komunikaty w kolejkach. Kazdy zaczyna sie od long mtype (tak chce msgsnd)

// kolejka zgloszen: odbiorca -> dyspozytor
#define MTYP_ZGLOSZENIE 1

enum { ZGL_BRAK = 1, ZGL_POWROT = 2 };

typedef struct {
    long mtype;        // zawsze MTYP_ZGLOSZENIE
    int  typ;          // ZGL_BRAK albo ZGL_POWROT
    int  id_odbiorcy;  // id wezla odbiorcy
    long czas_ms;      // kiedy to wykryl
} zgloszenie_t;

// msgsnd i msgrcv chca rozmiar bez pola mtype
#define ZGL_ROZMIAR (sizeof(zgloszenie_t) - sizeof(long))

#endif
