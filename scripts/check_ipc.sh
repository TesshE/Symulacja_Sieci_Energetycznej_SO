#!/usr/bin/env bash
# Sprawdza, czy nie zostaly zasoby IPC ani pliki FIFO projektu.
# Kod wyjscia: 0 = czysto, 1 = sa pozostalosci.
status=0

for kind in m s q; do   # pamiec dzielona, semafory, kolejki komunikatow
    out=$(ipcs -$kind | awk -v u="$USER" '$3==u')
    if [ -n "$out" ]; then
        echo "POZOSTALOSCI IPC (-$kind):"; echo "$out"; status=1
    fi
done

if compgen -G "/tmp/energia_*" > /dev/null; then
    echo "POZOSTALOSCI w /tmp:"; ls -d /tmp/energia_*; status=1
fi

[ $status -eq 0 ] && echo "OK: IPC i /tmp czyste."
exit $status
