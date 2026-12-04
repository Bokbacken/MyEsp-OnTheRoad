#!/usr/bin/env python3
"""Generate Sudoku variant puzzle banks (X, Hyper/Windoku, Anti-Knight).

Every puzzle has exactly one solution under the variant's rules. Output is the
same line format the firmware reads for SD banks ("<12 hex> <81 digits> <rating>"),
written to <out>/<variant>/{easy,medium,hard,extreme}.txt, optionally also as the
flash bundle main/sudoku_variant_puzzles.h (first BLOCK_SIZE puzzles per bank).

The puzzles are produced by this script and are not derived from any third-party
data set, so they carry the repository's own licence.
"""

import argparse
import hashlib
import multiprocessing
import random
from pathlib import Path

VARIANTS = ("x", "hyper", "antiknight")
LEVELS = ("easy", "medium", "hard", "extreme")
ALL = 0x3FE
BLOCK_SIZE = 100


def hyper_region(cell):
    row, col = divmod(cell, 9)
    r = 0 if 1 <= row <= 3 else 1 if 5 <= row <= 7 else -1
    c = 0 if 1 <= col <= 3 else 1 if 5 <= col <= 7 else -1
    return -1 if r < 0 or c < 0 else r * 2 + c


def related(variant, a, b):
    if a == b:
        return False
    ra, ca = divmod(a, 9)
    rb, cb = divmod(b, 9)
    if ra == rb or ca == cb or (ra // 3 == rb // 3 and ca // 3 == cb // 3):
        return True
    if variant == "x":
        return (ra == ca and rb == cb) or (ra + ca == 8 and rb + cb == 8)
    if variant == "hyper":
        region = hyper_region(a)
        return region >= 0 and region == hyper_region(b)
    if variant == "antiknight":
        dr, dc = abs(ra - rb), abs(ca - cb)
        return (dr, dc) in ((1, 2), (2, 1))
    return False


class Rules:
    def __init__(self, variant):
        self.variant = variant
        self.peers = [[b for b in range(81) if related(variant, a, b)] for a in range(81)]
        units = [[r * 9 + c for c in range(9)] for r in range(9)]
        units += [[r * 9 + c for r in range(9)] for c in range(9)]
        units += [[(br * 3 + r) * 9 + bc * 3 + c for r in range(3) for c in range(3)]
                  for br in range(3) for bc in range(3)]
        if variant == "x":
            units.append([i * 10 for i in range(9)])
            units.append([i * 8 + 8 for i in range(9)])
        if variant == "hyper":
            for region in range(4):
                units.append([c for c in range(81) if hyper_region(c) == region])
        self.units = units


def place(rules, cells, cand, cell, digit):
    cells[cell] = digit
    cand[cell] = 0
    bit = ~(1 << digit)
    for peer in rules.peers[cell]:
        cand[peer] &= bit


def initial(rules, puzzle):
    cells = [0] * 81
    cand = [ALL] * 81
    for i, ch in enumerate(puzzle):
        digit = int(ch)
        if digit:
            if not cand[i] & (1 << digit) and cells[i] == 0:
                return None
            place(rules, cells, cand, i, digit)
    return cells, cand


def propagate(rules, cells, cand, hidden):
    """Apply singles until stuck. Returns (ok, used_hidden)."""
    used_hidden = False
    while True:
        progress = False
        for i in range(81):
            if cells[i]:
                continue
            c = cand[i]
            if not c:
                return False, used_hidden
            if c & (c - 1) == 0:
                place(rules, cells, cand, i, c.bit_length() - 1)
                progress = True
        if progress:
            continue
        if not hidden:
            return True, used_hidden
        for unit in rules.units:
            for digit in range(1, 10):
                bit = 1 << digit
                spots = [i for i in unit if not cells[i] and cand[i] & bit]
                if len(spots) == 1:
                    place(rules, cells, cand, spots[0], digit)
                    used_hidden = progress = True
        if not progress:
            return True, used_hidden


def logic_solves(rules, puzzle, hidden):
    state = initial(rules, puzzle)
    if state is None:
        return False
    cells, cand = state
    ok, _ = propagate(rules, cells, cand, hidden)
    return ok and all(cells)


def count_solutions(rules, puzzle, limit=2):
    """Returns (solutions up to limit, guess nodes)."""
    state = initial(rules, puzzle)
    if state is None:
        return 0, 0
    nodes = [0]

    def search(cells, cand):
        ok, _ = propagate(rules, cells, cand, True)
        if not ok:
            return 0
        best, best_count = -1, 10
        for i in range(81):
            if not cells[i]:
                n = bin(cand[i]).count("1")
                if n < best_count:
                    best, best_count = i, n
        if best < 0:
            return 1
        found = 0
        for digit in range(1, 10):
            if not cand[best] & (1 << digit):
                continue
            nodes[0] += 1
            c2, k2 = cells[:], cand[:]
            place(rules, c2, k2, best, digit)
            found += search(c2, k2)
            if found >= limit:
                break
        return found

    return search(*state), nodes[0]


def random_solution(rules, rng):
    cells, cand = [0] * 81, [ALL] * 81

    def fill(cells, cand):
        best, best_count = -1, 10
        for i in range(81):
            if not cells[i]:
                n = bin(cand[i]).count("1")
                if n < best_count:
                    best, best_count = i, n
                    if n == 0:
                        return None
        if best < 0:
            return cells
        digits = [d for d in range(1, 10) if cand[best] & (1 << d)]
        rng.shuffle(digits)
        for digit in digits:
            c2, k2 = cells[:], cand[:]
            place(rules, c2, k2, best, digit)
            result = fill(c2, k2)
            if result:
                return result
        return None

    return fill(cells, cand)


FLOORS = {"easy": 36, "medium": 28, "hard": 24, "extreme": 20}


def reduce_puzzle(rules, solution, rng, keeps, floor):
    puzzle = list(solution)
    order = list(range(81))
    rng.shuffle(order)
    clues = 81
    for cell in order:
        if clues <= floor:
            break
        saved = puzzle[cell]
        puzzle[cell] = 0
        if keeps("".join(map(str, puzzle))):
            clues -= 1
        else:
            puzzle[cell] = saved
    return "".join(map(str, puzzle))


def make(rules, rng, level):
    """Returns (puzzle, guess nodes) or None when the grade does not fit."""
    solution = random_solution(rules, rng)
    floor = FLOORS[level]
    if level == "easy":
        puzzle = reduce_puzzle(rules, solution, rng, lambda p: logic_solves(rules, p, False), floor)
        return puzzle, 0
    if level == "medium":
        puzzle = reduce_puzzle(rules, solution, rng, lambda p: logic_solves(rules, p, True), floor)
        return None if logic_solves(rules, puzzle, False) else (puzzle, 0)
    puzzle = reduce_puzzle(rules, solution, rng, lambda p: count_solutions(rules, p)[0] == 1, floor)
    singles = logic_solves(rules, puzzle, True)
    _, nodes = count_solutions(rules, puzzle)
    if level == "hard":
        return None if singles else (puzzle, nodes)
    return (puzzle, nodes) if nodes else None

def worker(args):
    variant, level, seed = args
    rules = Rules(variant)
    rng = random.Random(seed)
    while True:
        result = make(rules, rng, level)
        if result:
            return result[0], result[1]


def rating(level, nodes):
    base = LEVELS.index(level) + 1
    return f"{base + min(nodes, 99) / 100:.1f}" if level in ("hard", "extreme") else f"{base}.0"


def generate(variant, count, seed, jobs):
    banks = {}
    with multiprocessing.Pool(jobs) as pool:
        for level in LEVELS:
            seen, rows = set(), []
            serial = 0
            while len(rows) < count:
                batch = [(variant, level, f"{variant}/{level}/{seed}/{serial + i}")
                         for i in range(max(jobs * 2, 8))]
                serial += len(batch)
                for puzzle, nodes in pool.map(worker, batch):
                    if puzzle in seen or len(rows) >= count:
                        continue
                    seen.add(puzzle)
                    rows.append((puzzle, nodes))
            banks[level] = rows
            print(f"{variant}/{level}: {len(rows)}", flush=True)
    return banks


def write_banks(variant, banks, out):
    folder = Path(out) / variant
    folder.mkdir(parents=True, exist_ok=True)
    for level, rows in banks.items():
        lines = []
        for puzzle, nodes in rows:
            digest = hashlib.sha1(f"{variant}:{puzzle}".encode()).hexdigest()[:12]
            lines.append(f"{digest} {puzzle} {rating(level, nodes)}")
        (folder / f"{level}.txt").write_text("\n".join(lines) + "\n", newline="\n")


def write_header(all_banks, path):
    lines = [
        "// Generated by tools/generate_sudoku_variants.py. Do not edit by hand.",
        "#pragma once",
        "",
        "namespace Sudoku::detail {",
        "",
        "// [variant X, Hyper, Anti-Knight][difficulty][puzzle][81 givens + NUL]",
        f"inline constexpr char kVariantPuzzleGivens[3][4][{BLOCK_SIZE}][82] = {{",
    ]
    for variant in VARIANTS:
        lines.append("    {")
        for level in LEVELS:
            lines.append("        {")
            for puzzle, _ in all_banks[variant][level][:BLOCK_SIZE]:
                lines.append(f'            "{puzzle}",')
            lines.append("        },")
        lines.append("    },")
    lines += ["};", "", "} // namespace Sudoku::detail", ""]
    Path(path).write_text("\n".join(lines), newline="\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--variant", choices=VARIANTS + ("all",), default="all")
    parser.add_argument("--count", type=int, default=4 * BLOCK_SIZE, help="puzzles per difficulty; the first block is bundled in flash, the rest go to the SD files")
    parser.add_argument("--seed", default="otr-1")
    parser.add_argument("--jobs", type=int, default=multiprocessing.cpu_count())
    parser.add_argument("--out", default="sudoku_sd/otr/sudoku", help="directory for SD banks")
    parser.add_argument("--header", help="also write the flash bundle header (needs variant=all)")
    args = parser.parse_args()
    variants = VARIANTS if args.variant == "all" else (args.variant,)
    all_banks = {}
    for variant in variants:
        all_banks[variant] = generate(variant, args.count, args.seed, args.jobs)
        write_banks(variant, all_banks[variant], args.out)
    if args.header:
        if len(variants) != 3 or args.count < BLOCK_SIZE:
            parser.error("--header needs --variant all and --count >= %d" % BLOCK_SIZE)
        write_header(all_banks, args.header)


if __name__ == "__main__":
    main()
