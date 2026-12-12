#include "BlackjackActivity.h"

#include <I18n.h>

#include <cstdio>

#include "GameDraw.h"
#include "fontIds.h"
#include "games/GameRandom.h"

namespace {
using games::blackjack::Action;
using games::blackjack::Hand;
using games::blackjack::Outcome;
using games::blackjack::Phase;
using game_draw::CardSize;

constexpr Action ACTIONS[4] = {Action::Hit, Action::Stand, Action::Double, Action::Split};

const char* outcomeLabel(const Outcome outcome) {
  switch (outcome) {
    case Outcome::Win:
      return tr(STR_BJ_WIN);
    case Outcome::Blackjack:
      return tr(STR_BJ_BLACKJACK);
    case Outcome::Push:
      return tr(STR_BJ_PUSH);
    case Outcome::Lose:
      return tr(STR_BJ_LOSE);
    case Outcome::Bust:
      return tr(STR_BJ_BUST);
    case Outcome::None:
      break;
  }
  return "";
}
}  // namespace

BlackjackActivity::BlackjackActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Blackjack", renderer, mappedInput), game(games::entropySeed()) {}

void BlackjackActivity::onEnter() {
  Activity::onEnter();
  fullRefresh = true;
  requestUpdate();
}

void BlackjackActivity::moveSelection(const int delta) {
  // Skip actions that are not allowed right now.
  for (int step = 0; step < ACTION_COUNT; step++) {
    selectedAction = (selectedAction + delta + ACTION_COUNT) % ACTION_COUNT;
    if (game.can(ACTIONS[selectedAction])) return;
  }
}

void BlackjackActivity::loop() {
  using Button = MappedInputManager::Button;
  if (mappedInput.wasReleased(Button::Back)) {
    finish();
    return;
  }
  const bool left = mappedInput.wasReleased(Button::Left) || mappedInput.wasReleased(Button::Up);
  const bool right = mappedInput.wasReleased(Button::Right) || mappedInput.wasReleased(Button::Down);

  if (game.phase == Phase::PlayerTurn) {
    if (left || right) {
      moveSelection(right ? 1 : -1);
      requestUpdate();
    } else if (mappedInput.wasReleased(Button::Confirm)) {
      game.act(ACTIONS[selectedAction]);
      if (game.phase == Phase::PlayerTurn && !game.can(ACTIONS[selectedAction])) {
        selectedAction = 0;
      }
      requestUpdate();
    }
    return;
  }

  // Betting, or a settled round waiting for the next deal.
  if (game.broke()) {
    if (mappedInput.wasReleased(Button::Confirm)) {
      game.newSession();
      fullRefresh = true;
      requestUpdate();
    }
    return;
  }
  if (left || right) {
    game.changeBet(right ? 1 : -1);
    requestUpdate();
  } else if (mappedInput.wasReleased(Button::Confirm)) {
    game.deal();
    selectedAction = 0;
    fullRefresh = true;
    requestUpdate();
  }
}

void BlackjackActivity::drawHand(const Hand& hand, const int y, const char* label, const bool hideHole,
                                 const bool active, const Outcome outcome) {
  const int x = 24;
  char title[48];
  if (hand.count == 0) {
    snprintf(title, sizeof(title), "%s", label);
  } else if (hideHole) {
    snprintf(title, sizeof(title), "%s  %d", label, games::blackjack::cardValue(hand.cards[0]));
  } else {
    bool soft = false;
    const int total = hand.total(&soft);
    snprintf(title, sizeof(title), "%s  %s%d", label, soft && total < 21 ? "soft " : "", total);
  }
  if (active) {
    const int xs[3] = {x - 16, x - 6, x - 16};
    const int ys[3] = {y + 4, y + 12, y + 20};
    renderer.fillPolygon(xs, ys, 3);
  }
  renderer.drawText(UI_12_FONT_ID, x, y, title, true, EpdFontFamily::BOLD);
  if (outcome != Outcome::None) {
    const char* result = outcomeLabel(outcome);
    const int w = renderer.getTextWidth(UI_12_FONT_ID, result, EpdFontFamily::BOLD);
    renderer.drawText(UI_12_FONT_ID, renderer.getScreenWidth() - 24 - w, y, result, true, EpdFontFamily::BOLD);
  }
  const int cardY = y + 34;
  const int w = game_draw::cardWidth(CardSize::Medium);
  const int room = renderer.getScreenWidth() - 2 * x - w;
  int spacing = w + 8;
  if (hand.count > 1 && spacing * (hand.count - 1) > room) spacing = room / (hand.count - 1);
  for (int i = 0; i < hand.count; i++) {
    game_draw::drawCard(renderer, x + i * spacing, cardY, CardSize::Medium, hand.cards[i], !(hideHole && i == 1));
  }
}

