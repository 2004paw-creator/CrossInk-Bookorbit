#include "ChessActivity.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstring>

#include "ChessWorker.h"
#include "GameDraw.h"
#include "MappedInputManager.h"
#include "fontIds.h"

using namespace games::chess;

namespace {

constexpr const char* SAVE_DIR = "/.crosspoint/games";
constexpr const char* SAVE_PATH = "/.crosspoint/games/chess.txt";
constexpr int SAVE_BYTES = Game::MAX_PLIES * 6 + 64;
constexpr int FULL_REFRESH_EVERY = 12;  // e-ink: clear ghosting from the grey squares now and then

uint32_t engineNow(void*) { return millis(); }

void engineIdle(void*) {
  // Give the idle task (and with it the watchdog) a tick every ~20 ms of search.
  static uint32_t lastYield = 0;
  const uint32_t now = millis();
  if (now - lastYield >= 20) {
    vTaskDelay(1);
    lastYield = millis();
  }
}

bool engineCancelled(void*) { return ChessWorker::instance().cancelled(); }

const char* levelDescription(const int level) {
  if (level <= 2) return tr(STR_CHESS_LEVEL_BEGINNER);
  if (level <= 4) return tr(STR_CHESS_LEVEL_CASUAL);
  if (level <= 6) return tr(STR_CHESS_LEVEL_CLUB);
  return tr(STR_CHESS_LEVEL_STRONG);
}

const char* pieceName(const uint8_t type) {
  switch (type) {
    case ROOK:
      return tr(STR_CHESS_ROOK);
    case BISHOP:
      return tr(STR_CHESS_BISHOP);
    case KNIGHT:
      return tr(STR_CHESS_KNIGHT);
    default:
      return tr(STR_CHESS_QUEEN);
  }
}

}  // namespace

ChessActivity::ChessActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Chess", renderer, mappedInput), rng(games::entropySeed()) {}

void ChessActivity::onEnter() {
  Activity::onEnter();
  game = makeUniqueNoThrow<Game>();
  saved = makeUniqueNoThrow<Game>();
  Engine::Hooks hooks;
  hooks.now = engineNow;
  hooks.idle = engineIdle;
  hooks.cancelled = engineCancelled;
  engine = makeUniqueNoThrow<Engine>(hooks);
  if (!game || !saved || !engine) {
    LOG_ERR("CHESS", "Out of memory for the chess game");
    finish();
    return;
  }
  game->reset();
  hasSaved = loadSaved();
  setupRow = hasSaved ? static_cast<int>(SetupRow::Continue) : static_cast<int>(SetupRow::Level);
  screen = Screen::Setup;
  fullRefresh = true;
  requestUpdate();
}

void ChessActivity::onExit() {
  stopEngine();
  engine.reset();
  saved.reset();
  game.reset();
  Activity::onExit();
}

// ---- Saving ----------------------------------------------------------------

bool ChessActivity::loadSaved() {
  auto buffer = makeUniqueNoThrow<char[]>(SAVE_BYTES);
  if (!buffer) return false;
  char* const text = buffer.get();
  const size_t n = Storage.readFileToBuffer(SAVE_PATH, text, SAVE_BYTES - 1);
  if (n == 0) return false;
  text[n] = '\0';
  int lvl = 0, color = 0, active = 0, consumed = 0;
  if (std::sscanf(text, "chess1 %d %d %d%n", &lvl, &color, &active, &consumed) != 3) return false;
  if (lvl >= MIN_LEVEL && lvl <= MAX_LEVEL) level = savedLevel = lvl;
  colorChoice = color == 1 ? ColorChoice::Black : ColorChoice::White;
  savedHumanColor = color == 1 ? BLACK : WHITE;
  if (!active) return false;
  if (!saved->fromText(text + consumed)) {
    LOG_ERR("CHESS", "Saved game could not be replayed");
    return false;
  }
  return saved->result() == Result::Ongoing;
}

void ChessActivity::save(const bool active) {
  auto buffer = makeUniqueNoThrow<char[]>(SAVE_BYTES);
  if (!buffer) return;
  char* const text = buffer.get();
  int used = std::snprintf(text, SAVE_BYTES, "chess1 %d %d %d\n", level, humanColor == BLACK ? 1 : 0, active ? 1 : 0);
  if (active && !game->toText(text + used, SAVE_BYTES - used)) {
    LOG_ERR("CHESS", "Game too long to save");
    return;
  }
  Storage.ensureDirectoryExists(SAVE_DIR);
  HalFile file;
  if (!Storage.openFileForWrite("CHESS", SAVE_PATH, file)) {
    LOG_ERR("CHESS", "Cannot write %s", SAVE_PATH);
    return;
  }
  file.write(text, std::strlen(text));
  file.close();
}

