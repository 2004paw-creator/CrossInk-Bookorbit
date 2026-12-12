#pragma once

#include <cstdint>
#include <memory>

#include "ChessBoardView.h"
#include "activities/Activity.h"
#include "games/ChessEngine.h"
#include "games/ChessGame.h"
#include "games/GameRandom.h"

// Chess against the computer, eight levels. A game in progress is saved to
// the SD card after every move and offered again next time ("Continue game").
// Setup: the side buttons pick a row, Left/Right change it, Confirm starts.
// Play: see ChessBoardView; Back opens the game menu.
class ChessActivity final : public Activity {
 public:
  ChessActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class Screen : uint8_t { Setup, Play, Menu, Over };
  enum class SetupRow : uint8_t { Continue, Level, Color, Start };
  enum class MenuItem : uint8_t { Resume, TakeBack, Flip, Resign, NewGame, Exit };
  enum class ColorChoice : uint8_t { White, Black, Random };

  void loopSetup();
  void loopPlay();
  void loopMenu();
  void startNewGame();
  void continueSavedGame();
  void afterMove();
  void startEngine();
  void stopEngine();
  void takeBack();
  void endGame(games::chess::Result result, bool resigned);

  bool loadSaved();
  void save(bool active);
  void clearSave();

  void renderSetup();
  void renderPlay();
  void renderMenu();
  const char* statusText(char* buf, size_t size) const;
  int menuItems(MenuItem* out) const;

  std::unique_ptr<games::chess::Game> game;
  std::unique_ptr<games::chess::Game> saved;  // loaded at start, for "Continue game"
  std::unique_ptr<games::chess::Engine> engine;
  ChessBoardView board;
  games::Rng rng;

  Screen screen = Screen::Setup;
  int setupRow = 0;
  int menuIndex = 0;
  int level = 3;
  int savedLevel = 3;
  ColorChoice colorChoice = ColorChoice::White;
  uint8_t humanColor = games::chess::WHITE;
  uint8_t savedHumanColor = games::chess::WHITE;
  bool hasSaved = false;
  bool thinking = false;
  bool resigned = false;
  games::chess::Result result = games::chess::Result::Ongoing;
  bool fullRefresh = true;
  int updatesSinceFull = 0;
};
