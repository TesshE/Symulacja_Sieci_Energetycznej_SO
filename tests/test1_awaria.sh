#!/usr/bin/env bash
# test 1 (czesc promieniowa): awaria stacji trafo zasilajacej 5 domow,
# priorytety kolejki zlecen i naprawa przez montera z powrotem zasilania

cd "$(dirname "$0")/.." || exit 1

CONF="/tmp/test1_radial_$$.conf"

blad() {
    rm -f "$CONF"
    echo "BLAD: $1"
    exit 1
}

make -s all || blad "kompilacja"

# sprawdzenie priorytetow msgrcv (-PRIO_MAX): musi wyjsc 1, 2, 3, 4, 5
kolejnosc=$(./bin/exp_prio_demo | awk -F'[= ]' '{print $3}' | tr '\n' ' ')
[ "$kolejnosc" = "1 2 3 4 5 " ] || blad "zla kolejnosc priorytetow: '$kolejnosc'"

cat > "$CONF" << 'EOF'
MONTERZY 2
WEZEL 0 elektrownia el_glowna 20
WEZEL 1 gpz gpz_centrum
WEZEL 2 trafo trafo_1 0 -4
WEZEL 3 trafo trafo_2
WEZEL 4 odbiorca dom_1
WEZEL 5 odbiorca dom_2
WEZEL 6 odbiorca dom_3
WEZEL 7 odbiorca dom_4
WEZEL 8 odbiorca dom_5
WEZEL 9 odbiorca dom_6

LINIA 0 0 1 NN
LINIA 1 1 2 SN
LINIA 2 1 3 SN
LINIA 3 2 4 nn
LINIA 4 2 5 nn
LINIA 5 2 6 nn
LINIA 6 2 7 nn
LINIA 7 2 8 nn
LINIA 8 3 9 nn
EOF

rm -rf logs
./bin/dyspozytor "$CONF" 4 || blad "dyspozytor zakonczyl sie z bledem"
rm -f "$CONF"

# dyspozytor ma wskazac trafo_1 (wezel 2), a nie 5 pojedynczych domow
grep -q "lokalizacja: awaria wezla 2 (trafo_1, trafo)" logs/dyspozytor.log \
    || blad "dyspozytor nie zlokalizowal trafo_1"
if grep -q "lokalizacja: awaria wezla [45678]" logs/dyspozytor.log; then
    blad "dyspozytor wyslal ekipy do pojedynczych domow zamiast do trafo_1"
fi
grep -q "zlecenie dla montera: napraw wezel 2 (trafo_1), priorytet 3 (SN)" logs/dyspozytor.log \
    || blad "brak zlecenia z priorytetem SN dla trafo_1"

# monter naprawil trafo_1, a wszystkim 5 domom wrocil prad
grep -q "naprawiono wezel 2 (trafo_1)" logs/monter_*.log \
    || blad "monter nie naprawil trafo_1"

for nr in 1 2 3 4 5; do
    grep -q "utrata zasilania" "logs/dom_${nr}.log" || blad "dom_${nr} nie wykryl awarii"
    grep -q "zasilanie wrocilo" "logs/dom_${nr}.log" || blad "dom_${nr} nie odzyskal zasilania"
done

# dom_6 pod sprawnym trafo_2 caly czas mial prad
if grep -q "utrata zasilania" logs/dom_6.log; then
    blad "dom_6 pod sprawnym trafo_2 stracil zasilanie"
fi

if pgrep -f "bin/(elektrownia|oze|stacja|odbiorca|gmina|monter|kasa)" > /dev/null; then
    blad "zostaly procesy potomne"
fi
bash scripts/check_ipc.sh || blad "zostaly zasoby IPC"

echo "test1 (promieniowy + monter) OK"
