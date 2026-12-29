#!/usr/bin/env bash
# test 3: cykl rozliczeniowy (SIGUSR1), wstrzymanie platnosci przez dluznika,
# odlaczenie przez montera, splata zaleglosci i ponowne podlaczenie

cd "$(dirname "$0")/.." || exit 1

CONF="/tmp/test3_biling_$$.conf"

blad() {
    rm -f "$CONF"
    echo "BLAD: $1"
    exit 1
}

make -s all || blad "kompilacja"

cat > "$CONF" << 'EOF'
MONTERZY 2
WEZEL 0 elektrownia el_glowna 15
WEZEL 1 gpz gpz_centrum
WEZEL 2 trafo trafo_osiedle
WEZEL 3 odbiorca dom_dluznik -1
WEZEL 4 odbiorca dom_uczciwy 0

LINIA 0 0 1 NN
LINIA 1 1 2 SN
LINIA 2 2 3 nn
LINIA 3 2 4 nn
EOF

rm -rf logs
./bin/dyspozytor "$CONF" 0 &
pid=$!

# czas na naliczenie zuzycia przed wyzwoleniem SIGUSR1
sleep 0.7
kill -USR1 $pid

# oczekiwanie na pelny cykl: rachunek -> termin -> odciecie -> wplata -> podlaczenie -> powrot pradu
udalo_sie=0
for _ in $(seq 1 80); do
    if grep -q "zasilanie wrocilo" logs/dom_dluznik.log 2>/dev/null; then
        udalo_sie=1
        break
    fi
    sleep 0.05
done

kill -TERM $pid 2>/dev/null
wait $pid
kod=$?
rm -f "$CONF"

[ $kod -eq 0 ] || blad "dyspozytor zakonczony z kodem $kod"
[ $udalo_sie -eq 1 ] || blad "dluznik nie odzyskal zasilania po splacie dlugu"

# uczciwy odbiorca zaplacil w terminie i nie stracil pradu
grep -q "zaplata w terminie" logs/dom_uczciwy.log || blad "dom_uczciwy nie zaplacil w terminie"
if grep -q "utrata zasilania" logs/dom_uczciwy.log; then
    blad "dom_uczciwy stracil zasilanie"
fi

# przebieg windykacji dla dluznika
grep -q "wstrzymano platnosc" logs/dom_dluznik.log || blad "brak wstrzymania platnosci"
grep -q "utrata zasilania (odciecie za zaleglosci)" logs/dom_dluznik.log \
    || blad "dluznik nie odnotowal odciecia za zaleglosci"
grep -q "oplacono naleznosc" logs/dom_dluznik.log || blad "dluznik nie uregulowal naleznosci"
grep -q "brak wplaty w terminie od dom_dluznik" logs/kasa.log || blad "kasa nie zlecila odlaczenia"
grep -q "splata zadluzenia dom_dluznik" logs/kasa.log || blad "kasa nie zlecila podlaczenia"
grep -q "odlaczono dluznika 3 (dom_dluznik)" logs/monter_*.log || blad "monter nie odlaczyl dluznika"
grep -q "ponownie podlaczono odbiorce 3 (dom_dluznik)" logs/monter_*.log \
    || blad "monter nie podlaczyl odbiorcy po splacie"

# odciecie dluznika nie moze byc traktowane przez dyspozytora jako awaria sieci
if grep -q "lokalizacja: awaria" logs/dyspozytor.log; then
    blad "dyspozytor pomylil odciecie dluznika z awaria sieci"
fi

if pgrep -f "bin/(elektrownia|oze|stacja|odbiorca|gmina|monter|kasa)" > /dev/null; then
    blad "zostaly procesy potomne"
fi
bash scripts/check_ipc.sh || blad "zostaly zasoby IPC"

echo "test3 (biling i windykacja) OK"
