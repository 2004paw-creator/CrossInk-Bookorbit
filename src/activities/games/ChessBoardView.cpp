#include "ChessBoardView.h"

#include "MappedInputManager.h"

#include "GameDraw.h"
#include "fontIds.h"
#include "games/ChessPieces.h"

using namespace games::chess;

namespace {

void drawSprite(const GfxRenderer& renderer, const uint8_t* bits, const int x, const int y, const bool black) {
  constexpr int rowBytes = sprites::SIZE / 8;
  for (int row = 0; row < sprites::SIZE; row++) {
    for (int b = 0; b < rowBytes; b++) {
      const uint8_t v = bits[row * rowBytes + b];
      if (v == 0) continue;
      for (int k = 0; k < 8; k++) {
        if (v & (0x80 >> k)) renderer.drawPixel(x + b * 8 + k, y + row, black);
      }
    }
  }
}

void drawCornerMarks(const GfxRenderer& renderer, const int x, const int y, const int size) {
  // Four filled corner triangles: "this piece can be taken".
  const int t = size / 4;
  for (int i = 0; i < t; i++) {
    const int len = t - i;
    renderer.fillRect(x, y + i, len, 1, true);
    renderer.fillRect(x + size - len, y + i, len, 1, true);
    renderer.fillRect(x, y + size - 1 - i, len, 1, true);
    renderer.fillRect(x + size - len, y + size - 1 - i, len, 1, true);
  }
}

}  // namespace

constexpr uint8_t ChessBoardView::PROMOTIONS[4];

int ChessBoardView::displayOrder(const uint8_t sq) const {
  const int row = flipped_ ? rankOf(sq) : 7 - rankOf(sq);
  const int col = flipped_ ? 7 - fileOf(sq) : fileOf(sq);
  return row * 8 + col;
}

void ChessBoardView::beginTurn(const Position& position) {
  legalCount_ = position.legalMoves(legal_);
  pieceCount_ = 0;
  for (int i = 0; i < legalCount_; i++) {
    const uint8_t from = legal_[i].from;
    bool seen = false;
    for (int j = 0; j < pieceCount_; j++) seen = seen || pieces_[j] == from;
    if (!seen && pieceCount_ < 16) pieces_[pieceCount_++] = from;
  }
  // Screen reading order, so stepping goes left to right, top to bottom.
  for (int i = 1; i < pieceCount_; i++) {
    const uint8_t v = pieces_[i];
    int j = i - 1;
    while (j >= 0 && displayOrder(pieces_[j]) > displayOrder(v)) {
      pieces_[j + 1] = pieces_[j];
      j--;
    }
    pieces_[j + 1] = v;
  }
  // Stay on the piece moved last time if it can still move.
  pieceIndex_ = 0;
  for (int i = 0; i < pieceCount_; i++) {
    if (pieces_[i] == lastPieceSquare_) pieceIndex_ = i;
  }
  stage_ = pieceCount_ ? Stage::Piece : Stage::Waiting;
}

void ChessBoardView::collectTargets() {
  targetCount_ = 0;
  const uint8_t from = pieces_[pieceIndex_];
  for (int i = 0; i < legalCount_; i++) {
    if (legal_[i].from != from) continue;
    bool seen = false;
    for (int j = 0; j < targetCount_; j++) seen = seen || targets_[j] == legal_[i].to;
    if (!seen && targetCount_ < 32) targets_[targetCount_++] = legal_[i].to;
  }
  for (int i = 1; i < targetCount_; i++) {
    const uint8_t v = targets_[i];
    int j = i - 1;
    while (j >= 0 && displayOrder(targets_[j]) > displayOrder(v)) {
      targets_[j + 1] = targets_[j];
      j--;
    }
    targets_[j + 1] = v;
  }
  targetIndex_ = 0;
}

void ChessBoardView::step(const int delta) {
  switch (stage_) {
    case Stage::Piece:
      pieceIndex_ = (pieceIndex_ + delta + pieceCount_) % pieceCount_;
      break;
    case Stage::Target:
      targetIndex_ = (targetIndex_ + delta + targetCount_) % targetCount_;
      break;
    case Stage::Promotion:
      promoIndex_ = (promoIndex_ + delta + 4) % 4;
      break;
    default:
      break;
  }
}

