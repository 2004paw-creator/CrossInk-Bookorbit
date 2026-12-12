#include "ChessPuzzleActivity.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>
#include <cstring>

#include "GameDraw.h"
#include "MappedInputManager.h"
#include "fontIds.h"
#include "games/ChessPuzzleData.h"

using namespace games::chess;

namespace {

constexpr const char* SAVE_DIR = "/.crosspoint/games";
constexpr const char* SAVE_PATH = "/.crosspoint/games/puzzles.bin";
constexpr uint32_t SAVE_MAGIC = 0x315A5550;  // "PUZ1"
constexpr uint32_t SETUP_DELAY_MS = 900;     // time to look at the position before the setup move
constexpr uint32_t REPLY_DELAY_MS = 600;
constexpr uint32_t SOLUTION_STEP_MS = 1100;
constexpr int FULL_REFRESH_EVERY = 12;

struct SaveHeader {
  uint32_t magic;
  int16_t rating;
  uint16_t played;
  uint16_t solved;
  uint16_t puzzleCount;  // the seen-bitset is only valid for the same puzzle set
};

constexpr StrId THEME_NAMES[] = {
    StrId::STR_PUZZLE_THEME_TACTIC,          StrId::STR_PUZZLE_THEME_MATE_IN_1,
    StrId::STR_PUZZLE_THEME_MATE_IN_2,       StrId::STR_PUZZLE_THEME_MATE_IN_3,
    StrId::STR_PUZZLE_THEME_MATE_IN_4,       StrId::STR_PUZZLE_THEME_MATE,
    StrId::STR_PUZZLE_THEME_DOUBLE_CHECK,    StrId::STR_PUZZLE_THEME_FORK,
    StrId::STR_PUZZLE_THEME_PIN,             StrId::STR_PUZZLE_THEME_SKEWER,
    StrId::STR_PUZZLE_THEME_DISCOVERED_ATTACK, StrId::STR_PUZZLE_THEME_TRAPPED_PIECE,
    StrId::STR_PUZZLE_THEME_HANGING_PIECE,   StrId::STR_PUZZLE_THEME_PROMOTION,
    StrId::STR_PUZZLE_THEME_DEFLECTION,      StrId::STR_PUZZLE_THEME_ATTRACTION,
    StrId::STR_PUZZLE_THEME_CLEARANCE,       StrId::STR_PUZZLE_THEME_INTERFERENCE,
    StrId::STR_PUZZLE_THEME_XRAY,            StrId::STR_PUZZLE_THEME_REMOVE_DEFENDER,
    StrId::STR_PUZZLE_THEME_QUIET_MOVE,      StrId::STR_PUZZLE_THEME_DEFENSIVE_MOVE,
    StrId::STR_PUZZLE_THEME_SACRIFICE,       StrId::STR_PUZZLE_THEME_ENDGAME,
};
static_assert(sizeof(THEME_NAMES) / sizeof(THEME_NAMES[0]) == puzzle_data::THEME_COUNT,
              "one hint string per puzzle theme");

int seenBytes() { return (puzzles::count() + 7) / 8; }

const char* actionLabel(const int action) {
  switch (action) {
    case 0: return tr(STR_PUZZLE_RETRY);
    case 1: return tr(STR_PUZZLE_SOLUTION);
    case 2: return tr(STR_PUZZLE_NEXT);
    case 3: return tr(STR_PUZZLE_HINT);
    case 4: return tr(STR_GAME_EXIT);
    default: return tr(STR_CHESS_RESUME);
  }
}

}  // namespace

ChessPuzzleActivity::ChessPuzzleActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("ChessPuzzles", renderer, mappedInput), rng(games::entropySeed()) {}

void ChessPuzzleActivity::onEnter() {
  Activity::onEnter();
  puzzle = makeUniqueNoThrow<puzzles::Puzzle>();
  seen = makeUniqueNoThrow<uint8_t[]>(seenBytes() > 0 ? seenBytes() : 1);
  if (!puzzle || !seen) {
    LOG_ERR("PUZZLE", "Out of memory for puzzles");
    finish();
    return;
  }
  std::memset(seen.get(), 0, seenBytes() > 0 ? seenBytes() : 1);
  loadProgress();
  if (puzzles::count() == 0) {
    phase = Phase::Empty;
    requestUpdate();
    return;
  }
  nextPuzzle();
}

void ChessPuzzleActivity::onExit() {
  puzzle.reset();
  seen.reset();
  Activity::onExit();
}

// ---- Progress --------------------------------------------------------------

