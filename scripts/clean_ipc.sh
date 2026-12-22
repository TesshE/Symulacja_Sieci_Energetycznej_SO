#!/usr/bin/env bash
# Awaryjne sprzatanie: usuwa WSZYSTKIE zasoby IPC biezacego uzytkownika
# oraz /tmp/energia_*. Uzywane po crashu symulacji.
for id in $(ipcs -m | awk -v u="$USER" '$3==u {print $2}'); do ipcrm -m "$id"; done
for id in $(ipcs -s | awk -v u="$USER" '$3==u {print $2}'); do ipcrm -s "$id"; done
for id in $(ipcs -q | awk -v u="$USER" '$3==u {print $2}'); do ipcrm -q "$id"; done
rm -rf /tmp/energia_*
echo "Posprzatane."