ChessBoardView::Input ChessBoardView::handleInput(MappedInputManager& input, Move& out) {
  using Button = MappedInputManager::Button;
  if (stage_ == Stage::Waiting) {
    return input.wasReleased(Button::Back) ? Input::BackAtTop : Input::None;
  }
  if (input.wasReleased(Button::Back)) {
    if (stage_ == Stage::Piece) return Input::BackAtTop;
    stage_ = stage_ == Stage::Promotion ? Stage::Target : Stage::Piece;
    return Input::Changed;
  }
  const bool next = input.wasReleased(Button::Right) || input.wasReleased(Button::Down) ||
                    input.wasReleased(Button::PageForward);
  const bool previous =
      input.wasReleased(Button::Left) || input.wasReleased(Button::Up) || input.wasReleased(Button::PageBack);
  if (next || previous) {
    step(next ? 1 : -1);
    return Input::Changed;
  }
  if (!input.wasReleased(Button::Confirm)) return Input::None;

  switch (stage_) {
    case Stage::Piece:
      collectTargets();
      if (targetCount_ == 0) return Input::None;
      stage_ = Stage::Target;
      return Input::Changed;
    case Stage::Target: {
      const uint8_t from = pieces_[pieceIndex_], to = targets_[targetIndex_];
      // A pawn on the last rank has four moves to this square: ask which.
      for (int i = 0; i < legalCount_; i++) {
        if (legal_[i].from == from && legal_[i].to == to && legal_[i].promo != NONE) {
          promoIndex_ = 0;
          stage_ = Stage::Promotion;
          return Input::Changed;
        }
      }
      for (int i = 0; i < legalCount_; i++) {
        if (legal_[i].from == from && legal_[i].to == to) {
          out = legal_[i];
          lastPieceSquare_ = to;
          stage_ = Stage::Waiting;
          return Input::Moved;
        }
      }
      return Input::None;
    }
    case Stage::Promotion: {
      const uint8_t from = pieces_[pieceIndex_], to = targets_[targetIndex_];
      for (int i = 0; i < legalCount_; i++) {
        if (legal_[i].from == from && legal_[i].to == to && legal_[i].promo == PROMOTIONS[promoIndex_]) {
          out = legal_[i];
          lastPieceSquare_ = to;
          stage_ = Stage::Waiting;
          return Input::Moved;
        }
      }
      return Input::None;
    }
    default:
      return Input::None;
  }
}

void ChessBoardView::draw(const GfxRenderer& renderer, const int x0, const int y0, const int sq,
                          const Position& position, const Move& lastMove) const {
  const uint8_t selected = (stage_ == Stage::Target || stage_ == Stage::Promotion) ? pieces_[pieceIndex_] : NO_SQUARE;
  uint8_t cursor = NO_SQUARE;
  if (stage_ == Stage::Piece) cursor = pieces_[pieceIndex_];
  if (stage_ == Stage::Target || stage_ == Stage::Promotion) cursor = targets_[targetIndex_];
  const uint8_t checkedKing = position.inCheck() ? position.king[position.side] : NO_SQUARE;
  const int inset = (sq - sprites::SIZE) / 2;

  for (int row = 0; row < 8; row++) {
    for (int col = 0; col < 8; col++) {
      const int file = flipped_ ? 7 - col : col;
      const int rank = flipped_ ? row : 7 - row;
      const uint8_t s = square(file, rank);
      const int x = x0 + col * sq, y = y0 + row * sq;
      const bool dark = ((file + rank) & 1) == 0;

      if (dark) renderer.fillRectDither(x, y, sq, sq, Color::LightGray);
      if (s == selected || s == checkedKing) {
        // A dark ring, so the piece itself keeps its contrast.
        const int ring = sq / 9;
        renderer.fillRectDither(x, y, sq, ring, Color::DarkGray);
        renderer.fillRectDither(x, y + sq - ring, sq, ring, Color::DarkGray);
        renderer.fillRectDither(x, y + ring, ring, sq - 2 * ring, Color::DarkGray);
        renderer.fillRectDither(x + sq - ring, y + ring, ring, sq - 2 * ring, Color::DarkGray);
      }
      if (!lastMove.isNull() && (s == lastMove.from || s == lastMove.to)) {
        renderer.drawRect(x + 2, y + 2, sq - 4, sq - 4, 2, true);
      }

      uint8_t piece = position.board[s];
      // Show the promotion piece on offer in place of the pawn's target.
      if (stage_ == Stage::Promotion && s == cursor) piece = makePiece(position.side, PROMOTIONS[promoIndex_]);
      if (stage_ == Stage::Promotion && s == selected) piece = NONE;
      if (piece != NONE) {
        const uint8_t* planes = &sprites::PIECES[colorOf(piece)][typeOf(piece) - 1][0][0];
        drawSprite(renderer, planes, x + inset, y + inset, false);
        drawSprite(renderer, planes + sprites::BYTES, x + inset, y + inset, true);
      }

      // Where the chosen piece can go.
      if (stage_ == Stage::Target) {
        for (int i = 0; i < targetCount_; i++) {
          if (targets_[i] != s) continue;
          if (position.board[s] != NONE) {
            drawCornerMarks(renderer, x, y, sq);
          } else {
            game_draw::fillCircle(renderer, x + sq / 2, y + sq / 2, sq / 7 + 1, false);
            game_draw::fillCircle(renderer, x + sq / 2, y + sq / 2, sq / 7 - 1, true);
          }
        }
      }

      if (s == cursor) {
        renderer.drawRect(x, y, sq, sq, 4, true);
        renderer.drawRect(x + 4, y + 4, sq - 8, sq - 8, 1, false);
      }

      // Coordinates along the left and bottom edges.
      if (col == 0) {
        const char label[2] = {static_cast<char>('1' + rank), '\0'};
        renderer.drawText(SMALL_FONT_ID, x + 2, y + 1, label, true);
      }
      if (row == 7) {
        const char label[2] = {static_cast<char>('a' + file), '\0'};
        const int h = renderer.getLineHeight(SMALL_FONT_ID);
        renderer.drawText(SMALL_FONT_ID, x + sq - renderer.getTextWidth(SMALL_FONT_ID, label) - 2, y + sq - h, label,
                          true);
      }
    }
  }
  renderer.drawRect(x0 - 2, y0 - 2, sq * 8 + 4, sq * 8 + 4, 2, true);
}