bool ChessPuzzleActivity::loadProgress() {
  HalFile file;
  if (!Storage.openFileForRead("PUZZLE", SAVE_PATH, file)) return false;
  SaveHeader h{};
  const bool ok = file.read(&h, sizeof(h)) == static_cast<int>(sizeof(h)) && h.magic == SAVE_MAGIC;
  if (ok) {
    rating = h.rating;
    played = h.played;
    solvedCount = h.solved;
    if (h.puzzleCount == puzzles::count()) file.read(seen.get(), seenBytes());
  }
  file.close();
  return ok;
}

void ChessPuzzleActivity::saveProgress() {
  Storage.ensureDirectoryExists(SAVE_DIR);
  HalFile file;
  if (!Storage.openFileForWrite("PUZZLE", SAVE_PATH, file)) {
    LOG_ERR("PUZZLE", "Cannot write %s", SAVE_PATH);
    return;
  }
  SaveHeader h{SAVE_MAGIC, static_cast<int16_t>(rating), static_cast<uint16_t>(played),
               static_cast<uint16_t>(solvedCount), static_cast<uint16_t>(puzzles::count())};
  file.write(&h, sizeof(h));
  file.write(seen.get(), seenBytes());
  file.close();
}

// ---- Flow ------------------------------------------------------------------

void ChessPuzzleActivity::nextPuzzle() {
  int next = puzzles::pick(rating, seen.get(), rng.next());
  if (next < 0) {
    // Every puzzle near this rating has been seen: start the cycle again.
    std::memset(seen.get(), 0, seenBytes());
    next = puzzles::pick(rating, seen.get(), rng.next());
  }
  if (next < 0 || !puzzles::load(next, *puzzle)) {
    LOG_ERR("PUZZLE", "Cannot load a puzzle");
    phase = Phase::Empty;
    requestUpdate();
    return;
  }
  index = next;
  pos = puzzle->start;
  humanColor = pos.side ^ 1;  // the setup move is the opponent's
  board.setFlipped(humanColor == BLACK);
  board.endTurn();
  moveIndex = 0;
  lastMove = Move{};
  failed = false;
  counted = false;
  showHint = false;
  ratingChange = 0;
  selectedAction = 0;
  phase = Phase::Setup;
  pendingAt = millis() + SETUP_DELAY_MS;
  fullRefresh = true;
  requestUpdate();
}

void ChessPuzzleActivity::playSolutionMove() {
  const Move& want = puzzle->moves[moveIndex];
  Move m;
  if (!pos.findMove(want.from, want.to, want.promo, m)) {
    LOG_ERR("PUZZLE", "Puzzle %d move %d is not legal", index, moveIndex);
    moveIndex = puzzle->moveCount;
    return;
  }
  Undo u;
  pos.make(m, u);
  lastMove = m;
  moveIndex++;
}

void ChessPuzzleActivity::recordResult(const bool solved) {
  if (counted) return;
  counted = true;
  const int before = rating;
  rating = puzzles::updateRating(rating, puzzle->rating, solved, played);
  ratingChange = rating - before;
  played++;
  if (solved) solvedCount++;
  seen[index / 8] |= static_cast<uint8_t>(1 << (index % 8));
  saveProgress();
}

void ChessPuzzleActivity::humanMoved(const Move& move) {
  const Move& want = puzzle->moves[moveIndex];
  bool correct = move.from == want.from && move.to == want.to && move.promo == want.promo;
  Position after = pos;
  Undo u;
  after.make(move, u);
  // Any mate ends a puzzle as well as the listed one does.
  if (!correct && !after.hasLegalMove() && after.inCheck()) correct = true;
  if (!correct) {
    wrongPos = after;
    wrongMove = move;
    failed = true;
    recordResult(false);
    phase = Phase::Wrong;
    selectedAction = 0;
    requestUpdate();
    return;
  }
  pos = after;
  lastMove = move;
  moveIndex++;
  if (moveIndex >= puzzle->moveCount || (!pos.hasLegalMove())) {
    recordResult(!failed);
    phase = Phase::Done;
    selectedAction = 0;
  } else {
    phase = Phase::Opponent;
    pendingAt = millis() + REPLY_DELAY_MS;
  }
  requestUpdate();
}

int ChessPuzzleActivity::actions(Action* out) const {
  int n = 0;
  switch (phase) {
    case Phase::Wrong:
      out[n++] = Action::TryAgain;
      out[n++] = Action::Solution;
      out[n++] = Action::Next;
      break;
    case Phase::Done:
      out[n++] = Action::Next;
      break;
    case Phase::Menu:
      out[n++] = Action::Resume;
      if (!showHint) out[n++] = Action::Hint;
      out[n++] = Action::Solution;
      out[n++] = Action::Next;
      out[n++] = Action::Exit;
      break;
    default:
      break;
  }
  return n;
}

