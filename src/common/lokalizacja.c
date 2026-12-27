#include "lokalizacja.h"
#include <stddef.h>
#include "dane.h"

_Static_assert(MAX_W <= 64, "maska uint64_t miesci max 64 wezly");

static int jest_odbiorca(const siec_cfg_t *siec, int x) {
    return siec->w[x].typ == TYP_ODBIORCA || siec->w[x].typ == TYP_GMINA;
}

uint64_t lokalizacja_odbiorcy_za(const siec_cfg_t *siec, int x) {
    // przeszukiwanie grafu w glab po liniach wychodzacych
    // odwiedzone wezly pamietam w masce, wiec petle (pierscien) nie zapetla funkcji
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
            if (siec->l[i].zrodlo != a) continue;
            int b = siec->l[i].cel;
            if (odwiedzone & (1ULL << b)) continue;
            odwiedzone |= 1ULL << b;
            stos[sp++] = b;
        }
    }
    return odbiorcy;
}

int lokalizuj(const siec_cfg_t *siec, uint64_t brak, const int *stan, int *wynik) {
    int n = siec->n_w;
    uint64_t za[MAX_W];       // odbiorcy zasilani przez wezel
    int podejrzany[MAX_W];

    // wezel jest podejrzany, jesli WSZYSCY odbiorcy za nim nie maja pradu
    // (jak chociaz jeden ma prad, to energia przez ten wezel plynie, wiec jest sprawny)
    for (int i = 0; i < n; i++) {
        za[i] = lokalizacja_odbiorcy_za(siec, i);
        podejrzany[i] = (za[i] != 0) && ((za[i] & ~brak) == 0);
    }

    int ile = 0;
    uint64_t obsluzone = 0;   // wezly, ktore juz weszly do wyniku albo sa w jego lancuchu

    for (int r = 0; r < n; r++) {
        if (!podejrzany[r]) continue;
        if (obsluzone & (1ULL << r)) continue;

        // korzen = podejrzany, ktorego zaden "rodzic" (zrodlo linii wchodzacej) nie jest podejrzany
        int ma_podejrzanego_rodzica = 0;
        for (int i = 0; i < siec->n_l; i++) {
            if (siec->l[i].cel == r && podejrzany[siec->l[i].zrodlo]) ma_podejrzanego_rodzica = 1;
        }
        if (ma_podejrzanego_rodzica) continue;

        // lancuch: korzen i wezly podejrzane, ktore zasilaja dokladnie tych samych odbiorcow
        // z samej topologii nie wiadomo, ktory z nich jest zepsuty, wiec patrze na stan (telemetria)
        int wybrany = r;
        for (int y = 0; y < n; y++) {
            if (!podejrzany[y] || za[y] != za[r]) continue;
            obsluzone |= 1ULL << y;
            if (stan != NULL && wybrany == r && stan[r] == STAN_OK && stan[y] != STAN_OK) {
                wybrany = y;
            }
        }
        // jesli korzen sam jest zepsuty, zostaje korzeniem
        wynik[ile++] = wybrany;
    }
    return ile;
}
