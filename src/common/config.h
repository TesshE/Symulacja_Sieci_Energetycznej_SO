#ifndef CONFIG_H
#define CONFIG_H

#define MAX_W 64     // maksymalna liczba wezlow w sieci
#define MAX_L 128    // maksymalna liczba linii

#define DOMYSLNI_MONTERZY 2         // domyslna liczba ekip monterow
#define TICK_MS 100                 // czas trwania jednego ticku symulacji w ms
#define T_BRAK_MS (5 * TICK_MS)     // prog czasu bez pakietow uznawany za zanik zasilania
#define T_ROZLICZENIE_MS 2000       // okres wyzwalania cyklu rozliczeniowego (SIGUSR1)

typedef enum {
    TYP_ELEKTROWNIA,
    TYP_OZE,
    TYP_GPZ,
    TYP_TRAFO,
    TYP_ODBIORCA,
    TYP_GMINA,
    TYP_ILE          // liczba zdefiniowanych typow wezlow
} typ_t;

// poziomy napiec linii przesylowych (i jednoczesnie priorytety napraw 1..4)
enum { POZ_NN = 1, POZ_WN, POZ_SN, POZ_NISKIE };

typedef struct {
    int  id;
    int  typ;
    char nazwa[32];
    int  param;      // elektrownia/oze: moc, gmina: liczba lamp, odbiorca: tryb platnosci
    int  p_awarii;   // szansa usterki w ticku na 10000 (wartosc ujemna: usterka testowa)
} wezel_cfg_t;

typedef struct {
    int id;
    int zrodlo;      // id wezla poczatkowego linii
    int cel;         // id wezla koncowego linii
    int poziom;
    int otwarta;     // 1 = linia normalnie otwarta (punkt rozciecia pierscienia SN)
} linia_cfg_t;

typedef struct {
    int         n_w;
    int         n_l;
    int         n_m;         // liczba brygad monterow (1..MAX_M)
    wezel_cfg_t w[MAX_W];
    linia_cfg_t l[MAX_L];
} siec_cfg_t;

// wczytanie pliku konfiguracyjnego sieci, 0 = ok, -1 = blad
int config_wczytaj(const char *sciezka, siec_cfg_t *siec);

// tekstowe nazwy typu wezla oraz poziomu napiecia
const char *typ_nazwa(int typ);
const char *poziom_nazwa(int poziom);

#endif
