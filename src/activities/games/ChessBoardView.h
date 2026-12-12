#pragma once

#include <GfxRenderer.h>

#include <cstdint>

#include "games/Chess.h"

class MappedInputManager;

// The chess board on screen and the way a move is picked with buttons: the
// cursor steps through your pieces that can move (Left/Right or the side
// buttons), Confirm picks one, the cursor then steps through its squares,
// and Confirm plays the move. A pawn reaching the last rank then offers
// Queen, Rook, Bishop and Knight the same way. Back steps out again.
class ChessBoardView {
 public:
  enum class Stage : uint8_t { Waiting, Piece, Target, Promotion };
  enum class Input : uint8_t { None, Changed, Moved, BackAtTop };

  // Starts the human's turn in this position.
  void beginTurn(const games::chess::Position& position);
  void endTurn() { stage_ = Stage::Waiting; }
  Stage stage() const { return stage_; }

  // Moved: `out` holds the chosen legal move. BackAtTop: Back with nothing to
  // step out of (the caller opens its menu).
  Input handleInput(MappedInputManager& input, games::chess::Move& out);

  void setFlipped(bool flipped) { flipped_ = flipped; }
  bool flipped() const { return flipped_; }

  // The board, `squareSize` per square, top-left at (x, y).
  void draw(const GfxRenderer& renderer, int x, int y, int squareSize, const games::chess::Position& position,
            const games::chess::Move& lastMove) const;

  // The promotion piece on offer, for the status line.
  uint8_t promotionChoice() const { return PROMOTIONS[promoIndex_]; }

 private:
  static constexpr uint8_t PROMOTIONS[4] = {games::chess::QUEEN, games::chess::ROOK, games::chess::BISHOP,
                                            games::chess::KNIGHT};

  int displayOrder(uint8_t sq) const;
  void collectTargets();
  void step(int delta);

  games::chess::Move legal_[games::chess::MAX_MOVES];
  int legalCount_ = 0;
  uint8_t pieces_[16] = {};  // squares of pieces that can move, in screen reading order
  int pieceCount_ = 0;
  int pieceIndex_ = 0;
  uint8_t targets_[32] = {};  // destination squares of the chosen piece
  int targetCount_ = 0;
  int targetIndex_ = 0;
  int promoIndex_ = 0;
  uint8_t lastPieceSquare_ = games::chess::NO_SQUARE;
  Stage stage_ = Stage::Waiting;
  bool flipped_ = false;
};
