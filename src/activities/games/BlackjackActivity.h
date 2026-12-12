#pragma once

#include "activities/Activity.h"
#include "games/BlackjackEngine.h"

// Blackjack: Left/Right set the bet and Confirm deals; during a hand Left/Right pick
// Hit, Stand, Double or Split and Confirm plays it. Chips last for the session.
class BlackjackActivity final : public Activity {
 public:
  BlackjackActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  static constexpr int ACTION_COUNT = 4;
  void moveSelection(int delta);
  void drawHand(const games::blackjack::Hand& hand, int y, const char* label, bool hideHole, bool active,
                games::blackjack::Outcome outcome);

  games::blackjack::Engine game;
  int selectedAction = 0;
  bool fullRefresh = true;
};