void ChessActivity::clearSave() {
  hasSaved = false;
  save(false);
}

// ---- Flow ------------------------------------------------------------------

void ChessActivity::startNewGame() {
  stopEngine();
  game->reset();
  if (colorChoice == ColorChoice::Random) {
    humanColor = rng.below(2) ? BLACK : WHITE;
  } else {
    humanColor = colorChoice == ColorChoice::Black ? BLACK : WHITE;
  }
  board.setFlipped(humanColor == BLACK);
  result = Result::Ongoing;
  resigned = false;
  hasSaved = false;
  screen = Screen::Play;
  fullRefresh = true;
  save(true);
  afterMove();
}

void ChessActivity::continueSavedGame() {
  stopEngine();
  *game = *saved;
  level = savedLevel;
  humanColor = savedHumanColor;
  board.setFlipped(humanColor == BLACK);
  result = Result::Ongoing;
  resigned = false;
  screen = Screen::Play;
  fullRefresh = true;
  afterMove();
}

// Decides what happens after a move (or at the start): game over, the
// engine's turn, or the human's.
void ChessActivity::afterMove() {
  result = game->result();
  if (result != Result::Ongoing) {
    endGame(result, false);
    return;
  }
  if (game->position().side == humanColor) {
    board.beginTurn(game->position());
  } else {
    board.endTurn();
    startEngine();
  }
  requestUpdate();
}

void ChessActivity::startEngine() {
  if (!ChessWorker::instance().start(*engine, game->position(), game->history(), game->plies(), limitsForLevel(level),
                                     (static_cast<uint64_t>(rng.next()) << 32) | rng.next())) {
    // Without the task the game can't go on; say so rather than hang.
    LOG_ERR("CHESS", "Engine did not start");
    thinking = false;
    return;
  }
  thinking = true;
}

void ChessActivity::stopEngine() {
  if (thinking || ChessWorker::instance().busy()) ChessWorker::instance().cancelAndWait();
  thinking = false;
}

void ChessActivity::takeBack() {
  stopEngine();
  // Back to the human's previous turn: one move if the engine hasn't replied,
  // otherwise the engine's reply and the human's move.
  int count = 0;
  const int plies = game->plies();
  if (plies == 0) return;
  count = game->position().side == humanColor ? 2 : 1;
  if (count > plies) count = plies;
  game->takeBack(count);
  // If that leaves it the engine's turn (the human played Black and took back
  // the first move), let it move again.
  save(true);
  afterMove();
}

void ChessActivity::endGame(const Result r, const bool byResignation) {
  stopEngine();
  result = r;
  resigned = byResignation;
  board.endTurn();
  screen = Screen::Over;
  clearSave();
  fullRefresh = true;
  requestUpdate();
}

// ---- Input -----------------------------------------------------------------

void ChessActivity::loop() {
  switch (screen) {
    case Screen::Setup:
      loopSetup();
      break;
    case Screen::Play:
      loopPlay();
      break;
    case Screen::Menu:
      loopMenu();
      break;
    case Screen::Over:
      if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
        finish();
      } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
        screen = Screen::Setup;
        setupRow = static_cast<int>(SetupRow::Start);
        fullRefresh = true;
        requestUpdate();
      }
      break;
  }
}

