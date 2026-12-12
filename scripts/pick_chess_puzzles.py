#!/usr/bin/env python3
"""Picks a balanced set of well-tested puzzles from the Lichess puzzle CSV.

    zstd -dc lichess_db_puzzle.csv.zst | python3 scripts/pick_chess_puzzles.py 2400 > picked.csv

Keeps puzzles with a settled rating (deviation <= 80), many plays and a high
popularity, at most 7 moves, then takes the same number from every 100-point
rating band so every player rating has puzzles near it.
"""
import csv
import random
import sys

TOTAL = int(sys.argv[1]) if len(sys.argv) > 1 else 2400
LOW, HIGH, STEP = 400, 2900, 100
MAX_MOVES = 7

reader = csv.reader(sys.stdin)
header = next(reader)
col = {name: i for i, name in enumerate(header)}
bands = {}
try:
    for row in reader:
        try:
            if len(row) < len(header) - 1:
                continue
            rating = int(row[col["Rating"]])
            if int(row[col["RatingDeviation"]]) > 80 or int(row[col["Popularity"]]) < 85:
                continue
            if int(row[col["NbPlays"]]) < 500:
                continue
            if len(row[col["Moves"]].split()) > MAX_MOVES:
                continue
        except (ValueError, IndexError):
            continue
        if rating < LOW or rating >= HIGH:
            continue
        bands.setdefault((rating - LOW) // STEP, []).append(row)
except csv.Error:
    pass  # a truncated download ends mid-row

rng = random.Random(2026)
count = (HIGH - LOW) // STEP
per_band = TOTAL // count
picked = []
leftovers = []
for b in range(count):
    rows = bands.get(b, [])
    rng.shuffle(rows)
    picked += rows[:per_band]
    leftovers += rows[per_band:]
# Fill up from the rest if some bands were short.
rng.shuffle(leftovers)
picked += leftovers[: max(0, TOTAL - len(picked))]

writer = csv.writer(sys.stdout)
writer.writerow(header)
for row in picked:
    writer.writerow(row)
print(f"picked {len(picked)} from {sum(len(v) for v in bands.values())} candidates", file=sys.stderr)
