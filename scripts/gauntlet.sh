#!/bin/bash
# Rating gauntlet: an Aurora binary against Stockfish limited with UCI_Elo, which Stockfish calibrates to
# CCRL Blitz ratings (1320-3190). Gives Aurora an approximate rating on a public scale, unlike self-play SPRTs.
#
# Usage: scripts/gauntlet.sh <aurora.exe> [games per opponent] [concurrency] [anchors...]
#   e.g. scripts/gauntlet.sh build-speed/aurora-1.1.0-windows-x86-64-v3.exe 200 10 2800 3000 3190
# Then:  python scripts/gauntlet_rating.py results/gauntlet-<name>/log.txt
set -euo pipefail

AURORA=$(cygpath -w "$(realpath "$1")")
NAME=$(basename "$1" .exe)
GAMES=${2:-200}
CONCURRENCY=${3:-10}
shift $(( $# < 3 ? $# : 3 ))
if [ $# -gt 0 ]; then ANCHORS=("$@"); else ANCHORS=(2800 3000 3190); fi

FASTCHESS=${FASTCHESS:-D:/Misc_Projects/OpenBench/Client/fastchess-ob.exe}
STOCKFISH=${STOCKFISH:-D:/Misc_Projects/Stockfish/stockfish-windows-x86-64-avx2.exe}
BOOK=${BOOK:-D:/Misc_Projects/OpenBench/Client/Books/UHO_Lichess_4852_v1.epd}
TC=${TC:-10+0.1}

OUT=results/gauntlet-$NAME
mkdir -p "$OUT"

ENGINES=(-engine "cmd=$AURORA" name=Aurora)
for elo in "${ANCHORS[@]}"; do
    ENGINES+=(-engine "cmd=$STOCKFISH" "name=SF-$elo" option.UCI_LimitStrength=true "option.UCI_Elo=$elo")
done

# Run inside the results folder: fastchess saves its resumable state there as config.json when stopped.
cd "$OUT"
"$FASTCHESS" "${ENGINES[@]}" \
    -each proto=uci "tc=$TC" option.Threads=1 option.Hash=16 \
    -tournament gauntlet -seeds 1 -rounds $((GAMES / 2)) -games 2 -repeat -concurrency "$CONCURRENCY" \
    -openings "file=$BOOK" format=epd order=random \
    -pgnout file=games.pgn -recover 2>&1 | tee log.txt
