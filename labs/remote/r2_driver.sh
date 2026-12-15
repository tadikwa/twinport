#!/bin/bash
# Follows the showcase output ($1) and drives the remote client for scenario remote-r2: stills of the game and client
# region (never the whole monitor), then a disconnection while P2 holds a stick, then a reconnection.
OUT="$1"; RUN="$2"; PY="$3"; HERE="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$RUN/proof"
still() { ffmpeg -hide_banner -loglevel error -y -f gdigrab -framerate 1 -offset_x 1600 -offset_y 0 -video_size 3520x1440 -i desktop -frames:v 1 "$RUN/proof/$1.png"; echo "$(date -u +%T.%3N) still $1"; }
client() { (cd "$HERE" && "$PY" -u client.py --profile .local/client/hosts.json --address 192.168.1.215:8786 \
    --invitation .local/host/invitation.txt --join --win --pad 1 --background-input --geometry 1700x980+3410+200 --topmost \
    >> "$RUN/client.log" 2>&1 & echo $! > "$RUN/client.pid"); }
wait_for() { until grep -q "$1" "$OUT" 2>/dev/null; do sleep 0.2; done; echo "$(date -u +%T.%3N) seen $1"; }
client
wait_for "clip still-both"; sleep 10; still still-both
wait_for "clip p2-moves"; sleep 12; still p2-moves
wait_for "clip p1-moves"; sleep 12; still p1-moves
wait_for "clip disconnect"; sleep 3; still before-cut
# the venv python is a launcher with a child interpreter: kill the whole Windows tree, not only the bash pid (R2 left it running)
sleep 2; taskkill //T //F //PID "$(cat /proc/"$(cat "$RUN/client.pid")"/winpid)" >> "$RUN/driver.log" 2>&1
echo "$(date -u +%T.%3N) client killed"; sleep 2; still cut
sleep 6; client; echo "$(date -u +%T.%3N) client started again"; sleep 6; still reconnected
wait_for "clip after"; sleep 3; still after
wait_for "clip after end"; taskkill //T //F //PID "$(cat /proc/"$(cat "$RUN/client.pid")"/winpid)" >> "$RUN/driver.log" 2>&1
echo "$(date -u +%T.%3N) driver done"