void ChessPuzzleActivity::runAction(const Action action) {
  switch (action) {
    case Action::TryAgain:
      phase = Phase::Solving;
      board.beginTurn(pos);
      break;
    case Action::Solution:
      failed = true;
      recordResult(false);
      board.endTurn();
      phase = Phase::ShowSolution;
      pendingAt = millis() + 300;
      break;
    case Action::Next:
      // Skipping a puzzle without trying it doesn't touch the rating.
      seen[index / 8] |= static_cast<uint8_t>(1 << (index % 8));
      if (!counted) saveProgress();
      nextPuzzle();
      return;
    case Action::Hint:
      showHint = true;
      phase = phaseBeforeMenu;
      if (phase == Phase::Solving) board.beginTurn(pos);
      break;
    case Action::Exit:
      finish();
      return;
    case Action::Resume:
      phase = phaseBeforeMenu;
      if (phase == Phase::Solving) board.beginTurn(pos);
      break;
  }
  fullRefresh = true;
  requestUpdate();
}

void ChessPuzzleActivity::loop() {
  using Button = MappedInputManager::Button;
  const uint32_t now = millis();

  switch (phase) {
    case Phase::Empty:
      if (mappedInput.wasReleased(Button::Back) || mappedInput.wasReleased(Button::Confirm)) finish();
      return;
    case Phase::Setup:
    case Phase::Opponent:
      if (mappedInput.wasReleased(Button::Back)) {
        finish();
        return;
      }
      if (static_cast<int32_t>(now - pendingAt) >= 0) {
        playSolutionMove();
        phase = Phase::Solving;
        board.beginTurn(pos);
        requestUpdate();
      }
      return;
    case Phase::ShowSolution:
      if (mappedInput.wasReleased(Button::Back)) {
        finish();
        return;
      }
      if (static_cast<int32_t>(now - pendingAt) >= 0) {
        if (moveIndex < puzzle->moveCount) {
          playSolutionMove();
          pendingAt = now + SOLUTION_STEP_MS;
        } else {
          phase = Phase::Done;
          selectedAction = 0;
        }
        requestUpdate();
      }
      return;
    case Phase::Solving: {
      Move move;
      switch (board.handleInput(mappedInput, move)) {
        case ChessBoardView::Input::Moved:
          humanMoved(move);
          break;
        case ChessBoardView::Input::Changed:
          requestUpdate();
          break;
        case ChessBoardView::Input::BackAtTop:
          phaseBeforeMenu = Phase::Solving;
          phase = Phase::Menu;
          board.endTurn();
          selectedAction = 0;
          requestUpdate();
          break;
        default:
          break;
      }
      return;
    }
    case Phase::Wrong:
    case Phase::Done:
    case Phase::Menu: {
      Action list[6];
      const int count = actions(list);
      if (mappedInput.wasReleased(Button::Back)) {
        if (phase == Phase::Menu) {
          runAction(Action::Resume);
        } else {
          finish();
        }
        return;
      }
      const bool next = mappedInput.wasReleased(Button::Right) || mappedInput.wasReleased(Button::Down) ||
                        mappedInput.wasReleased(Button::PageForward);
      const bool previous = mappedInput.wasReleased(Button::Left) || mappedInput.wasReleased(Button::Up) ||
                            mappedInput.wasReleased(Button::PageBack);
      if ((next || previous) && count > 1) {
        selectedAction = (selectedAction + (next ? 1 : count - 1)) % count;
        requestUpdate();
        return;
      }
      if (mappedInput.wasReleased(Button::Confirm) && count > 0) runAction(list[selectedAction]);
      return;
    }
  }
}

// ---- Drawing ---------------------------------------------------------------