void ChessActivity::loopSetup() {
  using Button = MappedInputManager::Button;
  if (mappedInput.wasReleased(Button::Back)) {
    finish();
    return;
  }
  const int firstRow = hasSaved ? 0 : 1;
  const int lastRow = static_cast<int>(SetupRow::Start);
  const auto row = static_cast<SetupRow>(setupRow);
  const bool down = mappedInput.wasReleased(Button::Down) || mappedInput.wasReleased(Button::PageForward);
  const bool up = mappedInput.wasReleased(Button::Up) || mappedInput.wasReleased(Button::PageBack);
  const bool right = mappedInput.wasReleased(Button::Right);
  const bool left = mappedInput.wasReleased(Button::Left);
  if (down || up) {
    setupRow += down ? 1 : -1;
    if (setupRow > lastRow) setupRow = firstRow;
    if (setupRow < firstRow) setupRow = lastRow;
    requestUpdate();
    return;
  }
  if (left || right) {
    if (row == SetupRow::Level) {
      level += right ? 1 : -1;
      if (level > MAX_LEVEL) level = MIN_LEVEL;
      if (level < MIN_LEVEL) level = MAX_LEVEL;
    } else if (row == SetupRow::Color) {
      colorChoice = static_cast<ColorChoice>((static_cast<int>(colorChoice) + (right ? 1 : 2)) % 3);
    } else {
      // On the other rows the front buttons move between rows too.
      setupRow += right ? 1 : -1;
      if (setupRow > lastRow) setupRow = firstRow;
      if (setupRow < firstRow) setupRow = lastRow;
    }
    requestUpdate();
    return;
  }
  if (mappedInput.wasReleased(Button::Confirm)) {
    switch (row) {
      case SetupRow::Continue:
        continueSavedGame();
        break;
      case SetupRow::Level:
      case SetupRow::Color:
        setupRow++;
        requestUpdate();
        break;
      case SetupRow::Start:
        startNewGame();
        break;
    }
  }
}

void ChessActivity::loopPlay() {
  if (thinking) {
    if (ChessWorker::instance().done()) {
      thinking = false;
      const Move m = ChessWorker::instance().takeResult();
      if (!m.isNull()) game->play(m);
      save(true);
      afterMove();
      return;
    }
    if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
      // The menu can take a move back or start over; the search waits.
      screen = Screen::Menu;
      menuIndex = 0;
      requestUpdate();
    }
    return;
  }
  Move move;
  switch (board.handleInput(mappedInput, move)) {
    case ChessBoardView::Input::Moved:
      game->play(move);
      save(true);
      afterMove();
      break;
    case ChessBoardView::Input::Changed:
      requestUpdate();
      break;
    case ChessBoardView::Input::BackAtTop:
      screen = Screen::Menu;
      menuIndex = 0;
      requestUpdate();
      break;
    default:
      break;
  }
}

int ChessActivity::menuItems(MenuItem* out) const {
  int n = 0;
  out[n++] = MenuItem::Resume;
  if (game->plies() > (humanColor == BLACK ? 1 : 0)) out[n++] = MenuItem::TakeBack;
  out[n++] = MenuItem::Flip;
  out[n++] = MenuItem::Resign;
  out[n++] = MenuItem::NewGame;
  out[n++] = MenuItem::Exit;
  return n;
}

void ChessActivity::loopMenu() {
  using Button = MappedInputManager::Button;
  MenuItem items[6];
  const int count = menuItems(items);
  if (menuIndex >= count) menuIndex = count - 1;
  // Keep an engine search running in the background while the menu is open.
  if (thinking && ChessWorker::instance().done()) {
    thinking = false;
    const Move m = ChessWorker::instance().takeResult();
    if (!m.isNull()) game->play(m);
    save(true);
    result = game->result();
    if (result == Result::Ongoing && game->position().side == humanColor) board.beginTurn(game->position());
  }
  if (mappedInput.wasReleased(Button::Back)) {
    screen = Screen::Play;
    fullRefresh = true;
    if (result != Result::Ongoing) endGame(result, false);
    requestUpdate();
    return;
  }
  const bool next = mappedInput.wasReleased(Button::Down) || mappedInput.wasReleased(Button::Right) ||
                    mappedInput.wasReleased(Button::PageForward);
  const bool previous = mappedInput.wasReleased(Button::Up) || mappedInput.wasReleased(Button::Left) ||
                        mappedInput.wasReleased(Button::PageBack);
  if (next || previous) {
    menuIndex = (menuIndex + (next ? 1 : count - 1)) % count;
    requestUpdate();
    return;
  }
  if (!mappedInput.wasReleased(Button::Confirm)) return;
  screen = Screen::Play;
  fullRefresh = true;
  switch (items[menuIndex]) {
    case MenuItem::Resume:
      if (result != Result::Ongoing) endGame(result, false);
      break;
    case MenuItem::TakeBack:
      takeBack();
      break;
    case MenuItem::Flip:
      board.setFlipped(!board.flipped());
      if (board.stage() != ChessBoardView::Stage::Waiting) board.beginTurn(game->position());
      break;
    case MenuItem::Resign:
      endGame(Result::Ongoing, true);
      break;
    case MenuItem::NewGame:
      stopEngine();
      clearSave();
      screen = Screen::Setup;
      setupRow = static_cast<int>(SetupRow::Start);
      break;
    case MenuItem::Exit:
      // The game stays saved for next time.
      finish();
      return;
  }
  requestUpdate();
}

