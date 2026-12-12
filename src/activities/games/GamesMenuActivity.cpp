#include "GamesMenuActivity.h"

#include <I18n.h>
#include <Memory.h>

#include <memory>

#include "BlackjackActivity.h"
#include "ChessActivity.h"
#include "ChessPuzzleActivity.h"
#include "GameDraw.h"
#include "HoldemActivity.h"
#include "WordleActivity.h"
#include "fontIds.h"

namespace {
constexpr int GAME_COUNT = 5;
constexpr StrId NAMES[GAME_COUNT] = {StrId::STR_GAME_WORDLE, StrId::STR_GAME_CHESS, StrId::STR_GAME_PUZZLES,
                                     StrId::STR_GAME_HOLDEM, StrId::STR_GAME_BLACKJACK};
constexpr StrId DESCRIPTIONS[GAME_COUNT] = {StrId::STR_GAME_WORDLE_DESC, StrId::STR_GAME_CHESS_DESC,
                                            StrId::STR_GAME_PUZZLES_DESC, StrId::STR_GAME_HOLDEM_DESC,
                                            StrId::STR_GAME_BLACKJACK_DESC};
constexpr int ROW_HEIGHT = 84;
}  // namespace

void GamesMenuActivity::onEnter() {
  Activity::onEnter();
  requestUpdate();
}

void GamesMenuActivity::open(const int index) {
  std::unique_ptr<Activity> game;
  switch (index) {
    case 0:
      game = makeUniqueNoThrow<WordleActivity>(renderer, mappedInput);
      break;
    case 1:
      game = makeUniqueNoThrow<ChessActivity>(renderer, mappedInput);
      break;
    case 2:
      game = makeUniqueNoThrow<ChessPuzzleActivity>(renderer, mappedInput);
      break;
    case 3:
      game = makeUniqueNoThrow<HoldemActivity>(renderer, mappedInput);
      break;
    case 4:
      game = makeUniqueNoThrow<BlackjackActivity>(renderer, mappedInput);
      break;
    default:
      return;
  }
  if (!game) {
    LOG_ERR("GAME", "Cannot allocate game %d", index);
    return;
  }
  startActivityForResult(std::move(game), [this](const ActivityResult&) { requestUpdate(); });
}

void GamesMenuActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    activityManager.goHome();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    open(selected);
    return;
  }
  const bool next = mappedInput.wasReleased(MappedInputManager::Button::Down) ||
                    mappedInput.wasReleased(MappedInputManager::Button::Right);
  const bool previous = mappedInput.wasReleased(MappedInputManager::Button::Up) ||
                        mappedInput.wasReleased(MappedInputManager::Button::Left);
  if (next || previous) {
    selected = (selected + (next ? 1 : GAME_COUNT - 1)) % GAME_COUNT;
    requestUpdate();
  }
}

void GamesMenuActivity::render(RenderLock&&) {
  renderer.clearScreen();
  game_draw::drawFrame(renderer, mappedInput, tr(STR_GAMES), nullptr);
  const Rect area = game_draw::contentArea(renderer, mappedInput);
  const int x = 20;
  const int width = area.width - 40;
  for (int i = 0; i < GAME_COUNT; i++) {
    const int y = area.y + 16 + i * (ROW_HEIGHT + 12);
    const bool on = i == selected;
    if (on) {
      renderer.fillRoundedRect(x, y, width, ROW_HEIGHT, 10, Color::Black);
    } else {
      renderer.drawRoundedRect(x, y, width, ROW_HEIGHT, 2, 10, true);
    }
    renderer.drawText(UI_12_FONT_ID, x + 18, y + 14, I18N.get(NAMES[i]), !on, EpdFontFamily::BOLD);
    renderer.drawText(UI_10_FONT_ID, x + 18, y + 48, I18N.get(DESCRIPTIONS[i]), !on);
  }
  game_draw::drawHints(renderer, mappedInput, tr(STR_BACK), tr(STR_GAME_PLAY), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  renderer.displayBuffer();
}
