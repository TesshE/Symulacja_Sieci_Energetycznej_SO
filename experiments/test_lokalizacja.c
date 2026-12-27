#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"
#include "dane.h"
#include "lokalizacja.h"

// pomocnicze dodawanie wezla i linii w pamieci (bez pliku)
static void dodaj_w(siec_cfg_t *s, int id, int typ, const char *nazwa) {
    wezel_cfg_t *w = &s->w[s->n_w++];
    w->id = id;
    w->typ = typ;
    snprintf(w->nazwa, sizeof w->nazwa, "%s", nazwa);
}

static void dodaj_l(siec_cfg_t *s, int id, int zr, int cel, int poz) {
    linia_cfg_t *l = &s->l[s->n_l++];
    l->id = id;
    l->zrodlo = zr;
    l->cel = cel;
    l->poziom = poz;
}

static void sprawdz_przypadek(const char *opis, const siec_cfg_t *s,
                              uint64_t brak, const int *stan,
                              int oczek_ile, const int *oczek) {
    int wynik[MAX_W];
    int ile = lokalizuj(s, brak, stan, wynik);

    int ok = (ile == oczek_ile);
    for (int i = 0; ok && i < ile; i++) {
        if (wynik[i] != oczek[i]) ok = 0;
    }

    printf("%s -> wynik:", opis);
    for (int i = 0; i < ile; i++) printf(" %d(%s)", wynik[i], s->w[wynik[i]].nazwa);
    printf("\n");

    if (!ok) {
        fprintf(stderr, "BLAD w przypadku: %s\n", opis);
        exit(1);
    }
}

// siec: 0:el -> 1:gpz -> 2:trafo_1 -> {4,5,6},  1:gpz -> 3:trafo_2 -> {7,8}
int main(void) {
    siec_cfg_t s;
    memset(&s, 0, sizeof s);

    dodaj_w(&s, 0, TYP_ELEKTROWNIA, "el");
    dodaj_w(&s, 1, TYP_GPZ, "gpz");
    dodaj_w(&s, 2, TYP_TRAFO, "trafo_1");
    dodaj_w(&s, 3, TYP_TRAFO, "trafo_2");
    dodaj_w(&s, 4, TYP_ODBIORCA, "dom_1");
    dodaj_w(&s, 5, TYP_ODBIORCA, "dom_2");
    dodaj_w(&s, 6, TYP_ODBIORCA, "dom_3");
    dodaj_w(&s, 7, TYP_ODBIORCA, "dom_4");
    dodaj_w(&s, 8, TYP_ODBIORCA, "dom_5");

    dodaj_l(&s, 0, 0, 1, POZ_NN);
    dodaj_l(&s, 1, 1, 2, POZ_SN);
    dodaj_l(&s, 2, 1, 3, POZ_SN);
    dodaj_l(&s, 3, 2, 4, POZ_NISKIE);
    dodaj_l(&s, 4, 2, 5, POZ_NISKIE);
    dodaj_l(&s, 5, 2, 6, POZ_NISKIE);
    dodaj_l(&s, 6, 3, 7, POZ_NISKIE);
    dodaj_l(&s, 7, 3, 8, POZ_NISKIE);

    int stan[MAX_W] = {0};

    // 1) pojedynczy dom -> awaria przylacza nn tego domu
    int o1[] = { 4 };
    sprawdz_przypadek("1 dom bez pradu", &s, (1ULL << 4), stan, 1, o1);

    // 2) cale osiedle pod trafo_1 -> awaria trafo_1 (a nie 3 osobnych domow)
    int o2[] = { 2 };
    uint64_t osiedle1 = (1ULL << 4) | (1ULL << 5) | (1ULL << 6);
    sprawdz_przypadek("cale osiedle trafo_1", &s, osiedle1, stan, 1, o2);

    // 3) dwa z trzech domow pod trafo_1 -> dwa niezalezne przylacza
    int o3[] = { 4, 5 };
    sprawdz_przypadek("2 z 3 domow pod trafo_1", &s, (1ULL << 4) | (1ULL << 5), stan, 2, o3);

    // 4) cala siec bez pradu, zepsuty gpz -> wskazuje gpz
    stan[1] = STAN_AWARIA;
    int o4[] = { 1 };
    uint64_t wszyscy = osiedle1 | (1ULL << 7) | (1ULL << 8);
    sprawdz_przypadek("wszyscy bez pradu (awaria gpz)", &s, wszyscy, stan, 1, o4);

    printf("test_lokalizacja OK\n");
    return 0;
}
