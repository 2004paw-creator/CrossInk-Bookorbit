#include "ChessPuzzles.h"

#include <cmath>
#include <cstring>

#include "ChessPuzzleData.h"

namespace games::chess::puzzles {

namespace data = puzzle_data;

namespace {

const uint8_t* record(int index) { return &data::RECORDS[static_cast<size_t>(index) * data::RECORD_BYTES]; }

uint8_t toSquare(int index64) { return square(index64 & 7, index64 >> 3); }

}  // namespace

int count() { return data::COUNT; }

int ratingAt(const int index) {
  const uint8_t* r = record(index);
  return r[34] | (r[35] << 8);
}

uint8_t themeOf(const int index) { return record(index)[36]; }

bool load(const int index, Puzzle& out) {
  if (index < 0 || index >= data::COUNT) return false;
  const uint8_t* r = record(index);
  Position& p = out.start;
  std::memset(p.board, 0, sizeof(p.board));
  bool kings[2] = {false, false};
  for (int i = 0; i < 64; i++) {
    const uint8_t code = (r[i / 2] >> (4 * (i % 2))) & 0x0F;
    if (code == 0) continue;
    const uint8_t sq = toSquare(i);
    p.board[sq] = code;
    if (typeOf(code) == KING) {
      p.king[colorOf(code)] = sq;
      kings[colorOf(code)] = true;
    }
  }
  if (!kings[0] || !kings[1]) return false;
  p.side = (r[32] & 1) ? BLACK : WHITE;
  p.castle = static_cast<uint8_t>((r[32] >> 1) & 0x0F);
  const int epFile = r[33] & 0x0F;
  // The en-passant square is behind the pawn that just moved two squares.
  p.ep = epFile ? square(epFile - 1, p.side == WHITE ? 5 : 2) : NO_SQUARE;
  p.halfmove = 0;
  p.fullmove = 1;
  p.recomputeHash();
  out.moveCount = r[33] >> 4;
  if (out.moveCount < 2 || out.moveCount > MAX_MOVES) return false;
  for (int i = 0; i < out.moveCount; i++) {
    const int v = r[38 + 2 * i] | (r[39 + 2 * i] << 8);
    static const uint8_t PROMO[5] = {NONE, KNIGHT, BISHOP, ROOK, QUEEN};
    Move& m = out.moves[i];
    m.from = toSquare(v & 63);
    m.to = toSquare((v >> 6) & 63);
    const int promo = (v >> 12) & 7;
    m.promo = promo <= 4 ? PROMO[promo] : static_cast<uint8_t>(NONE);
    m.flags = 0;
  }
  out.rating = ratingAt(index);
  out.theme = r[36];
  return true;
}

int updateRating(const int playerRating, const int puzzleRating, const bool solved, const int gamesPlayed) {
  const float expected = 1.0f / (1.0f + std::pow(10.0f, static_cast<float>(puzzleRating - playerRating) / 400.0f));
  const float k = gamesPlayed < 10 ? 60.0f : (gamesPlayed < 30 ? 40.0f : 24.0f);
  int next = playerRating + static_cast<int>(std::lround(k * ((solved ? 1.0f : 0.0f) - expected)));
  if (next < 400) next = 400;
  if (next > 3000) next = 3000;
  return next;
}

int pick(const int rating, const uint8_t* seen, const uint32_t random) {
  const int n = data::COUNT;
  if (n == 0) return -1;
  for (int band = 100; band <= 3200; band *= 2) {
    // Puzzles are sorted by rating: count the unseen ones in the band, then
    // take the random-th of them.
    int candidates = 0;
    for (int i = 0; i < n; i++) {
      const int r = ratingAt(i);
      if (r < rating - band || r > rating + band) continue;
      if (seen && (seen[i / 8] & (1 << (i % 8)))) continue;
      candidates++;
    }
    if (candidates == 0) continue;
    int target = static_cast<int>(random % static_cast<uint32_t>(candidates));
    for (int i = 0; i < n; i++) {
      const int r = ratingAt(i);
      if (r < rating - band || r > rating + band) continue;
      if (seen && (seen[i / 8] & (1 << (i % 8)))) continue;
      if (target-- == 0) return i;
    }
  }
  return -1;
}

}  // namespace games::chess::puzzles
