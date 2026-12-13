#include "GameDraw.h"

#include <cmath>

#include "MappedInputManager.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace game_draw {

Rect contentArea(const GfxRenderer& renderer, const MappedInputManager& input) {
  const Rect header = TouchHeaderBackButton::headerRect(renderer, input);
  const int top = header.y + header.height;
  const int bottom = renderer.getScreenHeight() - UITheme::getButtonHintsReserve(renderer);
  return Rect{0, top, renderer.getScreenWidth(), bottom - top};
}

void drawFrame(GfxRenderer& renderer, const MappedInputManager& input, const char* title, const char* subtitle) {
  const Rect header = TouchHeaderBackButton::headerRect(renderer, input);
  GUI.drawHeader(renderer, header, title, subtitle);
}

void drawHints(GfxRenderer& renderer, const MappedInputManager& input, const char* back, const char* confirm,
               const char* left, const char* right) {
  const auto labels = input.mapLabels(input.withBackArrow(back), confirm, left, right);
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void fillCircle(const GfxRenderer& renderer, const int cx, const int cy, const int r, const bool black) {
  for (int dy = -r; dy <= r; dy++) {
    const int dx = static_cast<int>(std::sqrt(static_cast<float>(r * r - dy * dy)) + 0.5f);
    renderer.fillRect(cx - dx, cy + dy, 2 * dx + 1, 1, black);
  }
}

namespace {

// Each shape at size s, in black or white, so an outline is the shape minus a smaller one.
void heart(const GfxRenderer& renderer, const int cx, const int cy, const int s, const bool black) {
  const int r = s / 4 + 1;
  fillCircle(renderer, cx - s / 4, cy - s / 6, r, black);
  fillCircle(renderer, cx + s / 4, cy - s / 6, r, black);
  const int xs[3] = {cx - s / 2, cx + s / 2, cx};
  const int ys[3] = {cy - s / 8, cy - s / 8, cy + s / 2};
  renderer.fillPolygon(xs, ys, 3, black);
}

void diamond(const GfxRenderer& renderer, const int cx, const int cy, const int s, const bool black) {
  const int xs[4] = {cx, cx + s * 2 / 5, cx, cx - s * 2 / 5};
  const int ys[4] = {cy - s / 2, cy, cy + s / 2, cy};
  renderer.fillPolygon(xs, ys, 4, black);
}

void spade(const GfxRenderer& renderer, const int cx, const int cy, const int s) {
  const int r = s / 4 + 1;
  fillCircle(renderer, cx - s / 4, cy + s / 10, r);
  fillCircle(renderer, cx + s / 4, cy + s / 10, r);
  const int xs[3] = {cx - s / 2, cx + s / 2, cx};
  const int ys[3] = {cy + s / 12, cy + s / 12, cy - s / 2};
  renderer.fillPolygon(xs, ys, 3);
  const int sx[3] = {cx, cx + s / 5, cx - s / 5};
  const int sy[3] = {cy + s / 8, cy + s / 2, cy + s / 2};
  renderer.fillPolygon(sx, sy, 3);
}

void club(const GfxRenderer& renderer, const int cx, const int cy, const int s) {
  const int r = s / 5 + 1;
  fillCircle(renderer, cx, cy - s / 4, r);
  fillCircle(renderer, cx - s / 4, cy + s / 12, r);
  fillCircle(renderer, cx + s / 4, cy + s / 12, r);
  renderer.fillRect(cx - s / 10, cy - s / 6, s / 5 + 1, s / 3);
  const int sx[3] = {cx, cx + s / 5, cx - s / 5};
  const int sy[3] = {cy, cy + s / 2, cy + s / 2};
  renderer.fillPolygon(sx, sy, 3);
}

}  // namespace

void drawSuit(const GfxRenderer& renderer, const uint8_t suit, const int cx, const int cy, const int size) {
  const int inset = size >= 24 ? 3 : 2;
  switch (suit) {
    case games::Spades:
      spade(renderer, cx, cy, size);
      break;
    case games::Clubs:
      club(renderer, cx, cy, size);
      break;
    case games::Hearts:
      heart(renderer, cx, cy, size, true);
      heart(renderer, cx, cy - inset / 2, size - 2 * inset, false);
      break;
    case games::Diamonds:
      diamond(renderer, cx, cy, size, true);
      diamond(renderer, cx, cy, size - 2 * inset - 1, false);
      break;
    default:
      break;
  }
}

int cardWidth(const CardSize size) {
  switch (size) {
    case CardSize::Small:
      return 40;
    case CardSize::Medium:
      return 64;
    case CardSize::Large:
      return 84;
  }
  return 64;
}

int cardHeight(const CardSize size) { return cardWidth(size) * 7 / 5; }

void drawCard(const GfxRenderer& renderer, const int x, const int y, const CardSize size, const games::Card card,
              const bool faceUp) {
  const int w = cardWidth(size);
  const int h = cardHeight(size);
  const int radius = size == CardSize::Small ? 4 : 7;
  if (!card.valid()) {
    // Empty board slot: a light dashed outline.
    for (int i = 0; i < w; i += 6) {
      renderer.fillRect(x + i, y, 3, 1);
      renderer.fillRect(x + i, y + h - 1, 3, 1);
    }
    for (int i = 0; i < h; i += 6) {
      renderer.fillRect(x, y + i, 1, 3);
      renderer.fillRect(x + w - 1, y + i, 1, 3);
    }
    return;
  }
  renderer.fillRoundedRect(x, y, w, h, radius, Color::White);
  renderer.drawRoundedRect(x, y, w, h, 2, radius, true);
  if (!faceUp) {
    renderer.fillRectDither(x + 5, y + 5, w - 10, h - 10, Color::DarkGray);
    renderer.drawRect(x + 5, y + 5, w - 10, h - 10, true);
    return;
  }
  const int font = size == CardSize::Small ? UI_10_FONT_ID : UI_12_FONT_ID;
  const char* rank = games::rankLabel(card.rank);
  renderer.drawText(font, x + (size == CardSize::Small ? 5 : 7), y + 4, rank, true, EpdFontFamily::BOLD);
  const int suitSize = size == CardSize::Small ? 16 : (size == CardSize::Medium ? 28 : 38);
  drawSuit(renderer, card.suit, x + w / 2, y + h - suitSize / 2 - (size == CardSize::Small ? 6 : 12), suitSize);
}

void drawActionRow(const GfxRenderer& renderer, const int x, const int y, const int width, const char* const* labels,
                   const bool* enabled, const int count, const int selected) {
  if (count <= 0) return;
  const int gap = 8;
  const int buttonWidth = (width - gap * (count - 1)) / count;
  for (int i = 0; i < count; i++) {
    const int bx = x + i * (buttonWidth + gap);
    const bool on = enabled == nullptr || enabled[i];
    const char* label = labels[i] != nullptr ? labels[i] : "";
    const int textWidth = renderer.getTextWidth(UI_10_FONT_ID, label, EpdFontFamily::BOLD);
    const int tx = bx + (buttonWidth - textWidth) / 2;
    const int ty = y + (ACTION_ROW_HEIGHT - renderer.getLineHeight(UI_10_FONT_ID)) / 2;
    if (i == selected && on) {
      renderer.fillRoundedRect(bx, y, buttonWidth, ACTION_ROW_HEIGHT, 8, Color::Black);
      renderer.drawText(UI_10_FONT_ID, tx, ty, label, false, EpdFontFamily::BOLD);
    } else {
      renderer.drawRoundedRect(bx, y, buttonWidth, ACTION_ROW_HEIGHT, on ? 2 : 1, 8, true);
      if (on) {
        renderer.drawText(UI_10_FONT_ID, tx, ty, label, true, EpdFontFamily::BOLD);
      } else {
        renderer.drawText(UI_10_FONT_ID, tx, ty, label, true);
      }
    }
  }
}

}  // namespace game_draw
