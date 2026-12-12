#include "HoldemActivity.h"

#include <Arduino.h>
#include <I18n.h>

#include <cstdio>

#include "GameDraw.h"
#include "fontIds.h"
#include "games/GameRandom.h"

namespace {
using games::holdem::HUMAN;
using games::holdem::Move;
using games::holdem::SEATS;
using games::holdem::Seat;
using games::holdem::Street;
using game_draw::CardSize;

enum ActionIndex { FOLD = 0, CALL = 1, RAISE = 2, ALL_IN = 3 };

const char* categoryName(const games::poker::Category category) {
  static const StrId NAMES[] = {StrId::STR_POKER_HIGH_CARD, StrId::STR_POKER_ONE_PAIR, StrId::STR_POKER_TWO_PAIR,
                                StrId::STR_POKER_TRIPS,     StrId::STR_POKER_STRAIGHT, StrId::STR_POKER_FLUSH,
                                StrId::STR_POKER_FULL_HOUSE, StrId::STR_POKER_QUADS,   StrId::STR_POKER_STRAIGHT_FLUSH};
  return I18N.get(NAMES[category <= games::poker::StraightFlush ? category : 0]);
}

// What a seat did last, for its row: "Call 40", "Raise 120", "Fold", "Won 340".
void moveLabel(const Seat& seat, char* out, const size_t size) {
  out[0] = '\0';
  switch (seat.lastMove) {
    case Move::Fold:
      snprintf(out, size, "%s", tr(STR_POKER_FOLD));
      break;
    case Move::Check:
      snprintf(out, size, "%s", tr(STR_POKER_CHECK));
      break;
    case Move::Call:
      snprintf(out, size, tr(STR_POKER_CALL_FORMAT), seat.lastAmount);
      break;
    case Move::Bet:
      snprintf(out, size, tr(STR_POKER_BET_FORMAT), seat.lastAmount);
      break;
    case Move::Raise:
      snprintf(out, size, tr(STR_POKER_RAISE_FORMAT), seat.lastAmount);
      break;
    case Move::AllIn:
      snprintf(out, size, "%s", tr(STR_POKER_ALLIN));
      break;
    case Move::SmallBlind:
      snprintf(out, size, "%s %d", tr(STR_POKER_SB), seat.lastAmount);
      break;
    case Move::BigBlind:
      snprintf(out, size, "%s %d", tr(STR_POKER_BB), seat.lastAmount);
      break;
    case Move::Win:
      snprintf(out, size, tr(STR_POKER_WIN_FORMAT), seat.won);
      break;
    case Move::None:
      break;
  }
}

void drawDealerButton(const GfxRenderer& renderer, const int cx, const int cy) {
  game_draw::fillCircle(renderer, cx, cy, 11);
  game_draw::fillCircle(renderer, cx, cy, 9, false);
  const int w = renderer.getTextWidth(SMALL_FONT_ID, "D", EpdFontFamily::BOLD);
  renderer.drawText(SMALL_FONT_ID, cx - w / 2, cy - renderer.getLineHeight(SMALL_FONT_ID) / 2, "D", true,
                    EpdFontFamily::BOLD);
}
}  // namespace

HoldemActivity::HoldemActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Holdem", renderer, mappedInput), game(games::entropySeed()) {}

void HoldemActivity::onEnter() {
  Activity::onEnter();
  startHand();
}

void HoldemActivity::startHand() {
  game.startHand();
  selectedAction = CALL;
  resetRaise();
  lastBotStep = millis();
  fullRefresh = true;
  requestUpdate();
}

void HoldemActivity::resetRaise() {
  if (game.turn() == HUMAN && game.canRaise(HUMAN)) {
    raiseTo = game.minRaiseTo(HUMAN);
  } else {
    raiseTo = 0;
  }
}

void HoldemActivity::playSelected() {
  switch (selectedAction) {
    case FOLD:
      // Folding when a check is free would only throw the hand away.
      if (game.toCall(HUMAN) == 0) game.checkOrCall();
      else game.fold();
      break;
    case CALL:
      game.checkOrCall();
      break;
    case RAISE:
      game.raiseTo(raiseTo);
      break;
    case ALL_IN:
      game.raiseTo(game.maxRaiseTo(HUMAN));
      if (game.turn() == HUMAN) game.checkOrCall();  // no raise possible: call all-in
      break;
    default:
      break;
  }
  selectedAction = CALL;
  lastBotStep = millis();
  requestUpdate();
}

