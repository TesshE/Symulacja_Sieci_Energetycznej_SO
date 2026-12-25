#include "wezel.h"
#include "log.h"

// ten program jest i dla gpz, i dla trafo
// na razie tylko szkielet, przekazywanie pakietow bedzie w kroku 14
int main(int argc, char **argv) {
    kontekst_t k;
    if (wezel_start(argc, argv, &k) == -1) return 1;

    log_msg("start, stacja (%s)", typ_nazwa(k.typ));
    wezel_czekaj_na_koniec();
    log_msg("dostalem SIGTERM, koncze");

    wezel_stop(&k);
    return 0;
}
