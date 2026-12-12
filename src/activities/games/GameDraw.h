#pragma once

#include <GfxRenderer.h>

#include "components/themes/BaseTheme.h"
#include "games/Cards.h"

class MappedInputManager;

// Drawing shared by the games: playing cards, suit symbols, a row of action buttons, and
// the screen frame (header and button hints).
namespace game_draw {

// The area between the header and the button hints.
Rect contentArea(const GfxRenderer& renderer, const MappedInputManager& input);
void drawFrame(GfxRenderer& renderer, const MappedInputManager& input, const char* title, const char* subtitle);
void drawHints(GfxRenderer& renderer, const MappedInputManager& input, const char* back, const char* confirm,
               const char* left, const char* right);

// A suit symbol of height `size` centred on (cx, cy). Hearts and diamonds are drawn as
// outlines, spades and clubs solid: an e-ink deck has no red.
void drawSuit(const GfxRenderer& renderer, uint8_t suit, int cx, int cy, int size);

enum class CardSize { Small, Medium, Large };
int cardWidth(CardSize size);
int cardHeight(CardSize size);
// A card at (x, y): face up shows its rank and suit, face down a hatched back. An empty
// card draws a dashed place holder.
void drawCard(const GfxRenderer& renderer, int x, int y, CardSize size, games::Card card, bool faceUp);

// A row of buttons across [x, x + width): the selected one filled black. Disabled
// labels (nullptr entries are skipped) are drawn in outline grey.
void drawActionRow(const GfxRenderer& renderer, int x, int y, int width, const char* const* labels,
                   const bool* enabled, int count, int selected);
constexpr int ACTION_ROW_HEIGHT = 46;

void fillCircle(const GfxRenderer& renderer, int cx, int cy, int r, bool black = true);

}  // namespace game_draw
