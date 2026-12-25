#!/bin/sh
# Tests the parts that don't need a DSi, with memory checks on. Needs gcc, ffmpeg, Pillow and mutagen.
set -e
cd "$(dirname "$0")/.."
PY=${PYTHON:-python3}
[ -d tests/nitrofs/music ] || "$PY" tests/make_songs.py
mkdir -p build
CC="gcc -g -O1 -fwrapv -w"
$CC -fsanitize=address,undefined -fno-sanitize=shift -fno-sanitize-recover=undefined -o build/check \
    tests/host/check.c source/decoder.c source/tags.c source/queue.c source/image.arm.c source/ui.arm.c \
    source/assets.c source/helix/*.c -lm & a=$!
$CC -fsanitize=address -Itests/host -o build/sound \
    tests/host/sound.c source/audio.c source/decoder.c source/helix/*.c -lm & b=$!
wait $a; wait $b

# These don't depend on each other: run them side by side, four at a time
{
    for part in basics decode seek; do printf '%s\0' "$PY tests/check.py build/check $part"; done
    for n in 0 1 2; do printf '%s\0' "$PY tests/check.py build/check fuzz $n"; done
    for song in tests/nitrofs/music/0[1-6]*; do printf '%s\0' "build/sound '$song'"; done
} | xargs -0 -P 4 -I{} sh -c '{}'