void BlackjackActivity::render(RenderLock&&) {
  renderer.clearScreen();
  char subtitle[32];
  snprintf(subtitle, sizeof(subtitle), tr(STR_GAME_CHIPS_FORMAT), game.chips);
  game_draw::drawFrame(renderer, mappedInput, tr(STR_GAME_BLACKJACK), subtitle);
  const Rect area = game_draw::contentArea(renderer, mappedInput);
  const int handHeight = 34 + game_draw::cardHeight(CardSize::Medium) + 20;

  const bool playing = game.phase == Phase::PlayerTurn;
  const bool dealt = game.dealer.count > 0;
  int y = area.y + 12;
  if (dealt) {
    drawHand(game.dealer, y, tr(STR_BJ_DEALER), playing, false, Outcome::None);
    y += handHeight + 10;
    for (int i = 0; i < game.handCount; i++) {
      const Outcome outcome = game.phase == Phase::Settled ? game.outcome(i) : Outcome::None;
      drawHand(game.hands[i], y, tr(STR_BJ_YOU), playing && game.handCount > 1 && i == game.active, false,
               outcome);
      // The bet under the hand.
      char bet[24];
      snprintf(bet, sizeof(bet), tr(STR_BJ_BET_FORMAT), game.hands[i].bet);
      renderer.drawText(UI_10_FONT_ID, 24, y + handHeight - 18, bet, true);
      y += handHeight + 6;
    }
  } else {
    // Before the first deal: say what to do, and the house rules.
    const int middle = area.y + area.height / 3;
    renderer.drawCenteredText(UI_12_FONT_ID, middle, tr(STR_BJ_PLACE_BET), true, EpdFontFamily::BOLD);
    renderer.drawCenteredText(UI_10_FONT_ID, middle + 40, tr(STR_BJ_RULES), true);
    renderer.drawCenteredText(UI_10_FONT_ID, middle + 66, tr(STR_BJ_RULES_DEALER), true);
  }

  const int bottom = area.y + area.height - 12;
  if (playing) {
    const char* labels[ACTION_COUNT] = {tr(STR_BJ_HIT), tr(STR_BJ_STAND), tr(STR_BJ_DOUBLE), tr(STR_BJ_SPLIT)};
    bool enabled[ACTION_COUNT];
    for (int i = 0; i < ACTION_COUNT; i++) enabled[i] = game.can(ACTIONS[i]);
    game_draw::drawActionRow(renderer, 16, bottom - game_draw::ACTION_ROW_HEIGHT, area.width - 32, labels, enabled,
                             ACTION_COUNT, selectedAction);
    game_draw::drawHints(renderer, mappedInput, tr(STR_GAME_EXIT), tr(STR_SELECT), "<", ">");
  } else if (game.broke()) {
    renderer.drawCenteredText(UI_12_FONT_ID, bottom - 40, tr(STR_GAME_OUT_OF_CHIPS), true, EpdFontFamily::BOLD);
    game_draw::drawHints(renderer, mappedInput, tr(STR_GAME_EXIT), tr(STR_GAME_NEW), "", "");
  } else {
    char line[48];
    if (game.phase == Phase::Settled) {
      snprintf(line, sizeof(line), tr(STR_BJ_NET_FORMAT), game.lastNet());
      renderer.drawCenteredText(UI_12_FONT_ID, bottom - 96, line, true, EpdFontFamily::BOLD);
    }
    // The bet, with arrows either side to show Left/Right change it.
    snprintf(line, sizeof(line), tr(STR_BJ_BET_FORMAT), game.bet());
    const int boxW = 220;
    const int boxX = (area.width - boxW) / 2;
    const int boxY = bottom - 56;
    renderer.drawRoundedRect(boxX, boxY, boxW, 52, 2, 10, true);
    renderer.drawCenteredText(UI_12_FONT_ID, boxY + (52 - renderer.getLineHeight(UI_12_FONT_ID)) / 2, line, true,
                              EpdFontFamily::BOLD);
    const int midY = boxY + 26;
    const int lx[3] = {boxX - 12, boxX - 26, boxX - 12};
    const int rx[3] = {boxX + boxW + 12, boxX + boxW + 26, boxX + boxW + 12};
    const int ay[3] = {midY - 10, midY, midY + 10};
    renderer.fillPolygon(lx, ay, 3);
    renderer.fillPolygon(rx, ay, 3);
    game_draw::drawHints(renderer, mappedInput, tr(STR_GAME_EXIT), tr(STR_BJ_DEAL), "-", "+");
  }
  renderer.displayBuffer(fullRefresh ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  fullRefresh = false;
}
