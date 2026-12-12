#include "ChessWorker.h"

#include <Logging.h>

ChessWorker& ChessWorker::instance() {
  static ChessWorker worker;
  return worker;
}

bool ChessWorker::start(games::chess::Engine& engine, const games::chess::Position& position,
                        const uint64_t* history, const int historyCount, const games::chess::SearchLimits& limits,
                        const uint64_t seed) {
  if (busy()) {
    LOG_ERR("CHESS", "Engine is already thinking");
    return false;
  }
  if (task_ == nullptr) {
#if defined(configNUM_CORES) && configNUM_CORES > 1
    constexpr BaseType_t core = 1;  // with the loop and render tasks, away from CPU 0's idle watchdog
#else
    constexpr BaseType_t core = 0;
#endif
    if (xTaskCreatePinnedToCore(&taskEntry, "ChessEngine", STACK_BYTES, this, 1, &task_, core) != pdPASS ||
        task_ == nullptr) {
      task_ = nullptr;
      LOG_ERR("CHESS", "Cannot start the engine task");
      return false;
    }
  }
  engine_ = &engine;
  position_ = position;
  history_ = history;
  historyCount_ = historyCount;
  limits_ = limits;
  rng_.reseed(seed);
  hasResult_ = false;
  cancel_.store(false, std::memory_order_release);
  busy_.store(true, std::memory_order_release);
  xTaskNotify(task_, 1, eIncrement);
  return true;
}

games::chess::Move ChessWorker::takeResult() {
  hasResult_ = false;
  return result_;
}

void ChessWorker::cancelAndWait() {
  cancel_.store(true, std::memory_order_release);
  while (busy()) vTaskDelay(1);
  hasResult_ = false;
}

void ChessWorker::taskEntry(void* context) { static_cast<ChessWorker*>(context)->run(); }

void ChessWorker::run() {
  while (true) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    if (!busy()) continue;
    result_ = engine_->think(position_, history_, historyCount_, limits_, rng_);
    hasResult_ = !cancelled();
    busy_.store(false, std::memory_order_release);
  }
}