// ---- Drawing ---------------------------------------------------------------

const char* ChessActivity::statusText(char* buf, const size_t size) const {
  if (screen == Screen::Over) {
    if (resigned) return tr(STR_CHESS_RESIGNED);
    switch (result) {
      case Result::WhiteMates:
        return humanColor == WHITE ? tr(STR_CHESS_YOU_WIN) : tr(STR_CHESS_YOU_LOSE);
      case Result::BlackMates:
        return humanColor == BLACK ? tr(STR_CHESS_YOU_WIN) : tr(STR_CHESS_YOU_LOSE);
      case Result::Stalemate:
        return tr(STR_CHESS_STALEMATE);
      case Result::FiftyMoves:
        return tr(STR_CHESS_FIFTY_MOVES);
      case Result::Repetition:
        return tr(STR_CHESS_REPETITION);
      case Result::NoMaterial:
        return tr(STR_CHESS_NO_MATERIAL);
      default:
        return "";
    }
  }
  if (thinking) return tr(STR_CHESS_THINKING);
  switch (board.stage()) {
    case ChessBoardView::Stage::Target:
      return tr(STR_CHESS_CHOOSE_SQUARE);
    case ChessBoardView::Stage::Promotion:
      snprintf(buf, size, tr(STR_CHESS_PROMOTE_FORMAT), pieceName(board.promotionChoice()));
      return buf;
    default:
      return game->position().inCheck() ? tr(STR_CHESS_CHECK) : tr(STR_CHESS_YOUR_MOVE);
  }
}

