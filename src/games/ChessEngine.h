#pragma once

// A small alpha-beta chess engine for the Games menu: iterative deepening,
// quiescence search, a transposition table, killer and history move ordering,
// and a piece-square evaluation. Strength is set by depth, node and time
// limits, and at the lower levels by random noise on the root moves.

#include <cstdint>

#include "Chess.h"
#include "GameRandom.h"

namespace games::chess {

struct SearchLimits {
  int maxDepth = 4;
  uint32_t maxNodes = 0;   // 0 = no limit
  uint32_t maxMillis = 0;  // 0 = no limit
  int noise = 0;           // centipawns of random noise per root move (weak levels)
};

constexpr int MIN_LEVEL = 1;
constexpr int MAX_LEVEL = 8;
SearchLimits limitsForLevel(int level);

constexpr int SCORE_INFINITE = 32000;
constexpr int SCORE_MATE = 31000;

class Engine {
 public:
  // now() returns milliseconds; idle() is called every 1024 nodes so the
  // caller can yield or feed a watchdog; cancelled() stops the search early
  // (it then returns the best move found so far). Any of them may be null.
  struct Hooks {
    uint32_t (*now)(void* ctx) = nullptr;
    void (*idle)(void* ctx) = nullptr;
    bool (*cancelled)(void* ctx) = nullptr;
    void* ctx = nullptr;
  };

  explicit Engine(Hooks hooks);
  ~Engine();
  Engine(const Engine&) = delete;
  Engine& operator=(const Engine&) = delete;

  // history: hashes of the game's earlier positions, oldest first (only the
  // last 100 or so matter). Returns a null move when there is no legal move.
  Move think(const Position& position, const uint64_t* history, int historyCount, const SearchLimits& limits,
             Rng& rng);

  int lastScore() const { return lastScore_; }  // from the mover's side, centipawns
  int lastDepth() const { return lastDepth_; }
  uint32_t lastNodes() const { return nodes_; }

  // Static evaluation from the side to move, for tests.
  static int evaluate(const Position& position);

 private:
  static constexpr int STACK_MOVES = 2048;
  static constexpr int MAX_PLY = 32;
  static constexpr int PATH_CAPACITY = 128 + MAX_PLY;

  struct TTEntry {
    uint32_t key;
    int16_t score;
    uint8_t depth;
    uint8_t flag;
    Move move;
  };

  int search(int depth, int alpha, int beta, int ply);
  int quiesce(int alpha, int beta, int ply);
  void scoreMoves(int start, int count, const Move& ttMove, int ply);
  int pickNext(int from, int end);
  bool repeated() const;
  void poll();

  Hooks hooks_;
  Position pos_;
  Move moves_[STACK_MOVES];
  int32_t scores_[STACK_MOVES];
  int top_ = 0;
  uint64_t path_[PATH_CAPACITY];
  int pathLen_ = 0;
  Move killers_[MAX_PLY][2];
  int16_t history_[16][64];
  TTEntry* table_ = nullptr;  // optional; the engine works without it
  uint32_t tableMask_ = 0;

  uint32_t nodes_ = 0;
  uint32_t startMs_ = 0;
  SearchLimits limits_;
  bool stop_ = false;
  Move rootBest_;
  int lastScore_ = 0;
  int lastDepth_ = 0;
};

}  // namespace games::chess
