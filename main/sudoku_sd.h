#pragma once

#include <stdint.h>

#include "sudoku_game.h"

namespace SudokuSd {

constexpr unsigned SLOT_COUNT = Sudoku::VARIANT_COUNT * 4;
constexpr unsigned slot(Sudoku::Variant variant, Sudoku::Difficulty difficulty)
{
    return static_cast<unsigned>(variant) * 4 + static_cast<unsigned>(difficulty);
}

// Puzzle counts per slot(variant, difficulty).
bool scan(uint32_t counts[SLOT_COUNT]);
bool changed();
bool hasSources();
bool needsScanNotice();
bool loadBlock(Sudoku::Variant variant, Sudoku::Difficulty difficulty, uint32_t block,
               char puzzles[Sudoku::BLOCK_SIZE][Sudoku::CELL_COUNT + 1], uint32_t &count);
inline bool loadBlock(Sudoku::Difficulty difficulty, uint32_t block,
                      char puzzles[Sudoku::BLOCK_SIZE][Sudoku::CELL_COUNT + 1], uint32_t &count)
{
    return loadBlock(Sudoku::Variant::CLASSIC, difficulty, block, puzzles, count);
}

} // namespace SudokuSd
