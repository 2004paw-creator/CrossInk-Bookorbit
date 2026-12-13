#pragma once

// The built-in chess puzzles (src/games/ChessPuzzleData.h, from the Lichess
// puzzle database) and the player's puzzle rating.

#include <cstdint>

#include "Chess.h"

namespace games::chess::puzzles {

constexpr int MAX_MOVES = 7;

struct Puzzle {
  Position start;         // before the opponent's setup move
  Move moves[MAX_MOVES];  // coordinates only; flags are found when played
  int moveCount = 0;
  int rating = 0;
  uint8_t theme = 0;
};

int count();
int ratingAt(int index);
bool load(int index, Puzzle& out);
// Index of the hint string for a theme (an StrId value is looked up by the UI).
uint8_t themeOf(int index);

// The player's rating after a puzzle: Elo against the puzzle's rating, with
// bigger steps for the first games so a new rating settles quickly.
int updateRating(int playerRating, int puzzleRating, bool solved, int gamesPlayed);

// Picks an unseen puzzle near `rating` (widening the band until one is
// found); `seen` is a bitset over count() puzzles. Returns -1 if none.
int pick(int rating, const uint8_t* seen, uint32_t random);

}  // namespace games::chess::puzzles
