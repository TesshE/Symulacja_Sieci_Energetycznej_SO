#include "config.h"
#include "dane.h"
#include <stdio.h>
#include <string.h>

static const char *NAZWY_TYPOW[TYP_ILE] = {
    "elektrownia", "oze", "gpz", "trafo", "odbiorca", "gmina"
};

static const char *NAZWY_POZIOMOW[] = { "?", "NN", "WN", "SN", "nn" };

const char *typ_nazwa(int typ) {
    if (typ < 0 || typ >= TYP_ILE) return "?";
    return NAZWY_TYPOW[typ];
}

const char *poziom_nazwa(int poziom) {
    if (poziom < POZ_NN || poziom > POZ_NISKIE) return "?";
    return NAZWY_POZIOMOW[poziom];
}

// zwraca numer typu albo -1 jak nie ma takiego
static int typ_z_napisu(const char *s) {
    for (int i = 0; i < TYP_ILE; i++) {
        if (strcmp(s, NAZWY_TYPOW[i]) == 0) return i;
    }
    return -1;
}

static int poziom_z_napisu(const char *s) {
    for (int i = POZ_NN; i <= POZ_NISKIE; i++) {
        if (strcmp(s, NAZWY_POZIOMOW[i]) == 0) return i;
    }
    return -1;
}

// wypisuje blad z numerem linii, zamyka plik i zwraca -1
static int blad(FILE *f, const char *sciezka, int nr, const char *opis) {
    fprintf(stderr, "%s:%d: %s\n", sciezka, nr, opis);
    fclose(f);
    return -1;
}

int config_wczytaj(const char *sciezka, siec_cfg_t *siec) {
    FILE *f = fopen(sciezka, "r");
    if (f == NULL) {
        perror("fopen config");
        return -1;
    }

    memset(siec, 0, sizeof *siec);
    siec->n_m = DOMYSLNI_MONTERZY;

    char linia[128];
    int nr = 0;

    while (fgets(linia, sizeof linia, f) != NULL) {
        nr++;

        // pierwsze slowo w linii
        char slowo[16];
        if (sscanf(linia, "%15s", slowo) != 1) continue;   // pusta linia
        if (slowo[0] == '#') continue;                     // komentarz

        if (strcmp(slowo, "WEZEL") == 0) {
            int id, param = 0, p_awarii = 0;
            char typ[24], nazwa[32];

            int ile = sscanf(linia, "%*s %d %23s %31s %d %d", &id, typ, nazwa, &param, &p_awarii);
            if (ile < 3) return blad(f, sciezka, nr, "WEZEL <id> <typ> <nazwa> [param] [p_awarii]");
            if (siec->n_w >= MAX_W) return blad(f, sciezka, nr, "za duzo wezlow");
            if (id != siec->n_w) return blad(f, sciezka, nr, "id wezla musi isc po kolei od 0");

            int t = typ_z_napisu(typ);
            if (t == -1) return blad(f, sciezka, nr, "nieznany typ wezla");

            wezel_cfg_t *w = &siec->w[siec->n_w];
            w->id = id;
            w->typ = t;
            snprintf(w->nazwa, sizeof w->nazwa, "%s", nazwa);
            w->param = param;
            w->p_awarii = p_awarii;
            siec->n_w++;

        } else if (strcmp(slowo, "LINIA") == 0) {
            int id, zrodlo, cel;
            char poz[8];

            int ile = sscanf(linia, "%*s %d %d %d %7s", &id, &zrodlo, &cel, poz);
            if (ile != 4) return blad(f, sciezka, nr, "LINIA <id> <zrodlo> <cel> <poziom>");
            if (siec->n_l >= MAX_L) return blad(f, sciezka, nr, "za duzo linii");
            if (id != siec->n_l) return blad(f, sciezka, nr, "id linii musi isc po kolei od 0");
            if (zrodlo < 0 || zrodlo >= siec->n_w || cel < 0 || cel >= siec->n_w)
                return blad(f, sciezka, nr, "linia laczy wezel, ktorego nie ma");

            int p = poziom_z_napisu(poz);
            if (p == -1) return blad(f, sciezka, nr, "poziom ma byc NN, WN, SN albo nn");

            linia_cfg_t *l = &siec->l[siec->n_l];
            l->id = id;
            l->zrodlo = zrodlo;
            l->cel = cel;
            l->poziom = p;
            siec->n_l++;

        } else if (strcmp(slowo, "MONTERZY") == 0) {
            int ile = 0;
            if (sscanf(linia, "%*s %d", &ile) != 1 || ile < 1 || ile > MAX_M) {
                return blad(f, sciezka, nr, "MONTERZY <1..8>");
            }
            siec->n_m = ile;

        } else {
            return blad(f, sciezka, nr, "nieznane slowo (WEZEL, LINIA albo MONTERZY)");
        }
    }

    fclose(f);

    if (siec->n_w == 0) {
        fprintf(stderr, "%s: brak wezlow\n", sciezka);
        return -1;
    }
    return 0;
}
