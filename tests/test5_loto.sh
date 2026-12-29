#!/usr/bin/env bash
# test 5: zabezpieczenie LOTO (brak pakietow w naprawianym potoku)
# oraz przerwanie symulacji sygnalem SIGINT w trakcie naprawy (brak deadlocka i czyste IPC)

cd "$(dirname "$0")/.." || exit 1

CONF="/tmp/test5_loto_$$.conf"

blad() {
    rm -f "$CONF"
    echo "BLAD: $1"
    exit 1
}

make -s all || blad "kompilacja"

cat > "$CONF" << 'EOF'
MONTERZY 1
WEZEL 0 elektrownia el_glowna 15
WEZEL 1 gpz gpz_centrum
WEZEL 2 trafo trafo_osiedle
WEZEL 3 odbiorca dom_1 0 -3
WEZEL 4 odbiorca dom_2
WEZEL 5 odbiorca dom_3

LINIA 0 0 1 NN
LINIA 1 1 2 SN
LINIA 2 2 3 nn
LINIA 3 2 4 nn
LINIA 4 2 5 nn
EOF

# czesc A: pelna naprawa z weryfikacja LOTO przy ciaglym ruchu ze sprawnego trafo
rm -rf logs
./bin/dyspozytor "$CONF" 3 || blad "dyspozytor (czesc A)"

grep -q "LOTO zalozone na wezle 3 (dom_1)" logs/monter_0.log \
    || blad "monter nie zalozyl LOTO na dom_1"
grep -q "LOTO ok: 0 pakietow w zablokowanych liniach podczas naprawy" logs/monter_0.log \
    || blad "brak potwierdzenia pustego potoku podczas LOTO"
if grep -q "BLAD LOTO" logs/monter_0.log; then
    blad "pakiet przedostal sie do naprawianej linii mimo LOTO"
fi

wstrzymane=$(grep "wstrzymane LOTO" logs/trafo_osiedle.log | tail -n 1 | awk '{print $NF}')
if [ -z "$wstrzymane" ] || [ "$wstrzymane" -le 0 ]; then
    blad "semafor LOTO nie wstrzymal zadnego zapisu w trafo_osiedle"
fi

grep -q "zasilanie wrocilo" logs/dom_1.log || blad "dom_1 nie odzyskal pradu po zdjeciu LOTO"
if grep -q "utrata zasilania" logs/dom_2.log; then
    blad "LOTO na linii dom_1 zablokowalo zdrowy dom_2"
fi
bash scripts/check_ipc.sh || blad "zostaly zasoby IPC po czesci A"

# czesc B: SIGINT dokladnie w trakcie trwania blokady LOTO (sprawdzenie braku zakleszczenia)
rm -rf logs
./bin/dyspozytor "$CONF" 0 &
pid=$!

zlokalizowano=0
for _ in $(seq 1 60); do
    if grep -q "LOTO zalozone" logs/monter_0.log 2>/dev/null; then
        zlokalizowano=1
        break
    fi
    sleep 0.05
done
[ $zlokalizowano -eq 1 ] || { kill -TERM $pid 2>/dev/null; wait $pid 2>/dev/null; blad "nie doczekano sie LOTO w czesci B"; }

kill -INT $pid

# oczekiwanie z limitem czasu w celu wykrycia ewentualnego zakleszczenia
for _ in $(seq 1 60); do
    if ! kill -0 $pid 2>/dev/null; then
        break
    fi
    sleep 0.05
done
if kill -0 $pid 2>/dev/null; then
    kill -9 $pid 2>/dev/null
    bash scripts/clean_ipc.sh
    blad "deadlock po SIGINT w trakcie LOTO"
fi

wait $pid
kod=$?
rm -f "$CONF"
[ $kod -eq 0 ] || blad "dyspozytor po SIGINT w LOTO skonczyl z kodem $kod"

for nr in 1 2 3; do
    grep -q "koniec: razem pobrano" "logs/dom_${nr}.log" \
        || blad "brak logu licznika dom_${nr} po SIGINT"
done

if pgrep -f "bin/(elektrownia|oze|stacja|odbiorca|gmina|monter|kasa)" > /dev/null; then
    blad "zostaly procesy po SIGINT w trakcie LOTO"
fi
bash scripts/check_ipc.sh || blad "zostaly zasoby IPC po SIGINT w trakcie LOTO"

echo "test5 (LOTO + SIGINT) OK"
