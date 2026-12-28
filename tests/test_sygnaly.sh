#!/usr/bin/env bash
# test: Ctrl+C (SIGINT) i SIGTERM w dyspozytorze maja zamknac wszystko i posprzatac
# uruchomienie: bash tests/test_sygnaly.sh

cd "$(dirname "$0")/.." || exit 1

blad() {
    echo "BLAD: $1"
    exit 1
}

make -s all || blad "kompilacja"

for sygnal in INT TERM; do
    rm -rf logs
    # czas 0 = dyspozytor dziala bez limitu, az dostanie sygnal
    ./bin/dyspozytor config/siec_mala.conf 0 &
    pid=$!
    sleep 2
    kill -$sygnal $pid
    wait $pid
    kod=$?
    [ $kod -eq 0 ] || blad "SIG$sygnal: dyspozytor skonczyl z kodem $kod"

    if pgrep -f "bin/(elektrownia|oze|stacja|odbiorca|gmina|monter|kasa)" > /dev/null; then
        blad "SIG$sygnal: zostaly procesy wezlow"
    fi
    bash scripts/check_ipc.sh || blad "SIG$sygnal: zostaly zasoby IPC"
    grep -q "koniec: razem pobrano" logs/dom_1.log || blad "SIG$sygnal: odbiorca nie zdazyl zalogowac konca"
    echo "SIG$sygnal OK"
done

echo "test sygnalow OK"
