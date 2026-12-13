#include "Chess.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace games::chess {

namespace {

constexpr int8_t KNIGHT_STEPS[8] = {33, 31, 18, 14, -14, -18, -31, -33};
constexpr int8_t KING_STEPS[8] = {1, 15, 16, 17, -1, -15, -16, -17};
constexpr int8_t BISHOP_DIRS[4] = {15, 17, -15, -17};
constexpr int8_t ROOK_DIRS[4] = {1, 16, -1, -16};

constexpr uint8_t CASTLE_WK = 1, CASTLE_WQ = 2, CASTLE_BK = 4, CASTLE_BQ = 8;

// Zobrist keys computed on the fly (splitmix64), so no 6 KB table in RAM.
uint64_t mix(uint64_t x) {
  x += 0x9E3779B97F4A7C15ULL;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
  return x ^ (x >> 31);
}
uint64_t pieceKey(uint8_t piece, uint8_t sq) { return mix(static_cast<uint64_t>(piece) * 64 + index64(sq)); }
uint64_t castleKey(uint8_t castle) { return castle ? mix(0x10000 + castle) : 0; }
uint64_t epKey(uint8_t ep) { return ep == NO_SQUARE ? 0 : mix(0x20000 + fileOf(ep)); }
const uint64_t SIDE_KEY = mix(0x30000);

uint8_t castleMaskFor(uint8_t sq) {
  switch (sq) {
    case 0x04:
      return CASTLE_WK | CASTLE_WQ;
    case 0x07:
      return CASTLE_WK;
    case 0x00:
      return CASTLE_WQ;
    case 0x74:
      return CASTLE_BK | CASTLE_BQ;
    case 0x77:
      return CASTLE_BK;
    case 0x70:
      return CASTLE_BQ;
    default:
      return 0;
  }
}

char pieceLetter(uint8_t type) {
  static const char letters[] = " PNBRQK";
  return letters[type & 7];
}

void addMove(Move* out, int& n, uint8_t from, uint8_t to, uint8_t flags, uint8_t promo = NONE) {
  Move& m = out[n++];
  m.from = from;
  m.to = to;
  m.flags = flags;
  m.promo = promo;
}

}  // namespace

void toUci(const Move& m, char out[6]) {
  out[0] = static_cast<char>('a' + fileOf(m.from));
  out[1] = static_cast<char>('1' + rankOf(m.from));
  out[2] = static_cast<char>('a' + fileOf(m.to));
  out[3] = static_cast<char>('1' + rankOf(m.to));
  out[4] = m.promo ? static_cast<char>(std::tolower(pieceLetter(m.promo))) : '\0';
  out[5] = '\0';
}

