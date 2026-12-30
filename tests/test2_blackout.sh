#!/usr/bin/env bash
# test 2: deficyt mocy i kaskadowy blackout wybranych fragmentow sieci
# przebieg: awaria jednej z elektrowni glownych przy jednoczesnym wyslaniu SIGUSR2 (spadek OZE)
# oczekiwany rezultat: GPZ ogranicza dystrybucje, wybrane osiedla traca prad (blackout),
# a priorytetowy odbiorca na pierwszym wyjsciu utrzymuje zasilanie

cd "$(dirname "$0")/.." || exit 1

CONF="/tmp/test2_blackout_$$.conf"

blad() {
    rm -f "$CONF"
    echo "BLAD: $1"
    exit 1
}

make -s all || blad "kompilacja"

# el_glowna_1 (10 pak./tick) ulega awarii w 8. ticku, el_rezerwowa daje tylko 4 pak./tick,
# a farma_oze (12 pak./tick) po SIGUSR2 spada do 0 -> GPZ (3 wyjscia, potrzeba min. 9/tick)
# ogranicza dystrybucje do 1 wyjscia (szpital), odcinajac osiedle_A i osiedle_B (blackout)
cat > "$CONF" << 'EOF'
MONTERZY 1
WEZEL 0 elektrownia el_glowna_1 10 -8
WEZEL 1 elektrownia el_rezerwowa 4
WEZEL 2 oze farma_oze 12
WEZEL 3 gpz gpz_region
WEZEL 4 trafo trafo_szpital
WEZEL 5 trafo trafo_osiedle_a
WEZEL 6 trafo trafo_osiedle_b
WEZEL 7 odbiorca szpital
WEZEL 8 odbiorca dom_a1
WEZEL 9 odbiorca dom_a2
WEZEL 10 odbiorca dom_b1
WEZEL 11 odbiorca dom_b2

LINIA 0 0 3 NN
LINIA 1 1 3 NN
LINIA 2 2 3 SN
LINIA 3 3 4 SN
LINIA 4 3 5 SN
LINIA 5 3 6 SN
LINIA 6 4 7 nn
LINIA 7 5 8 nn
LINIA 8 5 9 nn
LINIA 9 6 10 nn
LINIA 10 6 11 nn
EOF

rm -rf logs
./bin/dyspozytor "$CONF" 0 &
pid=$!

# faza normalnej pracy (wszyscy odbiorcy otrzymuja pakiety), potem SIGUSR2 + awaria el_glowna_1
sleep 0.8
kill -USR2 $pid

# oczekiwanie na zarejestrowanie kaskadowego braku zasilania w obu odcietych osiedlach
sleep 2.2

kill -TERM $pid 2>/dev/null
wait $pid
kod=$?
rm -f "$CONF"

[ $kod -eq 0 ] || blad "dyspozytor zakonczony z kodem $kod"

grep -q "wyslano SIGUSR2" logs/dyspozytor.log || blad "dyspozytor nie rozeslal SIGUSR2"
grep -q "SIGUSR2: nagle zalamanie pogody" logs/farma_oze.log || blad "farma_oze nie zareagowala na SIGUSR2"
grep -q "AWARIA" logs/el_glowna_1.log || blad "el_glowna_1 nie weszla w stan awarii"
grep -q "DEFICYT MOCY" logs/gpz_region.log || blad "gpz_region nie wykryl deficytu mocy"
grep -q "ograniczenie dystrybucji do 1 z 3 linii" logs/gpz_region.log \
    || blad "gpz_region nie ograniczyl dystrybucji do 1 linii"

# szpital na pierwszym wyjsciu utrzymuje zasilanie
razem_szp=$(grep "razem pobrano" logs/szpital.log | tail -n 1 | awk '{print $NF}')
[ -n "$razem_szp" ] && [ "$razem_szp" -gt 0 ] || blad "szpital nie pobral energii"
if grep -q "utrata zasilania" logs/szpital.log; then
    blad "priorytetowy odbiorca (szpital) stracil zasilanie"
fi

# domy w odcietych fragmentach sieci najpierw pobieraly energie, a potem zarejestrowaly blackout
for dom in dom_a1 dom_a2 dom_b1 dom_b2; do
    razem=$(grep "razem pobrano" "logs/${dom}.log" | tail -n 1 | awk '{print $NF}')
    [ -n "$razem" ] && [ "$razem" -gt 0 ] || blad "${dom} nic nie pobral przed blackoutem"
    grep -q "utrata zasilania" "logs/${dom}.log" || blad "${dom} nie zarejestrowal blackoutu"
done

if pgrep -f "bin/(elektrownia|oze|stacja|odbiorca|gmina|monter|kasa)" > /dev/null; then
    blad "zostaly procesy potomne"
fi
bash scripts/check_ipc.sh || blad "zostaly zasoby IPC"

echo "test2 (deficyt mocy i blackout) OK"
