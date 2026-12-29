#ifndef KOMUNIKATY_H
#define KOMUNIKATY_H

// komunikaty w kolejkach: kazdy zaczyna sie od long mtype (wymagane przez msgsnd),
// a rozmiar podawany do msgsnd/msgrcv to wielkosc struktury BEZ pola mtype

// 1. kolejka zgloszen: odbiorca -> dyspozytor (klucz 'Z')
#define MTYP_ZGLOSZENIE 1

enum { ZGL_BRAK = 1, ZGL_POWROT = 2 };

typedef struct {
    long mtype;        // zawsze MTYP_ZGLOSZENIE
    int  typ;          // ZGL_BRAK albo ZGL_POWROT
    int  id_odbiorcy;  // id wezla odbiorcy
    long czas_ms;      // kiedy to wykryl
} zgloszenie_t;

#define ZGL_ROZMIAR (sizeof(zgloszenie_t) - sizeof(long))

// 2. kolejka zlecen dla monterow: dyspozytor/kasa -> monter (klucz 'L')
// mtype to priorytet: 1 = NN (najwyzszy), 2 = WN, 3 = SN, 4 = nn, 5 = windykacja
#define PRIO_WINDYKACJA 5
#define PRIO_MAX        5

enum { ZLEC_NAPRAWA = 1, ZLEC_ODLACZ = 2, ZLEC_PODLACZ = 3 };

typedef struct {
    long mtype;        // priorytet 1..PRIO_MAX
    int  typ;          // ZLEC_NAPRAWA, ZLEC_ODLACZ albo ZLEC_PODLACZ
    int  id_wezla;     // ktory wezel naprawic albo odlaczyc/podlaczyc
} zlecenie_t;

#define ZLEC_ROZMIAR (sizeof(zlecenie_t) - sizeof(long))

// 3. kolejka rozliczeniowa: kasa <-> odbiorcy (klucz 'K')
// rachunek dla odbiorcy i ma mtype = 100 + i, a wplata do kasy ma mtype = 1
#define MTYP_WPLATA       1
#define MTYP_RACHUNEK(id) (100 + (id))
#define CENA_PAKIETU      2   // stawka w zl za jednostke energii

typedef struct {
    long mtype;        // MTYP_RACHUNEK(id) albo MTYP_WPLATA
    int  id_odbiorcy;
    int  nr_okresu;    // numer cyklu rozliczeniowego
    long zuzycie;      // zuzycie w tym okresie
    int  kwota;        // kwota w zl
} rachunek_t;

#define RACH_ROZMIAR (sizeof(rachunek_t) - sizeof(long))

#endif
