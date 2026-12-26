#!/usr/bin/env bash
# test 0: czy pakiety dochodza do odbiorcow i czy po zakonczeniu jest czysto
# uruchomienie: bash tests/test0_smoke.sh   (albo make test)

cd "$(dirname "$0")/.." || exit 1

blad() {
    echo "BLAD: $1"
    exit 1
}

make -s all || blad "kompilacja"
rm -rf logs

./bin/dyspozytor config/siec_mala.conf 3 || blad "dyspozytor zakonczyl sie z bledem"

# kazdy odbiorca (dom_*) musi miec pobrana energie wieksza od 0
for f in logs/dom_*.log; do
    razem=$(grep "razem pobrano" "$f" | tail -n 1 | awk '{print $NF}')
    if [ -z "$razem" ] || [ "$razem" -le 0 ]; then
        blad "$f: odbiorca nic nie pobral"
    fi
    echo "$f: pobrano $razem"
done

# zaden wezel nie moze zostac w tle
if pgrep -f "bin/(elektrownia|oze|stacja|odbiorca|gmina)" > /dev/null; then
    blad "zostaly procesy wezlow"
fi

bash scripts/check_ipc.sh || blad "zostaly zasoby IPC"

echo "test0 OK"
