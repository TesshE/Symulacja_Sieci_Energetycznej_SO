#!/usr/bin/env bash
# sprawdza czy po uruchomieniu zostaly jakies zasoby IPC albo pliki w /tmp
# kod wyjscia 0 = czysto, 1 = cos zostalo
status=0

for kind in m s q; do   # pamiec dzielona, semafory, kolejki komunikatow
    out=$(ipcs -$kind | awk -v u="$USER" '$3==u')
    if [ -n "$out" ]; then
        echo "zostalo IPC (-$kind):"; echo "$out"; status=1
    fi
done

if compgen -G "/tmp/energia_*" > /dev/null; then
    echo "zostaly pliki w /tmp:"; ls -d /tmp/energia_*; status=1
fi

[ $status -eq 0 ] && echo "OK: IPC i /tmp czyste."
exit $status
