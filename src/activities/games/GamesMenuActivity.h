#pragma once

#include "activities/Activity.h"

// Home > Games: the list of built-in games. Back returns Home.
class GamesMenuActivity final : public Activity {
 public:
  GamesMenuActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("Games", renderer, mappedInput) {}

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  void open(int index);
  int selected = 0;
};