void HoldemActivity::loop() {
  using Button = MappedInputManager::Button;
  if (mappedInput.wasReleased(Button::Back)) {
    finish();
    return;
  }

  if (game.street == Street::HandOver) {
    if (mappedInput.wasReleased(Button::Confirm)) {
      if (game.humanBusted() || game.humanWonSession()) game.newSession();
      startHand();
    }
    return;
  }

  if (!game.humanToAct()) {
    // The computer players, one move per step.
    if (millis() - lastBotStep >= BOT_DELAY_MS) {
      game.botAct();
      lastBotStep = millis();
      if (game.humanToAct()) resetRaise();
      requestUpdate();
    }
    return;
  }

  const bool canRaise = game.canRaise(HUMAN);
  if (mappedInput.wasReleased(Button::Left) || mappedInput.wasReleased(Button::Right)) {
    const int delta = mappedInput.wasReleased(Button::Right) ? 1 : ACTION_COUNT - 1;
    const bool canFold = game.toCall(HUMAN) > 0;
    do {
      selectedAction = (selectedAction + delta) % ACTION_COUNT;
    } while (((selectedAction == RAISE || selectedAction == ALL_IN) && !canRaise) ||
             (selectedAction == FOLD && !canFold));
    requestUpdate();
    return;
  }
  const bool up = mappedInput.wasReleased(Button::Up) || mappedInput.wasReleased(Button::PageBack);
  const bool down = mappedInput.wasReleased(Button::Down) || mappedInput.wasReleased(Button::PageForward);
  if ((up || down) && canRaise) {
    // Side buttons size the raise in big blinds, and select Raise.
    const int step = game.bigBlind();
    raiseTo += up ? step : -step;
    if (raiseTo < game.minRaiseTo(HUMAN)) raiseTo = game.minRaiseTo(HUMAN);
    if (raiseTo > game.maxRaiseTo(HUMAN)) raiseTo = game.maxRaiseTo(HUMAN);
    selectedAction = RAISE;
    requestUpdate();
    return;
  }
  if (mappedInput.wasReleased(Button::Confirm)) playSelected();
}

void HoldemActivity::drawSeatRow(const int seatIndex, const int y, const int width) {
  const Seat& seat = game.seats[seatIndex];
  const int x = 20;
  const bool toAct = game.turn() == seatIndex;
  const int rowHeight = game_draw::cardHeight(CardSize::Small) + 12;
  if (toAct) renderer.drawRoundedRect(x - 8, y - 6, width - 2 * x + 16, rowHeight, 2, 8, true);

  char line[40];
  renderer.drawText(UI_12_FONT_ID, x, y, seat.name, !seat.out, EpdFontFamily::BOLD);
  if (seat.out) {
    snprintf(line, sizeof(line), "%s", tr(STR_GAME_OUT_OF_CHIPS));
  } else {
    snprintf(line, sizeof(line), tr(STR_GAME_CHIPS_FORMAT), seat.chips);
  }
  renderer.drawText(UI_10_FONT_ID, x, y + 30, line, true);
  if (game.dealer == seatIndex) drawDealerButton(renderer, x + 150, y + 14);

  moveLabel(seat, line, sizeof(line));
  renderer.drawText(UI_10_FONT_ID, x + 180, y + 16, line, true, EpdFontFamily::BOLD);

  if (!seat.out && seat.hole[0].valid()) {
    const int cw = game_draw::cardWidth(CardSize::Small);
    const int cx = width - x - 2 * cw - 6;
    const bool show = seat.showCards && !seat.folded;
    if (!seat.folded) {
      game_draw::drawCard(renderer, cx, y - 2, CardSize::Small, seat.hole[0], show);
      game_draw::drawCard(renderer, cx + cw + 6, y - 2, CardSize::Small, seat.hole[1], show);
    }
  }
}

void HoldemActivity::drawYou(const int y, const int width) {
  const Seat& you = game.seats[HUMAN];
  const int x = 20;
  const int cw = game_draw::cardWidth(CardSize::Large);
  game_draw::drawCard(renderer, x, y, CardSize::Large, you.hole[0], true);
  game_draw::drawCard(renderer, x + cw + 8, y, CardSize::Large, you.hole[1], true);
  const int tx = x + 2 * cw + 28;
  char line[48];
  snprintf(line, sizeof(line), tr(STR_GAME_CHIPS_FORMAT), you.chips);
  renderer.drawText(UI_12_FONT_ID, tx, y + 4, line, true, EpdFontFamily::BOLD);
  if (game.dealer == HUMAN) drawDealerButton(renderer, width - 34, y + 16);
  moveLabel(you, line, sizeof(line));
  renderer.drawText(UI_10_FONT_ID, tx, y + 40, line, true, EpdFontFamily::BOLD);
  // Your best hand so far, once there is a board.
  if (game.boardCount >= 3 && you.hole[0].valid() && !you.folded) {
    games::Card cards[7] = {you.hole[0], you.hole[1]};
    for (int b = 0; b < game.boardCount; b++) cards[2 + b] = game.board[b];
    const auto category = games::poker::categoryOf(games::poker::evaluate(cards, 2 + game.boardCount));
    renderer.drawText(UI_10_FONT_ID, tx, y + 72, categoryName(category), true);
  }
}

