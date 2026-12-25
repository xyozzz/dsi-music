#!/bin/sh
# Builds dsi-music.nds with Docker. Extra words go to make, for example: ./build.sh clean
set -e
cd "$(dirname "$0")"
docker run --rm --network none --cpus 2 -u "$(id -u):$(id -g)" -v "$PWD:/work" -w /work \
    --entrypoint make skylyrac/blocksds:slim-latest "$@"
if [ $# -eq 0 ]; then
    mkdir -p sdcard
    cp dsi-music.nds sdcard/
    echo "Built sdcard/dsi-music.nds"
fi