void ChessActivity::render(RenderLock&&) {
  renderer.clearScreen();
  switch (screen) {
    case Screen::Setup:
      renderSetup();
      break;
    case Screen::Play:
    case Screen::Over:
      renderPlay();
      break;
    case Screen::Menu:
      renderPlay();
      renderMenu();
      break;
  }
  if (++updatesSinceFull >= FULL_REFRESH_EVERY) fullRefresh = true;
  renderer.displayBuffer(fullRefresh ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  if (fullRefresh) updatesSinceFull = 0;
  fullRefresh = false;
}

void ChessActivity::renderSetup() {
  game_draw::drawFrame(renderer, mappedInput, tr(STR_GAME_CHESS), nullptr);
  const Rect area = game_draw::contentArea(renderer, mappedInput);
  const int x = 16, width = area.width - 32, rowHeight = 76;
  int y = area.y + 16;
  const int firstRow = hasSaved ? 0 : 1;
  for (int r = firstRow; r <= static_cast<int>(SetupRow::Start); r++) {
    const bool on = r == setupRow;
    if (on) {
      renderer.fillRoundedRect(x, y, width, rowHeight - 12, 8, Color::Black);
    } else {
      renderer.drawRoundedRect(x, y, width, rowHeight - 12, 2, 8, true);
    }
    char value[48] = {};
    const char* label = "";
    switch (static_cast<SetupRow>(r)) {
      case SetupRow::Continue: {
        label = tr(STR_CHESS_CONTINUE);
        snprintf(value, sizeof(value), tr(STR_CHESS_LEVEL_FORMAT), savedLevel);
        break;
      }
      case SetupRow::Level:
        label = tr(STR_CHESS_LEVEL);
        snprintf(value, sizeof(value), "<  %d  >", level);
        break;
      case SetupRow::Color: {
        label = tr(STR_CHESS_PLAY_AS);
        const char* names[3] = {tr(STR_CHESS_WHITE), tr(STR_CHESS_BLACK), tr(STR_CHESS_RANDOM)};
        snprintf(value, sizeof(value), "<  %s  >", names[static_cast<int>(colorChoice)]);
        break;
      }
      case SetupRow::Start:
        label = tr(STR_CHESS_START);
        break;
    }
    const int textY = y + (rowHeight - 12 - renderer.getLineHeight(UI_12_FONT_ID)) / 2;
    renderer.drawText(UI_12_FONT_ID, x + 18, textY, label, !on, EpdFontFamily::BOLD);
    if (value[0]) {
      const int w = renderer.getTextWidth(UI_12_FONT_ID, value);
      renderer.drawText(UI_12_FONT_ID, x + width - 18 - w, textY, value, !on);
    }
    y += rowHeight;
  }
  // What the level means.
  char line[64];
  snprintf(line, sizeof(line), "%s %d: %s", tr(STR_CHESS_LEVEL), level, levelDescription(level));
  renderer.drawCenteredText(UI_10_FONT_ID, y + 10, line, true);
  game_draw::drawHints(renderer, mappedInput, tr(STR_GAME_EXIT), tr(STR_SELECT), "<", ">");
}

void ChessActivity::renderPlay() {
  char subtitle[32];
  snprintf(subtitle, sizeof(subtitle), tr(STR_CHESS_LEVEL_FORMAT), level);
  game_draw::drawFrame(renderer, mappedInput, tr(STR_GAME_CHESS), subtitle);
  const Rect area = game_draw::contentArea(renderer, mappedInput);
  int square = (area.width - 16) / 8;
  const int maxByHeight = (area.height - 110) / 8;
  if (maxByHeight < square) square = maxByHeight;
  const int boardX = (area.width - square * 8) / 2;
  const int boardY = area.y + 8;
  board.draw(renderer, boardX, boardY, square, game->position(), game->lastMove());

  int y = boardY + square * 8 + 14;
  char buf[48];
  renderer.drawCenteredText(UI_12_FONT_ID, y, statusText(buf, sizeof(buf)), true, EpdFontFamily::BOLD);
  y += renderer.getLineHeight(UI_12_FONT_ID) + 8;
  // The last few moves, trimmed to fit the width.
  char moves[96];
  for (int plies = 8; plies >= 1; plies--) {
    game->recentSan(moves, sizeof(moves), plies);
    if (renderer.getTextWidth(UI_10_FONT_ID, moves) <= area.width - 24) break;
  }
  if (moves[0]) renderer.drawCenteredText(UI_10_FONT_ID, y, moves, true);

  if (screen == Screen::Over) {
    game_draw::drawHints(renderer, mappedInput, tr(STR_GAME_EXIT), tr(STR_CHESS_NEW_GAME), "", "");
  } else if (thinking) {
    game_draw::drawHints(renderer, mappedInput, tr(STR_CHESS_MENU), "", "", "");
  } else if (board.stage() == ChessBoardView::Stage::Piece) {
    game_draw::drawHints(renderer, mappedInput, tr(STR_CHESS_MENU), tr(STR_SELECT), "<", ">");
  } else {
    game_draw::drawHints(renderer, mappedInput, tr(STR_CANCEL), tr(STR_SELECT), "<", ">");
  }
}

void ChessActivity::renderMenu() {
  MenuItem items[6];
  const int count = menuItems(items);
  const Rect area = game_draw::contentArea(renderer, mappedInput);
  const int rowHeight = 52;
  const int width = area.width - 96;
  const int height = count * rowHeight + 24;
  const int x = (area.width - width) / 2;
  const int y = area.y + (area.height - height) / 2;
  renderer.fillRect(x - 4, y - 4, width + 8, height + 8, false);
  renderer.fillRoundedRect(x, y, width, height, 10, Color::White);
  renderer.drawRoundedRect(x, y, width, height, 3, 10, true);
  for (int i = 0; i < count; i++) {
    const int ry = y + 12 + i * rowHeight;
    const bool on = i == menuIndex;
    if (on) renderer.fillRoundedRect(x + 10, ry, width - 20, rowHeight - 6, 6, Color::Black);
    const char* label = "";
    switch (items[i]) {
      case MenuItem::Resume:
        label = tr(STR_CHESS_RESUME);
        break;
      case MenuItem::TakeBack:
        label = tr(STR_CHESS_TAKE_BACK);
        break;
      case MenuItem::Flip:
        label = tr(STR_CHESS_FLIP);
        break;
      case MenuItem::Resign:
        label = tr(STR_CHESS_RESIGN);
        break;
      case MenuItem::NewGame:
        label = tr(STR_CHESS_NEW_GAME);
        break;
      case MenuItem::Exit:
        label = tr(STR_GAME_EXIT);
        break;
    }
    const int textY = ry + (rowHeight - 6 - renderer.getLineHeight(UI_12_FONT_ID)) / 2;
    renderer.drawText(UI_12_FONT_ID, x + 26, textY, label, !on, EpdFontFamily::BOLD);
  }
  game_draw::drawHints(renderer, mappedInput, tr(STR_CHESS_RESUME), tr(STR_SELECT), "<", ">");
}
