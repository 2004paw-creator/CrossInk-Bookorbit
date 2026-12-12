#pragma once

// Chess rules for the Games menu: a 0x88 board, legal move generation, FEN,
// SAN, and the game-end rules. No heap and no platform code, so the engine
// and the unit tests share it.

#include <cstddef>
#include <cstdint>

namespace games::chess {

// Pieces: type in the low 3 bits, colour in bit 3 (0 = white, 8 = black).
enum PieceType : uint8_t { NONE = 0, PAWN = 1, KNIGHT = 2, BISHOP = 3, ROOK = 4, QUEEN = 5, KING = 6 };
constexpr uint8_t WHITE = 0;
constexpr uint8_t BLACK = 1;
constexpr uint8_t BLACK_BIT = 8;
constexpr uint8_t NO_SQUARE = 0xFF;

inline uint8_t makePiece(uint8_t color, uint8_t type) { return static_cast<uint8_t>((color ? BLACK_BIT : 0) | type); }
inline uint8_t typeOf(uint8_t piece) { return piece & 7; }
inline uint8_t colorOf(uint8_t piece) { return (piece & BLACK_BIT) ? BLACK : WHITE; }

// Squares are 0x88: rank * 16 + file, rank 0 = White's back rank.
inline uint8_t square(int file, int rank) { return static_cast<uint8_t>(rank * 16 + file); }
inline int fileOf(uint8_t sq) { return sq & 7; }
inline int rankOf(uint8_t sq) { return sq >> 4; }
inline bool onBoard(int sq) { return (sq & 0x88) == 0; }
inline int index64(uint8_t sq) { return rankOf(sq) * 8 + fileOf(sq); }

enum MoveFlag : uint8_t { CAPTURE = 1, EN_PASSANT = 2, CASTLE = 4, DOUBLE_PUSH = 8 };

struct Move {
  uint8_t from = 0;
  uint8_t to = 0;
  uint8_t promo = NONE;  // piece type
  uint8_t flags = 0;
  bool operator==(const Move& o) const { return from == o.from && to == o.to && promo == o.promo; }
  bool operator!=(const Move& o) const { return !(*this == o); }
  bool isNull() const { return from == 0 && to == 0; }
};

// A move as plain coordinates ("e2e4", "e7e8q").
void toUci(const Move& m, char out[6]);

struct Undo {
  uint8_t captured;
  uint8_t castle;
  uint8_t ep;
  uint8_t halfmove;
  uint64_t hash;
};

constexpr int MAX_MOVES = 256;

struct Position {
  uint8_t board[128] = {};
  uint8_t side = WHITE;
  uint8_t castle = 0;  // 1 White O-O, 2 White O-O-O, 4 Black O-O, 8 Black O-O-O
  uint8_t ep = NO_SQUARE;
  uint8_t halfmove = 0;
  uint16_t fullmove = 1;
  uint8_t king[2] = {0x04, 0x74};
  uint64_t hash = 0;

  void setStart();
  bool setFen(const char* fen);
  void toFen(char* out, size_t size) const;
  void recomputeHash();

  bool attacked(uint8_t sq, uint8_t byColor) const;
  bool inCheck() const { return attacked(king[side], side ^ 1); }

  // Pseudo-legal moves (the king may be left in check). Returns the count.
  int generate(Move* out, bool capturesOnly) const;
  // Fully legal moves; out must hold MAX_MOVES.
  int legalMoves(Move* out) const;
  bool hasLegalMove() const;

  // Applies a pseudo-legal move. Returns false (and leaves the position as
  // it was) when the move would leave the mover's king in check.
  bool make(const Move& m, Undo& u);
  void unmake(const Move& m, const Undo& u);

  // Finds the legal move with these coordinates; promo NONE picks a queen.
  bool findMove(uint8_t from, uint8_t to, uint8_t promo, Move& out) const;
  bool parseUci(const char* uci, Move& out) const;

  // Standard algebraic notation for a legal move, with + or #.
  void toSan(const Move& m, char* out, size_t size) const;

  bool insufficientMaterial() const;
};

enum class Result : uint8_t { Ongoing, WhiteMates, BlackMates, Stalemate, FiftyMoves, Repetition, NoMaterial };

}  // namespace games::chess
