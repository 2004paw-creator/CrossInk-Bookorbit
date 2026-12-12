#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>
#include <cstdint>

#include "games/ChessEngine.h"
#include "games/GameRandom.h"

// Runs the chess engine on its own FreeRTOS task. The search recurses a few
// dozen frames deep (each with an undo record and move-ordering state), which
// is more than the 8 KB Arduino loop stack should carry, and running it off
// the loop keeps the screen and buttons alive while the computer thinks.
//
// The task is created the first time a game needs it and then kept, idle on a
// notification, until the next restart (every deep sleep restarts the
// reader), so moves don't churn a 12 KB stack allocation each time.
class ChessWorker {
 public:
  static ChessWorker& instance();

  // Starts a search on a copy of the position. The engine and history must
  // outlive the search (until done() or after cancelAndWait()). Returns false
  // when the task could not be created or a search is already running.
  bool start(games::chess::Engine& engine, const games::chess::Position& position, const uint64_t* history,
             int historyCount, const games::chess::SearchLimits& limits, uint64_t seed);
  bool busy() const { return busy_.load(std::memory_order_acquire); }
  // True once a started search has finished and its move is ready.
  bool done() const { return !busy() && hasResult_; }
  games::chess::Move takeResult();
  // Stops a running search (within a millisecond or so) and waits for it.
  void cancelAndWait();

  // For the engine's hooks.
  bool cancelled() const { return cancel_.load(std::memory_order_acquire); }

 private:
  static constexpr uint32_t STACK_BYTES = 12288;
  static void taskEntry(void* context);
  void run();

  TaskHandle_t task_ = nullptr;
  std::atomic<bool> busy_{false};
  std::atomic<bool> cancel_{false};
  bool hasResult_ = false;

  games::chess::Engine* engine_ = nullptr;
  games::chess::Position position_;
  const uint64_t* history_ = nullptr;
  int historyCount_ = 0;
  games::chess::SearchLimits limits_;
  games::Rng rng_;
  games::chess::Move result_;
};
