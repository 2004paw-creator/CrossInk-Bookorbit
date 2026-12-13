#include "WordleActivity.h"

#include <I18n.h>

#include <cctype>
#include <cstdio>
#include <cstring>

#include "GameDraw.h"
#include "fontIds.h"
#include "games/WordleWords.h"

namespace {
using games::wordle::Mark;
using games::wordle::MAX_GUESSES;
using games::wordle::WORD_LENGTH;

// The keyboard, with '<' erase and '>' enter on the last row.
const char* const KEY_ROWS_TEXT[3] = {"qwertyuiop", "asdfghjkl", "<zxcvbnm>"};

constexpr int TILE = 62;
constexpr int TILE_GAP = 8;
constexpr int KEY_HEIGHT = 54;
constexpr int KEY_GAP = 5;

// A tile or key in the colours of its mark: solid for right, grey for present, plain for
// absent, outlined while still being typed.
void drawCell(const GfxRenderer& renderer, const int x, const int y, const int w, const int h, const char* text,
              const Mark mark, const bool typing, const bool selected, const int font, const bool onKeyboard = false) {
  const int radius = 6;
  const bool solid = mark == Mark::Correct;
  if (solid) {
    renderer.fillRoundedRect(x, y, w, h, radius, Color::Black);
  } else if (mark == Mark::Present) {
    renderer.fillRoundedRect(x, y, w, h, radius, Color::LightGray);
    renderer.drawRoundedRect(x, y, w, h, 2, radius, true);
  } else if (mark == Mark::Absent) {
    // A ruled-out key fades into the background; a ruled-out tile keeps a thin outline.
    if (!onKeyboard) renderer.drawRoundedRect(x, y, w, h, 1, radius, true);
  } else {
    renderer.drawRoundedRect(x, y, w, h, typing ? 3 : 2, radius, true);
  }
  if (selected) {
    renderer.drawRoundedRect(x + 3, y + 3, w - 6, h - 6, 3, radius - 2, !solid);
  }
  if (text != nullptr && text[0] != '\0') {
    const auto style = mark == Mark::Absent ? EpdFontFamily::REGULAR : EpdFontFamily::BOLD;
    const int tw = renderer.getTextWidth(font, text, style);
    const int th = renderer.getLineHeight(font);
    renderer.drawText(font, x + (w - tw) / 2, y + (h - th) / 2, text, !solid, style);
  }
}

}  // namespace

WordleActivity::WordleActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("Wordle", renderer, mappedInput), rng(games::entropySeed()) {}

void WordleActivity::onEnter() {
  Activity::onEnter();
  newGame();
}

void WordleActivity::newGame() {
  const uint32_t index = rng.below(wordle_words::ANSWER_COUNT);
  std::memcpy(answer, wordle_words::ANSWERS + index * WORD_LENGTH, WORD_LENGTH);
  answer[WORD_LENGTH] = '\0';
  std::memset(guesses, 0, sizeof(guesses));
  std::memset(marks, 0, sizeof(marks));
  keyboard = games::wordle::Keyboard{};
  guessCount = 0;
  typed = 0;
  won = over = false;
  hasMessage = false;
  cursorRow = 0;
  cursorColumn = 0;
  fullRefresh = true;
  requestUpdate();
}

int WordleActivity::rowLength(const int row) const { return static_cast<int>(std::strlen(KEY_ROWS_TEXT[row])); }

char WordleActivity::keyAt(const int row, const int column) const { return KEY_ROWS_TEXT[row][column]; }

void WordleActivity::typeKey() {
  const char key = keyAt(cursorRow, cursorColumn);
  hasMessage = false;
  if (key == '<') {
    if (typed > 0) guesses[guessCount][--typed] = '\0';
  } else if (key == '>') {
    submit();
  } else if (typed < WORD_LENGTH) {
    guesses[guessCount][typed++] = key;
    // A full word moves the cursor to Enter, so the next press submits it.
    if (typed == WORD_LENGTH) {
      cursorRow = KEY_ROWS - 1;
      cursorColumn = rowLength(cursorRow) - 1;
    }
  }
  requestUpdate();
}

void WordleActivity::submit() {
  char* guess = guesses[guessCount];
  if (typed < WORD_LENGTH) {
    message = StrId::STR_WORDLE_TOO_SHORT;
    hasMessage = true;
    return;
  }
  if (!games::wordle::inList(guess, wordle_words::VALID, wordle_words::VALID_COUNT)) {
    message = StrId::STR_WORDLE_NOT_A_WORD;
    hasMessage = true;
    return;
  }
  games::wordle::score(guess, answer, marks[guessCount]);
  keyboard.apply(guess, marks[guessCount]);
  won = std::strncmp(guess, answer, WORD_LENGTH) == 0;
  guessCount++;
  typed = 0;
  over = won || guessCount >= MAX_GUESSES;
  // Back to the first row for the next word.
  if (!over) {
    cursorRow = 0;
    cursorColumn = 0;
  }
}

