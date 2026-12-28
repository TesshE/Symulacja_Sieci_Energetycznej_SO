#ifndef CONFIG_H
#define CONFIG_H

#define MAX_W 64     // max wezlow w sieci
#define MAX_L 128    // max linii

#define DOMYSLNI_MONTERZY 2         // ile ekip monterow, gdy config nie podaje inaczej
#define TICK_MS 100                 // dlugosc jednego ticku symulacji
#define T_BRAK_MS (5 * TICK_MS)     // po tylu ms bez pakietow odbiorca uznaje, ze nie ma pradu
#define T_ROZLICZENIE_MS 2000       // co ile ms dyspozytor wyzwala cykl rozliczeniowy (SIGUSR1)

typedef enum {
    TYP_ELEKTROWNIA,
    TYP_OZE,
    TYP_GPZ,
    TYP_TRAFO,
    TYP_ODBIORCA,
    TYP_GMINA,
    TYP_ILE          // ile jest typow, nie jest prawdziwym typem
} typ_t;

// poziomy napiec linii
enum { POZ_NN = 1, POZ_WN, POZ_SN, POZ_NISKIE };

typedef struct {
    int  id;
    int  typ;
    char nazwa[32];
    int  param;      // elektrownia/oze: moc na tick, gmina: ile lamp
    int  p_awarii;   // szansa na awarie w ticku, na 10000 (10000 = zawsze)
} wezel_cfg_t;

typedef struct {
    int id;
    int zrodlo;      // id wezla, z ktorego plynie energia
    int cel;         // id wezla, do ktorego plynie
    int poziom;
} linia_cfg_t;

typedef struct {
    int         n_w;
    int         n_l;
    int         n_m;         // liczba brygad monterow (1..MAX_M)
    wezel_cfg_t w[MAX_W];
    linia_cfg_t l[MAX_L];
} siec_cfg_t;

// wczytuje plik konfiguracyjny, 0 = ok, -1 = blad (komunikat idzie na stderr)
int config_wczytaj(const char *sciezka, siec_cfg_t *siec);

// nazwy do wypisywania
const char *typ_nazwa(int typ);
const char *poziom_nazwa(int poziom);

#endif
