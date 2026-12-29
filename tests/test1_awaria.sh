#!/usr/bin/env bash
# test 1: topologia promieniowa (awaria trafo z 5 domami + naprawa wg priorytetu)
# oraz topologia pierscieniowa SN (przelaczenie zasilania z drugiej strony petli)

cd "$(dirname "$0")/.." || exit 1

CONF_RAD="/tmp/test1_radial_$$.conf"
CONF_RING="/tmp/test1_ring_$$.conf"

blad() {
    rm -f "$CONF_RAD" "$CONF_RING"
    echo "BLAD: $1"
    exit 1
}

make -s all || blad "kompilacja"

# sprawdzenie priorytetow msgrcv (-PRIO_MAX): oczekiwana kolejnosc 1, 2, 3, 4, 5
kolejnosc=$(./bin/exp_prio_demo | awk -F'[= ]' '{print $3}' | tr '\n' ' ')
[ "$kolejnosc" = "1 2 3 4 5 " ] || blad "niepoprawna kolejnosc priorytetow: '$kolejnosc'"

# czesc 1: siec promieniowa (awaria trafo_1 zasilajacego 5 domow)
cat > "$CONF_RAD" << 'EOF'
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
./bin/dyspozytor "$CONF_RAD" 4 || blad "dyspozytor (czesc promieniowa)"
rm -f "$CONF_RAD"

grep -q "lokalizacja: awaria wezla 2 (trafo_1, trafo)" logs/dyspozytor.log \
    || blad "dyspozytor nie zlokalizowal trafo_1"
if grep -q "lokalizacja: awaria wezla [45678]" logs/dyspozytor.log; then
    blad "dyspozytor wyslal ekipy do pojedynczych domow zamiast do trafo_1"
fi
grep -q "zlecenie dla montera: napraw wezel 2 (trafo_1), priorytet 3 (SN)" logs/dyspozytor.log \
    || blad "brak zlecenia z priorytetem SN dla trafo_1"
grep -q "naprawiono wezel 2 (trafo_1)" logs/monter_*.log \
    || blad "monter nie naprawil trafo_1"

for nr in 1 2 3 4 5; do
    grep -q "utrata zasilania" "logs/dom_${nr}.log" || blad "dom_${nr} nie wykryl awarii"
    grep -q "zasilanie wrocilo" "logs/dom_${nr}.log" || blad "dom_${nr} nie odzyskal zasilania"
done
if grep -q "utrata zasilania" logs/dom_6.log; then
    blad "dom_6 pod sprawnym trafo_2 stracil zasilanie"
fi
bash scripts/check_ipc.sh || blad "zostaly zasoby IPC po czesci promieniowej"

# czesc 2: pierscien SN (trwala awaria odcinka odc_sn -> przelaczenie z drugiej strony petli)
sed 's/^WEZEL 3 trafo odc_sn$/WEZEL 3 trafo odc_sn 0 10000/' config/siec_pierscien.conf > "$CONF_RING"

rm -rf logs
./bin/dyspozytor "$CONF_RING" 3 || blad "dyspozytor (czesc pierscieniowa)"
rm -f "$CONF_RING"

grep -q "lokalizacja: awaria wezla 3 (odc_sn, trafo)" logs/dyspozytor.log \
    || blad "dyspozytor nie wskazal uszkodzonego odcinka pierscienia odc_sn"
grep -q "pierscien SN: zamknieto zasilanie rezerwowe 5 (gpz_miasto -> trafo_p3)" logs/dyspozytor.log \
    || blad "brak przelaczenia zasilania rezerwowego gpz_miasto -> trafo_p3"
grep -q "pierscien SN: zamknieto zasilanie rezerwowe 6 (trafo_p3 -> trafo_p2)" logs/dyspozytor.log \
    || blad "brak przelaczenia odcinka rezerwowego trafo_p3 -> trafo_p2"

# dom_p1 przed miejscem uszkodzenia dziala bez przerwy, a domy p2..p5 odzyskuja prad z drugiej strony petli
if grep -q "utrata zasilania" logs/dom_p1.log; then
    blad "dom_p1 przed uszkodzonym odcinkiem stracil zasilanie"
fi
for nr in 2 3 4 5; do
    grep -q "utrata zasilania" "logs/dom_p${nr}.log" || blad "dom_p${nr} nie wykryl przerwy przed przelaczeniem"
    grep -q "zasilanie wrocilo" "logs/dom_p${nr}.log" || blad "dom_p${nr} nie odzyskal pradu po przelaczeniu pierscienia"
done

if pgrep -f "bin/(elektrownia|oze|stacja|odbiorca|gmina|monter|kasa)" > /dev/null; then
    blad "zostaly procesy potomne"
fi
bash scripts/check_ipc.sh || blad "zostaly zasoby IPC po czesci pierscieniowej"

echo "test1 (promieniowy + pierscien SN) OK"
