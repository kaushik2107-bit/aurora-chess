"""Estimate Aurora's CCRL Blitz rating from a gauntlet PGN against UCI_Elo-limited Stockfish (scripts/gauntlet.sh).

Each anchor gives rating = anchor + Elo difference from the score; the estimates are combined weighted by their
inverse variance. Usage: python scripts/gauntlet_rating.py results/gauntlet-<name>/games.pgn
"""
import math
import re
import sys
from collections import defaultdict


def elo(score):
    score = min(max(score, 1e-3), 1 - 1e-3)
    return -400 * math.log10(1 / score - 1)


def main(path):
    text = open(path, encoding='utf-8', errors='replace').read()
    stats = defaultdict(lambda: [0, 0, 0])  # anchor -> wins, draws, losses (from Aurora's side)
    for game in re.split(r'\n(?=\[Event )', text):
        white = re.search(r'\[White "([^"]+)"\]', game)
        black = re.search(r'\[Black "([^"]+)"\]', game)
        result = re.search(r'\[Result "([^"]+)"\]', game)
        if not (white and black and result) or result.group(1) == '*':
            continue
        aurora_white = white.group(1) == 'Aurora'
        opponent = black.group(1) if aurora_white else white.group(1)
        anchor = int(opponent.split('-')[1])
        points = {'1-0': 1.0, '0-1': 0.0, '1/2-1/2': 0.5}[result.group(1)]
        if not aurora_white:
            points = 1 - points
        stats[anchor][0 if points == 1 else 1 if points == 0.5 else 2] += 1

    weighted, weights = 0.0, 0.0
    print('%-8s %6s %6s %6s %6s %7s %9s %10s' % ('Anchor', 'Games', 'W', 'D', 'L', 'Score', 'Elo diff', 'Estimate'))
    for anchor in sorted(stats):
        w, d, l = stats[anchor]
        n = w + d + l
        score = (w + d / 2) / n
        variance = (w * (1 - score) ** 2 + d * (0.5 - score) ** 2 + l * score ** 2) / n / n
        slope = 400 / math.log(10) / max(score * (1 - score), 1e-3)  # d(elo)/d(score)
        sigma = slope * math.sqrt(max(variance, 1e-6))
        diff = elo(score)
        print('%-8d %6d %6d %6d %6d %6.1f%% %+9.0f %6.0f +/-%3.0f' % (
            anchor, n, w, d, l, 100 * score, diff, anchor + diff, 1.96 * sigma))
        # Scores near 0% or 100% say little about the exact gap, and the variance above reflects that.
        weighted += (anchor + diff) / sigma ** 2
        weights += 1 / sigma ** 2
    if weights:
        print('\nCombined estimate: %.0f +/- %.0f (CCRL Blitz scale, 95%%)' % (weighted / weights, 1.96 / math.sqrt(weights)))


if __name__ == '__main__':
    main(sys.argv[1])
