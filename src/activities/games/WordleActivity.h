#pragma once

#include <I18n.h>

#include "activities/Activity.h"
#include "games/GameRandom.h"
#include "games/WordleLogic.h"

// Wordle with the reader's buttons: an on-screen keyboard, Left/Right to move along it,
// the side buttons to change row, Confirm to type, Back to erase (or leave).
class WordleActivity final : public Activity {
 public:
  WordleActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  static constexpr int KEY_ROWS = 3;

  void newGame();
  void typeKey();
  void submit();
  int rowLength(int row) const;
  // The key under the cursor: a letter, or '<' (erase) / '>' (enter).
  char keyAt(int row, int column) const;

  games::Rng rng;
  char answer[games::wordle::WORD_LENGTH + 1] = {};
  char guesses[games::wordle::MAX_GUESSES][games::wordle::WORD_LENGTH + 1] = {};
  games::wordle::Mark marks[games::wordle::MAX_GUESSES][games::wordle::WORD_LENGTH] = {};
  games::wordle::Keyboard keyboard;
  int guessCount = 0;  // submitted guesses
  int typed = 0;       // letters in the current guess
  bool won = false;
  bool over = false;
  StrId message = StrId::STR_NONE_OPT;
  bool hasMessage = false;
  int cursorRow = 0;
  int cursorColumn = 0;
  bool fullRefresh = true;
};
