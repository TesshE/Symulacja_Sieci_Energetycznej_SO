#include <stdio.h>
#include "config.h"

// wczytuje plik z argumentu i wypisuje co z niego wyszlo
int main(int argc, char **argv) {
    if (argc != 2) {
        fprintf(stderr, "uzycie: %s plik.conf\n", argv[0]);
        return 1;
    }

    siec_cfg_t siec;
    if (config_wczytaj(argv[1], &siec) == -1) return 1;

    printf("wezly: %d\n", siec.n_w);
    for (int i = 0; i < siec.n_w; i++) {
        printf("  %d: %s (%s) param=%d\n", siec.w[i].id, siec.w[i].nazwa,
               typ_nazwa(siec.w[i].typ), siec.w[i].param);
    }
    printf("linie: %d\n", siec.n_l);
    for (int i = 0; i < siec.n_l; i++) {
        printf("  %d: %d -> %d (%s)\n", siec.l[i].id, siec.l[i].zrodlo,
               siec.l[i].cel, poziom_nazwa(siec.l[i].poziom));
    }
    return 0;
}
