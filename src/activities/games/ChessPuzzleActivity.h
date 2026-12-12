#pragma once

#include <cstdint>
#include <memory>

#include "ChessBoardView.h"
#include "activities/Activity.h"
#include "games/ChessPuzzles.h"
#include "games/GameRandom.h"

// Chess puzzles from the Lichess puzzle database, matched to a puzzle rating
// that goes up when you solve one and down when you miss. The opponent's
// move that sets up each puzzle plays first; then find the best reply, and
// keep going until the line is finished. Moves are picked as in a game (see
// ChessBoardView). The rating, counts and which puzzles you have seen are
// kept on the SD card.
class ChessPuzzleActivity final : public Activity {
 public:
  ChessPuzzleActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class Phase : uint8_t { Setup, Solving, Opponent, Wrong, ShowSolution, Done, Menu, Empty };
  enum class Action : uint8_t { TryAgain, Solution, Next, Hint, Exit, Resume };

  void nextPuzzle();
  void playSolutionMove();
  void humanMoved(const games::chess::Move& move);
  void recordResult(bool solved);
  int actions(Action* out) const;
  void runAction(Action action);

  bool loadProgress();
  void saveProgress();

  void renderMenu();

  std::unique_ptr<games::chess::puzzles::Puzzle> puzzle;
  std::unique_ptr<uint8_t[]> seen;
  games::chess::Position pos;
  games::chess::Position wrongPos;
  games::chess::Move lastMove;
  games::chess::Move wrongMove;
  ChessBoardView board;
  games::Rng rng;

  Phase phase = Phase::Setup;
  Phase phaseBeforeMenu = Phase::Solving;
  int index = -1;
  int moveIndex = 0;
  uint8_t humanColor = games::chess::WHITE;
  bool failed = false;   // a wrong move or the solution was shown: counted as a miss
  bool counted = false;  // this puzzle's result is already in the rating
  bool showHint = false;
  int ratingChange = 0;
  uint32_t pendingAt = 0;
  int selectedAction = 0;

  int rating = 1200;
  int played = 0;
  int solvedCount = 0;

  bool fullRefresh = true;
  int updatesSinceFull = 0;
};
