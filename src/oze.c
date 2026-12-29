#include "wezel.h"
#include "log.h"

// szkielet zrodla OZE, pelna logika pogodowa i SIGUSR2 w kroku 32
int main(int argc, char **argv) {
    kontekst_t k;
    if (wezel_start(argc, argv, &k) == -1) return 1;

    log_msg("start, oze, param=%d", k.param);
    wezel_czekaj_na_koniec();
    log_msg("odebrano SIGTERM, zakonczenie pracy");

    wezel_stop(&k);
    return 0;
}
