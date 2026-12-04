# Hitori

Hitori is a Pastimes puzzle on the S3_35B and P4_43 boards. Puzzles are generated on the
device, so there is no puzzle bank or SD import.

## Rules

- Tap a cell to cycle it: **shaded**, **circled** (kept unshaded) and **open**.
- No number may appear twice among the unshaded cells of a row or column.
- Shaded cells never touch by a side.
- All unshaded cells form one connected area.
- Only shade a number that is repeated by an unshaded cell in its row or column. The solver
  that guarantees a unique solution uses this rule, so a puzzle is solved when exactly the
  intended cells are shaded; circles and open cells both count as unshaded.

## Levels

| Level | Grid | Shaded cells |
|-------|------|--------------|
| Easy | 5x5 | about 20 % |
| Medium | 7x7 | about 22 % |
| Hard | 9x9 | about 22 % |
| Extreme | 9x9 | about 29 % |

Difficulty is the grid size and shading density, not a measured solving-technique rating.

## Controls

- Board: tap to cycle a cell.
- Undo (128 steps), Check (marks wrong shaded/circled cells until the next move), Pause.
- Show duplicates (`11`, toggle, off whenever the game screen opens): red numbers are repeated by
  another unshaded cell. It is not automatic so the puzzle is not made trivial.
- Hint (`?`): outlines a cell that differs from the solution (a wrongly shaded cell first, else one that
  must be shaded). Tapping Hint again within 5 s, without touching the board, fixes that cell (one undo
  step). Tapping the board, undo or waiting 5 s drops the outline.
- The header alternates between the title and level/elapsed time.
- The game is saved when leaving, pausing and every 30 s. A saved game is stored as level,
  seed and marks in NVS namespace `hitori`; the puzzle is regenerated from the seed.
  Starting a new puzzle asks before replacing an unfinished one.

## Generator (`main/hitori_game.cpp`)

1. A shuffled Latin square gives every row and column unique numbers.
2. Non-adjacent cells are chosen to be shaded while the unshaded cells stay connected.
3. Each shaded cell gets a number repeated by an unshaded cell in its row or column.
4. A backtracking solver with propagation (shaded cell makes neighbours unshaded, unshaded
   cell shades its repeats, connectivity pruning) counts solutions. Only puzzles with exactly
   one solution are kept; generation is deterministic for a given seed.

Host test: `tests/test_hitori.cpp` (rules of the planted solution, uniqueness, determinism,
game marks, undo, save/restore). It does not verify touch behavior or timing on hardware.

## Status

Not yet checked on a physical device. See [MULTI_BOARD_TODO.md](MULTI_BOARD_TODO.md).
