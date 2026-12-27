#!/usr/bin/env bash
# test lokalizacji awarii: test jednostkowy + dwa uruchomienia wieloprocesowe
# 1) awaria trafo_1 (3 domy bez pradu, 2 domy pod trafo_2 dzialaja) -> dyspozytor wskazuje trafo_1
# 2) awaria pojedynczego domu dom_1 -> dyspozytor wskazuje dom_1

cd "$(dirname "$0")/.." || exit 1

blad() {
    rm -f /tmp/energia_test_*.conf
    echo "BLAD: $1"
    exit 1
}

make -s all || blad "kompilacja"

./bin/exp_msg_demo > /dev/null || blad "exp_msg_demo"
./bin/exp_test_lokalizacja > /dev/null || blad "exp_test_lokalizacja"

CONF1="/tmp/energia_test_trafo.conf"
cat > "$CONF1" << 'EOF'
WEZEL 0 elektrownia el_glowna 10
WEZEL 1 gpz gpz_centrum
WEZEL 2 trafo trafo_1 0 10000
WEZEL 3 trafo trafo_2
WEZEL 4 odbiorca dom_1
WEZEL 5 odbiorca dom_2
WEZEL 6 odbiorca dom_3
WEZEL 7 odbiorca dom_4
WEZEL 8 odbiorca dom_5

LINIA 0 0 1 NN
LINIA 1 1 2 SN
LINIA 2 1 3 SN
LINIA 3 2 4 nn
LINIA 4 2 5 nn
LINIA 5 2 6 nn
LINIA 6 3 7 nn
LINIA 7 3 8 nn
EOF

rm -rf logs
./bin/dyspozytor "$CONF1" 2 || blad "dyspozytor (trafo_1)"
rm -f "$CONF1"

grep -q "lokalizacja: awaria wezla 2 (trafo_1, trafo)" logs/dyspozytor.log \
    || blad "dyspozytor nie wskazal trafo_1"
if grep -q "lokalizacja: awaria wezla [456]" logs/dyspozytor.log; then
    blad "dyspozytor blednie wskazal pojedyncze domy zamiast trafo_1"
fi
grep -q "utrata zasilania" logs/dom_1.log || blad "dom_1 nie wykryl braku pradu"
razem4=$(grep "razem pobrano" logs/dom_4.log | tail -n 1 | awk '{print $NF}')
[ -n "$razem4" ] && [ "$razem4" -gt 0 ] || blad "dom_4 pod sprawnym trafo_2 nic nie pobral"
bash scripts/check_ipc.sh || blad "zostaly zasoby IPC po tescie trafo_1"

CONF2="/tmp/energia_test_dom.conf"
cat > "$CONF2" << 'EOF'
WEZEL 0 elektrownia el_glowna 10
WEZEL 1 gpz gpz_centrum
WEZEL 2 trafo trafo_osiedle
WEZEL 3 odbiorca dom_1 0 10000
WEZEL 4 odbiorca dom_2
WEZEL 5 odbiorca dom_3

LINIA 0 0 1 NN
LINIA 1 1 2 SN
LINIA 2 2 3 nn
LINIA 3 2 4 nn
LINIA 4 2 5 nn
EOF

rm -rf logs
./bin/dyspozytor "$CONF2" 2 || blad "dyspozytor (dom_1)"
rm -f "$CONF2"

grep -q "lokalizacja: awaria wezla 3 (dom_1, odbiorca)" logs/dyspozytor.log \
    || blad "dyspozytor nie wskazal dom_1"
if grep -q "lokalizacja: awaria wezla 2" logs/dyspozytor.log; then
    blad "dyspozytor blednie wskazal trafo przy awarii jednego domu"
fi
bash scripts/check_ipc.sh || blad "zostaly zasoby IPC po tescie dom_1"

echo "test lokalizacji OK"