void Position::setStart() { setFen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"); }

bool Position::setFen(const char* fen) {
  Position p;
  std::memset(p.board, 0, sizeof(p.board));
  int rank = 7, file = 0;
  const char* c = fen;
  bool kings[2] = {false, false};
  for (; *c && *c != ' '; c++) {
    if (*c == '/') {
      rank--;
      file = 0;
      if (rank < 0) return false;
      continue;
    }
    if (*c >= '1' && *c <= '8') {
      file += *c - '0';
      continue;
    }
    const char* letters = "pnbrqk";
    const char* found = std::strchr(letters, std::tolower(static_cast<unsigned char>(*c)));
    if (found == nullptr || file > 7) return false;
    const uint8_t color = std::isupper(static_cast<unsigned char>(*c)) ? WHITE : BLACK;
    const uint8_t type = static_cast<uint8_t>(found - letters + 1);
    const uint8_t sq = square(file, rank);
    p.board[sq] = makePiece(color, type);
    if (type == KING) {
      p.king[color] = sq;
      kings[color] = true;
    }
    file++;
  }
  if (!kings[0] || !kings[1]) return false;
  while (*c == ' ') c++;
  p.side = (*c == 'b') ? BLACK : WHITE;
  if (*c) c++;
  while (*c == ' ') c++;
  p.castle = 0;
  for (; *c && *c != ' '; c++) {
    if (*c == 'K') p.castle |= CASTLE_WK;
    if (*c == 'Q') p.castle |= CASTLE_WQ;
    if (*c == 'k') p.castle |= CASTLE_BK;
    if (*c == 'q') p.castle |= CASTLE_BQ;
  }
  // Drop castling rights the pieces can't have (keeps hand-written FENs safe).
  if (p.board[0x04] != makePiece(WHITE, KING)) p.castle &= ~(CASTLE_WK | CASTLE_WQ);
  if (p.board[0x07] != makePiece(WHITE, ROOK)) p.castle &= ~CASTLE_WK;
  if (p.board[0x00] != makePiece(WHITE, ROOK)) p.castle &= ~CASTLE_WQ;
  if (p.board[0x74] != makePiece(BLACK, KING)) p.castle &= ~(CASTLE_BK | CASTLE_BQ);
  if (p.board[0x77] != makePiece(BLACK, ROOK)) p.castle &= ~CASTLE_BK;
  if (p.board[0x70] != makePiece(BLACK, ROOK)) p.castle &= ~CASTLE_BQ;
  while (*c == ' ') c++;
  p.ep = NO_SQUARE;
  if (c[0] >= 'a' && c[0] <= 'h' && c[1] >= '1' && c[1] <= '8') {
    p.ep = square(c[0] - 'a', c[1] - '1');
    c += 2;
  } else if (*c == '-') {
    c++;
  }
  int half = 0, full = 1;
  if (*c) std::sscanf(c, "%d %d", &half, &full);
  p.halfmove = static_cast<uint8_t>(half < 0 ? 0 : (half > 255 ? 255 : half));
  p.fullmove = static_cast<uint16_t>(full < 1 ? 1 : full);
  p.recomputeHash();
  *this = p;
  return true;
}

void Position::toFen(char* out, size_t size) const {
  char buf[96];
  int n = 0;
  for (int rank = 7; rank >= 0; rank--) {
    int empty = 0;
    for (int file = 0; file < 8; file++) {
      const uint8_t piece = board[square(file, rank)];
      if (piece == NONE) {
        empty++;
        continue;
      }
      if (empty) buf[n++] = static_cast<char>('0' + empty);
      empty = 0;
      const char letter = pieceLetter(typeOf(piece));
      buf[n++] = colorOf(piece) == WHITE ? letter : static_cast<char>(std::tolower(letter));
    }
    if (empty) buf[n++] = static_cast<char>('0' + empty);
    if (rank) buf[n++] = '/';
  }
  buf[n++] = ' ';
  buf[n++] = side == WHITE ? 'w' : 'b';
  buf[n++] = ' ';
  if (!castle) buf[n++] = '-';
  if (castle & CASTLE_WK) buf[n++] = 'K';
  if (castle & CASTLE_WQ) buf[n++] = 'Q';
  if (castle & CASTLE_BK) buf[n++] = 'k';
  if (castle & CASTLE_BQ) buf[n++] = 'q';
  buf[n++] = ' ';
  if (ep == NO_SQUARE) {
    buf[n++] = '-';
  } else {
    buf[n++] = static_cast<char>('a' + fileOf(ep));
    buf[n++] = static_cast<char>('1' + rankOf(ep));
  }
  buf[n] = '\0';
  std::snprintf(out, size, "%s %d %d", buf, halfmove, fullmove);
}

void Position::recomputeHash() {
  uint64_t h = 0;
  for (int sq = 0; sq < 128; sq++) {
    if (!onBoard(sq) || board[sq] == NONE) continue;
    h ^= pieceKey(board[sq], static_cast<uint8_t>(sq));
  }
  h ^= castleKey(castle) ^ epKey(ep);
  if (side == BLACK) h ^= SIDE_KEY;
  hash = h;
}

bool Position::attacked(uint8_t sq, uint8_t by) const {
  static constexpr int8_t WHITE_PAWN_FROM[2] = {-15, -17};  // a white pawn attacks up the board
  static constexpr int8_t BLACK_PAWN_FROM[2] = {15, 17};
  const auto hitFrom = [&](const int8_t* steps, const int count, const uint8_t piece) {
    return std::any_of(steps, steps + count, [&](const int d) {
      const int s = sq + d;
      return onBoard(s) && board[s] == piece;
    });
  };
  if (hitFrom(by == WHITE ? WHITE_PAWN_FROM : BLACK_PAWN_FROM, 2, makePiece(by, PAWN))) return true;
  if (hitFrom(KNIGHT_STEPS, 8, makePiece(by, KNIGHT))) return true;
  if (hitFrom(KING_STEPS, 8, makePiece(by, KING))) return true;
  const uint8_t bishop = makePiece(by, BISHOP), rook = makePiece(by, ROOK), queen = makePiece(by, QUEEN);
  for (int d : BISHOP_DIRS) {
    for (int s = sq + d; onBoard(s); s += d) {
      const uint8_t p = board[s];
      if (p == NONE) continue;
      if (p == bishop || p == queen) return true;
      break;
    }
  }
  for (int d : ROOK_DIRS) {
    for (int s = sq + d; onBoard(s); s += d) {
      const uint8_t p = board[s];
      if (p == NONE) continue;
      if (p == rook || p == queen) return true;
      break;
    }
  }
  return false;
}

int Position::generate(Move* out, bool capturesOnly) const {
  int n = 0;
  const uint8_t us = side, them = side ^ 1;
  const int up = us == WHITE ? 16 : -16;
  const int startRank = us == WHITE ? 1 : 6;
  const int lastRank = us == WHITE ? 7 : 0;
  for (int from = 0; from < 128; from++) {
    if (!onBoard(from)) {
      from += 7;
      continue;
    }
    const uint8_t piece = board[from];
    if (piece == NONE || colorOf(piece) != us) continue;
    const uint8_t f = static_cast<uint8_t>(from);
    switch (typeOf(piece)) {
      case PAWN: {
        const int one = from + up;
        if (onBoard(one) && board[one] == NONE) {
          if (rankOf(static_cast<uint8_t>(one)) == lastRank) {
            for (uint8_t promo : {QUEEN, ROOK, BISHOP, KNIGHT}) {
              if (!capturesOnly || promo == QUEEN) addMove(out, n, f, static_cast<uint8_t>(one), 0, promo);
            }
          } else if (!capturesOnly) {
            addMove(out, n, f, static_cast<uint8_t>(one), 0);
            const int two = one + up;
            if (rankOf(f) == startRank && board[two] == NONE)
              addMove(out, n, f, static_cast<uint8_t>(two), DOUBLE_PUSH);
          }
        }
        for (int dx : {-1, 1}) {
          const int to = from + up + dx;
          if (!onBoard(to)) continue;
          const uint8_t target = board[to];
          if (target != NONE && colorOf(target) == them) {
            if (rankOf(static_cast<uint8_t>(to)) == lastRank) {
              for (uint8_t promo : {QUEEN, ROOK, BISHOP, KNIGHT})
                addMove(out, n, f, static_cast<uint8_t>(to), CAPTURE, promo);
            } else {
              addMove(out, n, f, static_cast<uint8_t>(to), CAPTURE);
            }
          } else if (to == ep) {
            addMove(out, n, f, static_cast<uint8_t>(to), CAPTURE | EN_PASSANT);
          }
        }
        break;
      }
      case KNIGHT:
      case KING: {
        const int8_t* steps = typeOf(piece) == KNIGHT ? KNIGHT_STEPS : KING_STEPS;
        for (int i = 0; i < 8; i++) {
          const int to = from + steps[i];
          if (!onBoard(to)) continue;
          const uint8_t target = board[to];
          if (target == NONE) {
            if (!capturesOnly) addMove(out, n, f, static_cast<uint8_t>(to), 0);
          } else if (colorOf(target) == them) {
            addMove(out, n, f, static_cast<uint8_t>(to), CAPTURE);
          }
        }
        if (typeOf(piece) == KING && !capturesOnly) {
          // Castling: rights, empty squares, and no attacked square on the way.
          const uint8_t kingSide = us == WHITE ? CASTLE_WK : CASTLE_BK;
          const uint8_t queenSide = us == WHITE ? CASTLE_WQ : CASTLE_BQ;
          if ((castle & kingSide) && board[from + 1] == NONE && board[from + 2] == NONE && !attacked(f, them) &&
              !attacked(static_cast<uint8_t>(from + 1), them) && !attacked(static_cast<uint8_t>(from + 2), them)) {
            addMove(out, n, f, static_cast<uint8_t>(from + 2), CASTLE);
          }
          if ((castle & queenSide) && board[from - 1] == NONE && board[from - 2] == NONE && board[from - 3] == NONE &&
              !attacked(f, them) && !attacked(static_cast<uint8_t>(from - 1), them) &&
              !attacked(static_cast<uint8_t>(from - 2), them)) {
            addMove(out, n, f, static_cast<uint8_t>(from - 2), CASTLE);
          }
        }
        break;
      }
      default: {
        const uint8_t type = typeOf(piece);
        const int8_t* dirs = nullptr;
        int dirCount = 0;
        if (type == BISHOP) {
          dirs = BISHOP_DIRS;
          dirCount = 4;
        } else if (type == ROOK) {
          dirs = ROOK_DIRS;
          dirCount = 4;
        }
        for (int pass = 0; pass < (type == QUEEN ? 2 : 1); pass++) {
          if (type == QUEEN) {
            dirs = pass == 0 ? BISHOP_DIRS : ROOK_DIRS;
            dirCount = 4;
          }
          for (int i = 0; i < dirCount; i++) {
            for (int to = from + dirs[i]; onBoard(to); to += dirs[i]) {
              const uint8_t target = board[to];
              if (target == NONE) {
                if (!capturesOnly) addMove(out, n, f, static_cast<uint8_t>(to), 0);
                continue;
              }
              if (colorOf(target) == them) addMove(out, n, f, static_cast<uint8_t>(to), CAPTURE);
              break;
            }
          }
        }
        break;
      }
    }
  }
  return n;
}

bool Position::make(const Move& m, Undo& u) {
  const uint8_t us = side;
  const uint8_t piece = board[m.from];
  u.castle = castle;
  u.ep = ep;
  u.halfmove = halfmove;
  u.hash = hash;
  u.captured = NONE;

  uint64_t h = hash ^ castleKey(castle) ^ epKey(ep) ^ SIDE_KEY;
  h ^= pieceKey(piece, m.from);
  if (m.flags & EN_PASSANT) {
    const uint8_t capSq = static_cast<uint8_t>(us == WHITE ? m.to - 16 : m.to + 16);
    u.captured = board[capSq];
    board[capSq] = NONE;
    h ^= pieceKey(u.captured, capSq);
  } else if (board[m.to] != NONE) {
    u.captured = board[m.to];
    h ^= pieceKey(u.captured, m.to);
  }
  const uint8_t placed = m.promo ? makePiece(us, m.promo) : piece;
  board[m.to] = placed;
  board[m.from] = NONE;
  h ^= pieceKey(placed, m.to);
  if (m.flags & CASTLE) {
    const bool kingSide = m.to > m.from;
    const uint8_t rookFrom = static_cast<uint8_t>(kingSide ? m.from + 3 : m.from - 4);
    const uint8_t rookTo = static_cast<uint8_t>(kingSide ? m.from + 1 : m.from - 1);
    const uint8_t rook = board[rookFrom];
    board[rookTo] = rook;
    board[rookFrom] = NONE;
    h ^= pieceKey(rook, rookFrom) ^ pieceKey(rook, rookTo);
  }
  if (typeOf(piece) == KING) king[us] = m.to;
  castle &= static_cast<uint8_t>(~(castleMaskFor(m.from) | castleMaskFor(m.to)));
  ep = (m.flags & DOUBLE_PUSH) ? static_cast<uint8_t>((m.from + m.to) / 2) : NO_SQUARE;
  halfmove =
      (typeOf(piece) == PAWN || u.captured != NONE) ? 0 : static_cast<uint8_t>(halfmove < 255 ? halfmove + 1 : 255);
  if (us == BLACK) fullmove++;
  side = us ^ 1;
  h ^= castleKey(castle) ^ epKey(ep);
  hash = h;

  if (attacked(king[us], side)) {
    unmake(m, u);
    return false;
  }
  return true;
}

void Position::unmake(const Move& m, const Undo& u) {
  side ^= 1;
  const uint8_t us = side;
  if (us == BLACK) fullmove--;
  const uint8_t placed = board[m.to];
  const uint8_t piece = m.promo ? makePiece(us, PAWN) : placed;
  board[m.from] = piece;
  board[m.to] = NONE;
  if (m.flags & EN_PASSANT) {
    board[us == WHITE ? m.to - 16 : m.to + 16] = u.captured;
  } else {
    board[m.to] = u.captured;
  }
  if (m.flags & CASTLE) {
    const bool kingSide = m.to > m.from;
    const uint8_t rookFrom = static_cast<uint8_t>(kingSide ? m.from + 3 : m.from - 4);
    const uint8_t rookTo = static_cast<uint8_t>(kingSide ? m.from + 1 : m.from - 1);
    board[rookFrom] = board[rookTo];
    board[rookTo] = NONE;
  }
  if (typeOf(piece) == KING) king[us] = m.from;
  castle = u.castle;
  ep = u.ep;
  halfmove = u.halfmove;
  hash = u.hash;
}

int Position::legalMoves(Move* out) const {
  // Filters in place so callers need only the one move array on the stack.
  const int count = generate(out, false);
  Position copy = *this;
  int n = 0;
  for (int i = 0; i < count; i++) {
    Undo u;
    if (copy.make(out[i], u)) {
      copy.unmake(out[i], u);
      out[n++] = out[i];
    }
  }
  return n;
}

bool Position::hasLegalMove() const {
  Move moves[MAX_MOVES];
  const int count = generate(moves, false);
  Position copy = *this;
  for (int i = 0; i < count; i++) {
    Undo u;
    if (copy.make(moves[i], u)) return true;
  }
  return false;
}

bool Position::findMove(uint8_t from, uint8_t to, uint8_t promo, Move& out) const {
  Move moves[MAX_MOVES];
  const int count = legalMoves(moves);
  for (int i = 0; i < count; i++) {
    if (moves[i].from != from || moves[i].to != to) continue;
    if (moves[i].promo != NONE && moves[i].promo != (promo == NONE ? static_cast<uint8_t>(QUEEN) : promo)) continue;
    out = moves[i];
    return true;
  }
  return false;
}

bool Position::parseUci(const char* uci, Move& out) const {
  if (std::strlen(uci) < 4) return false;
  if (uci[0] < 'a' || uci[0] > 'h' || uci[2] < 'a' || uci[2] > 'h') return false;
  if (uci[1] < '1' || uci[1] > '8' || uci[3] < '1' || uci[3] > '8') return false;
  uint8_t promo = NONE;
  switch (uci[4]) {
    case 'q':
      promo = QUEEN;
      break;
    case 'r':
      promo = ROOK;
      break;
    case 'b':
      promo = BISHOP;
      break;
    case 'n':
      promo = KNIGHT;
      break;
    default:
      break;
  }
  return findMove(square(uci[0] - 'a', uci[1] - '1'), square(uci[2] - 'a', uci[3] - '1'), promo, out);
}

void Position::toSan(const Move& m, char* out, size_t size) const {
  char buf[12];
  int n = 0;
  const uint8_t piece = board[m.from];
  const uint8_t type = typeOf(piece);
  if (m.flags & CASTLE) {
    const char* text = m.to > m.from ? "O-O" : "O-O-O";
    std::memcpy(buf, text, std::strlen(text));
    n = static_cast<int>(std::strlen(text));
  } else {
    if (type == PAWN) {
      if (m.flags & CAPTURE) buf[n++] = static_cast<char>('a' + fileOf(m.from));
    } else {
      buf[n++] = pieceLetter(type);
      // Disambiguate between two identical pieces that can reach the square.
      Move moves[MAX_MOVES];
      const int count = legalMoves(moves);
      bool clash = false, sameFile = false, sameRank = false;
      for (int i = 0; i < count; i++) {
        const Move& o = moves[i];
        if (o.to != m.to || o.from == m.from || board[o.from] != piece) continue;
        clash = true;
        if (fileOf(o.from) == fileOf(m.from)) sameFile = true;
        if (rankOf(o.from) == rankOf(m.from)) sameRank = true;
      }
      if (clash) {
        if (!sameFile) {
          buf[n++] = static_cast<char>('a' + fileOf(m.from));
        } else if (!sameRank) {
          buf[n++] = static_cast<char>('1' + rankOf(m.from));
        } else {
          buf[n++] = static_cast<char>('a' + fileOf(m.from));
          buf[n++] = static_cast<char>('1' + rankOf(m.from));
        }
      }
    }
    if (m.flags & CAPTURE) buf[n++] = 'x';
    buf[n++] = static_cast<char>('a' + fileOf(m.to));
    buf[n++] = static_cast<char>('1' + rankOf(m.to));
    if (m.promo) {
      buf[n++] = '=';
      buf[n++] = pieceLetter(m.promo);
    }
  }
  Position after = *this;
  Undo u;
  if (after.make(m, u) && after.inCheck()) {
    buf[n++] = after.hasLegalMove() ? '+' : '#';
  }
  buf[n] = '\0';
  std::snprintf(out, size, "%s", buf);
}

bool Position::insufficientMaterial() const {
  int minors = 0;
  int bishopColors[2] = {0, 0};
  for (int sq = 0; sq < 128; sq++) {
    if (!onBoard(sq)) continue;
    const uint8_t p = board[sq];
    switch (typeOf(p)) {
      case NONE:
      case KING:
        break;
      case KNIGHT:
        minors++;
        break;
      case BISHOP:
        minors++;
        bishopColors[(fileOf(static_cast<uint8_t>(sq)) + rankOf(static_cast<uint8_t>(sq))) & 1]++;
        break;
      default:
        return false;  // a pawn, rook or queen can still mate
    }
  }
  if (minors <= 1) return true;
  // Only bishops, all on one colour of square.
  int bishops = bishopColors[0] + bishopColors[1];
  return bishops == minors && (bishopColors[0] == 0 || bishopColors[1] == 0);
}

}  // namespace games::chess
