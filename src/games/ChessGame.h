#pragma once

// One game of chess as a list of moves from the start position: playing,
// taking back, the result, and a one-line text form for saving.

#include <cstddef>
#include <cstdint>

#include "Chess.h"

namespace games::chess {

class Game {
 public:
  static constexpr int MAX_PLIES = 600;

  void reset();
  // Plays a legal move. Returns false for an illegal move or a full game.
  bool play(const Move& m);
  // Takes back the last `count` moves.
  void takeBack(int count);

  const Position& position() const { return pos_; }
  int plies() const { return count_; }
  const Move& move(int i) const { return moves_[i]; }
  Move lastMove() const { return count_ ? moves_[count_ - 1] : Move{}; }
  // Hashes of the positions before each move, for the engine's repetition check.
  const uint64_t* history() const { return hashes_; }

  Result result() const;

  // The moves in coordinate form, space separated ("e2e4 e7e5 g1f3").
  bool toText(char* out, size_t size) const;
  bool fromText(const char* text);

  // "12. Nf3 Nc6 13. O-O" for the last few moves, fitted to `size`.
  void recentSan(char* out, size_t size, int maxPlies) const;

 private:
  void replay(int plies);

  Position pos_;
  Move moves_[MAX_PLIES];
  uint64_t hashes_[MAX_PLIES] = {};
  int count_ = 0;
};

}  // namespace games::chess
