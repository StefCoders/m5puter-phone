#!/bin/sh
# Renders every screen into sim/shots. Needs: cmake, SDL2, python3, and "pio pkg install" once.
set -e
cd "$(dirname "$0")/.."
cmake -B sim/build sim > /dev/null
cmake --build sim/build -j"$(nproc)"
sim/build/tests
rm -rf sim/shots; mkdir -p sim/shots/sd
cp -r sim/demo/calendar sim/demo/Notes sim/demo/phone sim/demo/Music sim/demo/Books sim/demo/totp sim/shots/sd/
python3 sim/demo/mock_server.py > /dev/null & server=$!
trap 'kill $server' EXIT
sleep 1
ASAN_OPTIONS=detect_leaks=0:replace_intrin=0 sim/build/sim sim/shots/sd sim/shots < sim/demo/script.txt
ls sim/shots/*.png | wc -l