void HoldemActivity::render(RenderLock&&) {
  renderer.clearScreen();
  char subtitle[40];
  snprintf(subtitle, sizeof(subtitle), tr(STR_POKER_BLINDS_FORMAT), game.smallBlind(), game.bigBlind());
  game_draw::drawFrame(renderer, mappedInput, tr(STR_GAME_HOLDEM), subtitle);
  const Rect area = game_draw::contentArea(renderer, mappedInput);
  const int width = area.width;

  // The three computer players.
  int y = area.y + 12;
  const int rowStep = game_draw::cardHeight(CardSize::Small) + 18;
  for (int seat = 1; seat < SEATS; seat++) {
    drawSeatRow(seat, y, width);
    y += rowStep;
  }

  // The board and the pot.
  y += 4;
  char line[64];
  snprintf(line, sizeof(line), tr(STR_POKER_POT_FORMAT), game.pot());
  renderer.drawCenteredText(UI_12_FONT_ID, y, line, true, EpdFontFamily::BOLD);
  y += 36;
  const int bw = game_draw::cardWidth(CardSize::Medium);
  const int boardWidth = 5 * bw + 4 * 8;
  const int bx = (width - boardWidth) / 2;
  for (int b = 0; b < 5; b++) {
    const games::Card card = b < game.boardCount ? game.board[b] : games::Card{};
    game_draw::drawCard(renderer, bx + b * (bw + 8), y, CardSize::Medium, card, true);
  }
  y += game_draw::cardHeight(CardSize::Medium) + 10;
  if (game.street == Street::HandOver && game.winningScore != 0) {
    renderer.drawCenteredText(UI_10_FONT_ID, y, categoryName(games::poker::categoryOf(game.winningScore)), true,
                              EpdFontFamily::BOLD);
  }

  // You, and your choices.
  const int bottom = area.y + area.height - 10;
  const int actionY = bottom - game_draw::ACTION_ROW_HEIGHT;
  drawYou(actionY - 16 - game_draw::cardHeight(CardSize::Large), width);

  if (game.street == Street::HandOver) {
    const char* message = tr(STR_POKER_NEXT_HAND);
    if (game.humanBusted()) message = tr(STR_POKER_YOU_BUSTED);
    else if (game.humanWonSession()) message = tr(STR_POKER_YOU_WON);
    renderer.drawCenteredText(UI_12_FONT_ID, actionY + 10, message, true, EpdFontFamily::BOLD);
    const bool sessionOver = game.humanBusted() || game.humanWonSession();
    game_draw::drawHints(renderer, mappedInput, tr(STR_GAME_EXIT),
                         sessionOver ? tr(STR_GAME_NEW) : tr(STR_BJ_DEAL), "", "");
  } else if (game.humanToAct()) {
    char call[24], raise[24];
    const int owed = game.toCall(HUMAN);
    if (owed > 0) snprintf(call, sizeof(call), tr(STR_POKER_CALL_FORMAT), owed);
    else snprintf(call, sizeof(call), "%s", tr(STR_POKER_CHECK));
    const bool canRaise = game.canRaise(HUMAN);
    snprintf(raise, sizeof(raise), tr(STR_POKER_RAISE_FORMAT), raiseTo);
    const char* labels[ACTION_COUNT] = {tr(STR_POKER_FOLD), call, raise, tr(STR_POKER_ALLIN)};
    const bool enabled[ACTION_COUNT] = {owed > 0, true, canRaise, canRaise};
    game_draw::drawActionRow(renderer, 12, actionY, width - 24, labels, enabled, ACTION_COUNT, selectedAction);
    game_draw::drawHints(renderer, mappedInput, tr(STR_GAME_EXIT), tr(STR_SELECT), "<", ">");
  } else {
    game_draw::drawHints(renderer, mappedInput, tr(STR_GAME_EXIT), "", "", "");
  }
  renderer.displayBuffer(fullRefresh ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  fullRefresh = false;
}
