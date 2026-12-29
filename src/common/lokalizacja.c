#include "lokalizacja.h"
#include <stddef.h>
#include "dane.h"

_Static_assert(MAX_W <= 64, "maska uint64_t miesci maksymalnie 64 wezly");

static int jest_odbiorca(const siec_cfg_t *siec, int x) {
    return siec->w[x].typ == TYP_ODBIORCA || siec->w[x].typ == TYP_GMINA;
}

uint64_t lokalizacja_odbiorcy_aktywne(const siec_cfg_t *siec, const int *zamknieta, int x) {
    // przeszukiwanie grafu w glab po aktywnych (zamknietych) liniach wychodzacych
    // maska odwiedzonych wezlow zabezpiecza przed zapetleniem w cyklach
    uint64_t odwiedzone = 0;
    uint64_t odbiorcy = 0;
    int stos[MAX_W];
    int sp = 0;

    stos[sp++] = x;
    odwiedzone |= 1ULL << x;

    while (sp > 0) {
        int a = stos[--sp];
        if (jest_odbiorca(siec, a)) odbiorcy |= 1ULL << a;

        for (int i = 0; i < siec->n_l; i++) {
            if (zamknieta != NULL && !zamknieta[i]) continue;
            if (siec->l[i].zrodlo != a) continue;
            int b = siec->l[i].cel;
            if (odwiedzone & (1ULL << b)) continue;
            odwiedzone |= 1ULL << b;
            stos[sp++] = b;
        }
    }
    return odbiorcy;
}

uint64_t lokalizacja_odbiorcy_za(const siec_cfg_t *siec, int x) {
    return lokalizacja_odbiorcy_aktywne(siec, NULL, x);
}

int lokalizuj_aktywne(const siec_cfg_t *siec, const int *zamknieta,
                      uint64_t brak, const int *stan, int *wynik) {
    int n = siec->n_w;
    uint64_t za[MAX_W];
    int podejrzany[MAX_W];

    // wezel jest podejrzany tylko wtedy, gdy wszyscy zasilani przez niego odbiorcy nie maja pradu
    for (int i = 0; i < n; i++) {
        za[i] = lokalizacja_odbiorcy_aktywne(siec, zamknieta, i);
        podejrzany[i] = (za[i] != 0) && ((za[i] & ~brak) == 0);
    }

    int ile = 0;
    uint64_t obsluzone = 0;

    for (int r = 0; r < n; r++) {
        if (!podejrzany[r]) continue;
        if (obsluzone & (1ULL << r)) continue;

        // korzeniem awarii jest podejrzany wezel bez podejrzanego poprzednika na zamknietej linii
        int ma_podejrzanego_rodzica = 0;
        for (int i = 0; i < siec->n_l; i++) {
            if (zamknieta != NULL && !zamknieta[i]) continue;
            if (siec->l[i].cel == r && podejrzany[siec->l[i].zrodlo]) {
                ma_podejrzanego_rodzica = 1;
            }
        }
        if (ma_podejrzanego_rodzica) continue;

        // w nierozgalezionym lancuchu o identycznym zbiorze odbiorcow rozstrzyga stan w shm
        int wybrany = r;
        for (int y = 0; y < n; y++) {
            if (!podejrzany[y] || za[y] != za[r]) continue;
            obsluzone |= 1ULL << y;
            if (stan != NULL && wybrany == r && stan[r] == STAN_OK && stan[y] != STAN_OK) {
                wybrany = y;
            }
        }
        wynik[ile++] = wybrany;
    }
    return ile;
}

int lokalizuj(const siec_cfg_t *siec, uint64_t brak, const int *stan, int *wynik) {
    return lokalizuj_aktywne(siec, NULL, brak, stan, wynik);
}
