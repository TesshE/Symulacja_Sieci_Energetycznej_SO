#!/usr/bin/env bash
# test 4: wielowatkowe oswietlenie uliczne gminy (10 lamp w szeregu),
# przerwanie ciaglosci w 4. lampie oraz rachunek zbiorczy dla samorzadu

cd "$(dirname "$0")/.." || exit 1

CONF="/tmp/test4_lampy_$$.conf"

blad() {
    rm -f "$CONF"
    echo "BLAD: $1"
    exit 1
}

make -s all || blad "kompilacja"

cat > "$CONF" << 'EOF'
MONTERZY 1
WEZEL 0 elektrownia el_glowna 10
WEZEL 1 gpz gpz_centrum
WEZEL 2 trafo trafo_gmina
WEZEL 3 gmina gmina_1 10 -4

LINIA 0 0 1 NN
LINIA 1 1 2 SN
LINIA 2 2 3 nn
EOF

rm -rf logs
./bin/dyspozytor "$CONF" 3 || blad "dyspozytor zakonczony z bledem"
rm -f "$CONF"

grep -q "start gminy: 10 lamp ulicznych w szeregu" logs/gmina_1.log \
    || blad "gmina nie uruchomila 10 watkow lamp"

# lampy 1..3 musza dzialac i naliczac zuzycie
for nr in 1 2 3; do
    z=$(grep "podsumowanie lampy ${nr}:" logs/gmina_1.log | awk '{print $NF}')
    if [ -z "$z" ] || [ "$z" -le 0 ]; then
        blad "lampa ${nr} nie naliczyla zuzycia (z='$z')"
    fi
done

# lampy 4..10 musza zarejestrowac brak zasilania i miec zerowe zuzycie
for nr in 4 5 6 7 8 9 10; do
    grep -q "lampa ${nr}: brak zasilania" logs/gmina_1.log \
        || blad "watek lampy ${nr} nie zarejestrowal braku zasilania"
    z=$(grep "podsumowanie lampy ${nr}:" logs/gmina_1.log | awk '{print $NF}')
    [ "$z" = "0" ] || blad "lampa ${nr} za przerwa naliczyla zuzycie ($z)"
done

# rachunek zbiorczy dla gminy
grep -q "rachunek dla gmina_1" logs/kasa.log || blad "kasa nie wystawila rachunku dla gminy"
grep -q "otrzymano rachunek zbiorczy" logs/gmina_1.log || blad "gmina nie odebrala rachunku zbiorczego"
grep -q "oplacono rachunek zbiorczy" logs/gmina_1.log || blad "gmina nie oplacila rachunku zbiorczego"

if pgrep -f "bin/(elektrownia|oze|stacja|odbiorca|gmina|monter|kasa)" > /dev/null; then
    blad "zostaly procesy potomne"
fi
bash scripts/check_ipc.sh || blad "zostaly zasoby IPC"

echo "test4 (watki lamp i gmina) OK"
