#pragma once

#include <cstdint>

#include "activities/Activity.h"
#include "games/HoldemEngine.h"

// Texas Hold'em against three computer players. On your turn Left/Right pick Fold,
// Check/Call, Raise or All-in, the side buttons size the raise, Confirm plays it. The
// computer players act one at a time, a moment apart, so each move can be seen.
class HoldemActivity final : public Activity {
 public:
  HoldemActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  static constexpr int ACTION_COUNT = 4;
  static constexpr uint32_t BOT_DELAY_MS = 900;

  void startHand();
  void playSelected();
  void resetRaise();
  void drawSeatRow(int seat, int y, int width);
  void drawYou(int y, int width);

  games::holdem::Engine game;
  int selectedAction = 1;  // Check/Call
  int raiseTo = 0;
  uint32_t lastBotStep = 0;
  bool fullRefresh = true;
};