void WordleActivity::loop() {
  using Button = MappedInputManager::Button;
  if (mappedInput.wasReleased(Button::Back)) {
    if (!over && typed > 0) {
      guesses[guessCount][--typed] = '\0';
      hasMessage = false;
      requestUpdate();
    } else {
      finish();
    }
    return;
  }
  if (over) {
    if (mappedInput.wasReleased(Button::Confirm)) newGame();
    return;
  }
  if (mappedInput.wasReleased(Button::Confirm)) {
    typeKey();
    return;
  }
  // Left/Right walk the keys in reading order; the side buttons change row.
  if (mappedInput.wasReleased(Button::Right) || mappedInput.wasReleased(Button::Left)) {
    const bool forward = mappedInput.wasReleased(Button::Right);
    cursorColumn += forward ? 1 : -1;
    if (cursorColumn >= rowLength(cursorRow)) {
      cursorRow = (cursorRow + 1) % KEY_ROWS;
      cursorColumn = 0;
    } else if (cursorColumn < 0) {
      cursorRow = (cursorRow + KEY_ROWS - 1) % KEY_ROWS;
      cursorColumn = rowLength(cursorRow) - 1;
    }
    requestUpdate();
    return;
  }
  const bool down = mappedInput.wasReleased(Button::Down) || mappedInput.wasReleased(Button::PageForward);
  const bool up = mappedInput.wasReleased(Button::Up) || mappedInput.wasReleased(Button::PageBack);
  if (down || up) {
    const int from = cursorRow;
    cursorRow = (cursorRow + (down ? 1 : KEY_ROWS - 1)) % KEY_ROWS;
    // Keep roughly the same place across rows of different lengths.
    cursorColumn = cursorColumn * rowLength(cursorRow) / rowLength(from);
    if (cursorColumn >= rowLength(cursorRow)) cursorColumn = rowLength(cursorRow) - 1;
    requestUpdate();
  }
}

void WordleActivity::render(RenderLock&&) {
  renderer.clearScreen();
  game_draw::drawFrame(renderer, mappedInput, tr(STR_GAME_WORDLE), nullptr);
  const Rect area = game_draw::contentArea(renderer, mappedInput);

  // The guesses.
  const int gridWidth = WORD_LENGTH * TILE + (WORD_LENGTH - 1) * TILE_GAP;
  const int gridX = (area.width - gridWidth) / 2;
  const int gridY = area.y + 10;
  char letter[2] = {};
  for (int row = 0; row < MAX_GUESSES; row++) {
    for (int column = 0; column < WORD_LENGTH; column++) {
      const char c = guesses[row][column];
      letter[0] = c ? static_cast<char>(std::toupper(static_cast<unsigned char>(c))) : '\0';
      const bool submitted = row < guessCount;
      const Mark mark = submitted ? marks[row][column] : Mark::Unknown;
      drawCell(renderer, gridX + column * (TILE + TILE_GAP), gridY + row * (TILE + TILE_GAP), TILE, TILE, letter, mark,
               !submitted && c != '\0', false, UI_12_FONT_ID);
    }
  }

  // The message line.
  const int messageY = gridY + MAX_GUESSES * (TILE + TILE_GAP) + 4;
  char line[64] = {};
  if (over && won) {
    snprintf(line, sizeof(line), tr(STR_WORDLE_WON_FORMAT), guessCount);
  } else if (over) {
    char upper[WORD_LENGTH + 1];
    for (int i = 0; i <= WORD_LENGTH; i++)
      upper[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(answer[i])));
    snprintf(line, sizeof(line), tr(STR_WORDLE_LOST_FORMAT), upper);
  } else if (hasMessage) {
    snprintf(line, sizeof(line), "%s", I18N.get(message));
  }
  if (line[0] != '\0') renderer.drawCenteredText(UI_12_FONT_ID, messageY, line, true, EpdFontFamily::BOLD);

  // The keyboard, below the message line.
  const int keyboardHeight = KEY_ROWS * KEY_HEIGHT + (KEY_ROWS - 1) * KEY_GAP;
  const int keyboardY = area.y + area.height - keyboardHeight - 8;
  const int keyWidth = (area.width - 16 - 9 * KEY_GAP) / 10;
  for (int row = 0; row < KEY_ROWS; row++) {
    const int count = rowLength(row);
    // Erase and Enter are wider than a letter.
    int rowWidth = 0;
    for (int column = 0; column < count; column++) {
      const char key = keyAt(row, column);
      rowWidth += (key == '<' || key == '>') ? keyWidth * 3 / 2 : keyWidth;
    }
    rowWidth += (count - 1) * KEY_GAP;
    int x = (area.width - rowWidth) / 2;
    const int y = keyboardY + row * (KEY_HEIGHT + KEY_GAP);
    for (int column = 0; column < count; column++) {
      const char key = keyAt(row, column);
      const bool special = key == '<' || key == '>';
      const int w = special ? keyWidth * 3 / 2 : keyWidth;
      const bool selected = !over && row == cursorRow && column == cursorColumn;
      if (special) {
        const char* label = key == '<' ? tr(STR_WORDLE_ERASE) : tr(STR_WORDLE_ENTER);
        drawCell(renderer, x, y, w, KEY_HEIGHT, label, Mark::Unknown, false, selected, SMALL_FONT_ID);
      } else {
        letter[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(key)));
        drawCell(renderer, x, y, w, KEY_HEIGHT, letter, keyboard.of(key), false, selected, UI_10_FONT_ID, true);
      }
      x += w + KEY_GAP;
    }
  }

  if (over) {
    game_draw::drawHints(renderer, mappedInput, tr(STR_GAME_EXIT), tr(STR_GAME_NEW), "", "");
  } else {
    game_draw::drawHints(renderer, mappedInput, typed > 0 ? tr(STR_WORDLE_ERASE) : tr(STR_GAME_EXIT), tr(STR_GAME_TYPE),
                         "<", ">");
  }
  renderer.displayBuffer(fullRefresh ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  fullRefresh = false;
}
