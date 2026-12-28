#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include "config.h"
#include "ipc.h"
#include "komunikaty.h"
#include "util.h"

#define KATALOG "/tmp/energia_prio_demo"

// wrzuca do kolejki zlecenia od najmniej waznego do najwazniejszego,
// a odbiera z ujemnym typem (-PRIO_MAX), czyli wg priorytetu
int main(void) {
    rmdir(KATALOG);
    SPRAWDZ(mkdir(KATALOG, 0700), "mkdir");

    key_t klucz = ipc_klucz(KATALOG, 'L');
    SPRAWDZ(klucz, "ipc_klucz");

    int kol = msg_utworz(klucz);
    SPRAWDZ(kol, "msg_utworz");

    zlecenie_t wejscie[] = {
        { PRIO_WINDYKACJA, ZLEC_ODLACZ,  5 },
        { POZ_NISKIE,      ZLEC_NAPRAWA, 4 },
        { POZ_SN,          ZLEC_NAPRAWA, 2 },
        { POZ_NN,          ZLEC_NAPRAWA, 0 },
        { POZ_WN,          ZLEC_NAPRAWA, 1 },
    };
    int ile = (int)(sizeof wejscie / sizeof wejscie[0]);

    for (int i = 0; i < ile; i++) {
        SPRAWDZ(msg_wyslij(kol, &wejscie[i], ZLEC_ROZMIAR, 0), "msg_wyslij");
    }

    for (int i = 0; i < ile; i++) {
        zlecenie_t zl;
        SPRAWDZ(msg_odbierz(kol, &zl, ZLEC_ROZMIAR, -PRIO_MAX, 0), "msg_odbierz");
        printf("odebrano: priorytet=%ld typ=%d wezel=%d\n", zl.mtype, zl.typ, zl.id_wezla);
    }

    SPRAWDZ(msg_usun(kol), "msg_usun");
    rmdir(KATALOG);
    return 0;
}