void ChessPuzzleActivity::render(RenderLock&&) {
  renderer.clearScreen();
  char subtitle[32];
  snprintf(subtitle, sizeof(subtitle), tr(STR_PUZZLE_RATING_FORMAT), rating);
  game_draw::drawFrame(renderer, mappedInput, tr(STR_GAME_PUZZLES), subtitle);
  const Rect area = game_draw::contentArea(renderer, mappedInput);

  if (phase == Phase::Empty) {
    renderer.drawCenteredText(UI_12_FONT_ID, area.y + area.height / 3, tr(STR_PUZZLE_NONE), true,
                              EpdFontFamily::BOLD);
    game_draw::drawHints(renderer, mappedInput, tr(STR_GAME_EXIT), "", "", "");
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    return;
  }

  int square = (area.width - 16) / 8;
  const int maxByHeight = (area.height - 130) / 8;
  if (maxByHeight < square) square = maxByHeight;
  const int boardX = (area.width - square * 8) / 2;
  const int boardY = area.y + 8;
  const bool showWrong = phase == Phase::Wrong;
  board.draw(renderer, boardX, boardY, square, showWrong ? wrongPos : pos, showWrong ? wrongMove : lastMove);

  // Two lines under the board.
  int y = boardY + square * 8 + 12;
  char line1[64] = {}, line2[64] = {};
  const char* toMove = humanColor == WHITE ? tr(STR_PUZZLE_WHITE_TO_MOVE) : tr(STR_PUZZLE_BLACK_TO_MOVE);
  switch (phase) {
    case Phase::Setup:
      snprintf(line1, sizeof(line1), "%s", toMove);
      snprintf(line2, sizeof(line2), tr(STR_PUZZLE_PUZZLE_RATING_FORMAT), puzzle->rating);
      break;
    case Phase::Solving:
    case Phase::Menu:
      snprintf(line1, sizeof(line1), "%s", toMove);
      if (showHint) {
        snprintf(line2, sizeof(line2), tr(STR_PUZZLE_THEME_FORMAT), I18N.get(THEME_NAMES[puzzle->theme]));
      } else {
        snprintf(line2, sizeof(line2), "%s", tr(STR_PUZZLE_FIND_MOVE));
      }
      break;
    case Phase::Opponent:
      snprintf(line1, sizeof(line1), "%s", tr(STR_PUZZLE_KEEP_GOING));
      snprintf(line2, sizeof(line2), tr(STR_PUZZLE_PUZZLE_RATING_FORMAT), puzzle->rating);
      break;
    case Phase::Wrong:
      snprintf(line1, sizeof(line1), "%s", tr(STR_PUZZLE_WRONG_MOVE));
      break;
    case Phase::ShowSolution:
      snprintf(line1, sizeof(line1), "%s", tr(STR_PUZZLE_SOLUTION));
      break;
    case Phase::Done:
      if (failed) {
        snprintf(line1, sizeof(line1), tr(STR_PUZZLE_FAILED_FORMAT), rating, ratingChange);
      } else {
        snprintf(line1, sizeof(line1), tr(STR_PUZZLE_SOLVED_FORMAT), rating, ratingChange);
      }
      snprintf(line2, sizeof(line2), tr(STR_PUZZLE_STATS_FORMAT), solvedCount, played);
      break;
    default:
      break;
  }
  renderer.drawCenteredText(UI_12_FONT_ID, y, line1, true, EpdFontFamily::BOLD);
  y += renderer.getLineHeight(UI_12_FONT_ID) + 6;
  if (line2[0] && phase != Phase::Wrong) renderer.drawCenteredText(UI_10_FONT_ID, y, line2, true);

  // The choices after a wrong move or a finished puzzle.
  if (phase == Phase::Wrong || phase == Phase::Done) {
    Action list[6];
    const int count = actions(list);
    const char* labels[6];
    bool enabled[6];
    for (int i = 0; i < count; i++) {
      labels[i] = actionLabel(static_cast<int>(list[i]));
      enabled[i] = true;
    }
    const int rowWidth = count == 1 ? area.width / 2 : area.width - 32;
    game_draw::drawActionRow(renderer, (area.width - rowWidth) / 2,
                             area.y + area.height - game_draw::ACTION_ROW_HEIGHT - 6, rowWidth, labels, enabled,
                             count, selectedAction);
    game_draw::drawHints(renderer, mappedInput, tr(STR_GAME_EXIT), tr(STR_SELECT), count > 1 ? "<" : "",
                         count > 1 ? ">" : "");
  } else if (phase == Phase::Solving) {
    if (board.stage() == ChessBoardView::Stage::Piece) {
      game_draw::drawHints(renderer, mappedInput, tr(STR_CHESS_MENU), tr(STR_SELECT), "<", ">");
    } else {
      game_draw::drawHints(renderer, mappedInput, tr(STR_CANCEL), tr(STR_SELECT), "<", ">");
    }
  } else if (phase == Phase::Menu) {
    renderMenu();
  } else {
    game_draw::drawHints(renderer, mappedInput, tr(STR_GAME_EXIT), "", "", "");
  }

  if (++updatesSinceFull >= FULL_REFRESH_EVERY) fullRefresh = true;
  renderer.displayBuffer(fullRefresh ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  if (fullRefresh) updatesSinceFull = 0;
  fullRefresh = false;
}

void ChessPuzzleActivity::renderMenu() {
  Action list[6];
  const int count = actions(list);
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
    const bool on = i == selectedAction;
    if (on) renderer.fillRoundedRect(x + 10, ry, width - 20, rowHeight - 6, 6, Color::Black);
    const int textY = ry + (rowHeight - 6 - renderer.getLineHeight(UI_12_FONT_ID)) / 2;
    renderer.drawText(UI_12_FONT_ID, x + 26, textY, actionLabel(static_cast<int>(list[i])), !on, EpdFontFamily::BOLD);
  }
  game_draw::drawHints(renderer, mappedInput, tr(STR_CHESS_RESUME), tr(STR_SELECT), "<", ">");
}
