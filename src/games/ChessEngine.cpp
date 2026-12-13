#include "ChessEngine.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <new>

namespace games::chess {

namespace {

// Piece-square tables, written as seen from White with rank 8 on top
// (index 0 = a8). Values in centipawns.
// clang-format off
const int8_t PST_PAWN[64] = {
   0,  0,  0,  0,  0,  0,  0,  0,
  50, 50, 50, 50, 50, 50, 50, 50,
  10, 10, 20, 30, 30, 20, 10, 10,
   5,  5, 10, 25, 25, 10,  5,  5,
   0,  0,  0, 20, 20,  0,  0,  0,
   5, -5,-10,  0,  0,-10, -5,  5,
   5, 10, 10,-20,-20, 10, 10,  5,
   0,  0,  0,  0,  0,  0,  0,  0};
const int8_t PST_KNIGHT[64] = {
  -50,-40,-30,-30,-30,-30,-40,-50,
  -40,-20,  0,  0,  0,  0,-20,-40,
  -30,  0, 10, 15, 15, 10,  0,-30,
  -30,  5, 15, 20, 20, 15,  5,-30,
  -30,  0, 15, 20, 20, 15,  0,-30,
  -30,  5, 10, 15, 15, 10,  5,-30,
  -40,-20,  0,  5,  5,  0,-20,-40,
  -50,-40,-30,-30,-30,-30,-40,-50};
const int8_t PST_BISHOP[64] = {
  -20,-10,-10,-10,-10,-10,-10,-20,
  -10,  0,  0,  0,  0,  0,  0,-10,
  -10,  0,  5, 10, 10,  5,  0,-10,
  -10,  5,  5, 10, 10,  5,  5,-10,
  -10,  0, 10, 10, 10, 10,  0,-10,
  -10, 10, 10, 10, 10, 10, 10,-10,
  -10,  5,  0,  0,  0,  0,  5,-10,
  -20,-10,-10,-10,-10,-10,-10,-20};
const int8_t PST_ROOK[64] = {
   0,  0,  0,  0,  0,  0,  0,  0,
   5, 10, 10, 10, 10, 10, 10,  5,
  -5,  0,  0,  0,  0,  0,  0, -5,
  -5,  0,  0,  0,  0,  0,  0, -5,
  -5,  0,  0,  0,  0,  0,  0, -5,
  -5,  0,  0,  0,  0,  0,  0, -5,
  -5,  0,  0,  0,  0,  0,  0, -5,
   0,  0,  0,  5,  5,  0,  0,  0};
const int8_t PST_QUEEN[64] = {
  -20,-10,-10, -5, -5,-10,-10,-20,
  -10,  0,  0,  0,  0,  0,  0,-10,
  -10,  0,  5,  5,  5,  5,  0,-10,
   -5,  0,  5,  5,  5,  5,  0, -5,
    0,  0,  5,  5,  5,  5,  0, -5,
  -10,  5,  5,  5,  5,  5,  0,-10,
  -10,  0,  5,  0,  0,  0,  0,-10,
  -20,-10,-10, -5, -5,-10,-10,-20};
const int8_t PST_KING_MID[64] = {
  -30,-40,-40,-50,-50,-40,-40,-30,
  -30,-40,-40,-50,-50,-40,-40,-30,
  -30,-40,-40,-50,-50,-40,-40,-30,
  -30,-40,-40,-50,-50,-40,-40,-30,
  -20,-30,-30,-40,-40,-30,-30,-20,
  -10,-20,-20,-20,-20,-20,-20,-10,
   20, 20,  0,  0,  0,  0, 20, 20,
   20, 30, 10,  0,  0, 10, 30, 20};
const int8_t PST_KING_END[64] = {
  -50,-40,-30,-20,-20,-30,-40,-50,
  -30,-20,-10,  0,  0,-10,-20,-30,
  -30,-10, 20, 30, 30, 20,-10,-30,
  -30,-10, 30, 40, 40, 30,-10,-30,
  -30,-10, 30, 40, 40, 30,-10,-30,
  -30,-10, 20, 30, 30, 20,-10,-30,
  -30,-30,  0,  0,  0,  0,-30,-30,
  -50,-30,-30,-30,-30,-30,-30,-50};
// clang-format on

const int16_t VALUE[7] = {0, 100, 320, 330, 500, 900, 0};
const int8_t PHASE_WEIGHT[7] = {0, 0, 1, 1, 2, 4, 0};
constexpr int FULL_PHASE = 24;

constexpr uint8_t TT_EXACT = 1, TT_LOWER = 2, TT_UPPER = 3;
constexpr int TABLE_ENTRIES = 2048;  // 24 KB; a power of two

int centerDistance(uint8_t sq) {
  const int f = fileOf(sq), r = rankOf(sq);
  const int df = f < 4 ? 3 - f : f - 4;
  const int dr = r < 4 ? 3 - r : r - 4;
  return df + dr;
}

int scoreToTable(int score, int ply) {
  if (score > SCORE_MATE - 200) return score + ply;
  if (score < -SCORE_MATE + 200) return score - ply;
  return score;
}

int scoreFromTable(int score, int ply) {
  if (score > SCORE_MATE - 200) return score - ply;
  if (score < -SCORE_MATE + 200) return score + ply;
  return score;
}

}  // namespace

SearchLimits limitsForLevel(int level) {
  SearchLimits l;
  switch (level <= MIN_LEVEL ? MIN_LEVEL : (level >= MAX_LEVEL ? MAX_LEVEL : level)) {
    case 1:
      l.maxDepth = 1;
      l.noise = 260;
      break;
    case 2:
      l.maxDepth = 1;
      l.noise = 120;
      break;
    case 3:
      l.maxDepth = 2;
      l.noise = 70;
      break;
    case 4:
      l.maxDepth = 3;
      l.noise = 35;
      break;
    case 5:
      l.maxDepth = 4;
      l.noise = 15;
      l.maxMillis = 4000;
      break;
    case 6:
      l.maxDepth = 5;
      l.maxNodes = 120000;
      l.maxMillis = 4000;
      break;
    case 7:
      l.maxDepth = 7;
      l.maxNodes = 400000;
      l.maxMillis = 6000;
      break;
    default:
      l.maxDepth = 32;
      l.maxNodes = 1500000;
      l.maxMillis = 9000;
      break;
  }
  return l;
}

Engine::Engine(const Hooks& hooks) : hooks_(hooks) {
  // The table is a speed-up, not a requirement: without it the engine just
  // searches a little shallower in the same time.
  table_ = new (std::nothrow) TTEntry[TABLE_ENTRIES];
  if (table_ != nullptr) {
    tableMask_ = TABLE_ENTRIES - 1;
    for (int i = 0; i < TABLE_ENTRIES; i++) table_[i] = TTEntry{};
  }
  std::memset(history_, 0, sizeof(history_));
  std::memset(killers_, 0, sizeof(killers_));
  std::memset(scores_, 0, sizeof(scores_));
  std::memset(path_, 0, sizeof(path_));
}

Engine::~Engine() { delete[] table_; }

int Engine::evaluate(const Position& p) {
  int mid[2] = {0, 0}, end[2] = {0, 0};
  int material[2] = {0, 0}, pawns[2] = {0, 0}, bishops[2] = {0, 0};
  int phase = 0;
  for (int sq = 0; sq < 128; sq++) {
    if (!onBoard(sq)) {
      sq += 7;
      continue;
    }
    const uint8_t piece = p.board[sq];
    if (piece == NONE) continue;
    const uint8_t color = colorOf(piece), type = typeOf(piece);
    const uint8_t s = static_cast<uint8_t>(sq);
    // Tables are drawn from White's side, rank 8 first.
    const int idx = color == WHITE ? (7 - rankOf(s)) * 8 + fileOf(s) : rankOf(s) * 8 + fileOf(s);
    phase += PHASE_WEIGHT[type];
    material[color] += VALUE[type];
    int both = VALUE[type];
    switch (type) {
      case PAWN: {
        both += PST_PAWN[idx];
        pawns[color]++;
        const int advance = color == WHITE ? rankOf(s) - 1 : 6 - rankOf(s);
        end[color] += advance * advance * 4;  // pushing pawns matters more as pieces come off
        break;
      }
      case KNIGHT:
        both += PST_KNIGHT[idx];
        break;
      case BISHOP:
        both += PST_BISHOP[idx];
        bishops[color]++;
        break;
      case ROOK:
        both += PST_ROOK[idx];
        break;
      case QUEEN:
        both += PST_QUEEN[idx];
        break;
      case KING:
        mid[color] += PST_KING_MID[idx];
        end[color] += PST_KING_END[idx];
        break;
      default:
        break;
    }
    mid[color] += both;
    end[color] += both;
  }
  for (int c = 0; c < 2; c++) {
    if (bishops[c] >= 2) {
      mid[c] += 30;
      end[c] += 40;
    }
  }
  if (phase > FULL_PHASE) phase = FULL_PHASE;
  int white = (mid[WHITE] * phase + end[WHITE] * (FULL_PHASE - phase)) / FULL_PHASE;
  int black = (mid[BLACK] * phase + end[BLACK] * (FULL_PHASE - phase)) / FULL_PHASE;

  // Mop-up: with a clear material lead and no pawns left for the defender,
  // drive the lone king to the edge and bring our king closer, so the engine
  // can finish a won ending even at a low depth.
  for (int c = 0; c < 2; c++) {
    const int other = c ^ 1;
    if (pawns[other] == 0 && material[c] - material[other] >= 400) {
      const uint8_t loser = p.king[other], winner = p.king[c];
      const int distance =
          (fileOf(loser) > fileOf(winner) ? fileOf(loser) - fileOf(winner) : fileOf(winner) - fileOf(loser)) +
          (rankOf(loser) > rankOf(winner) ? rankOf(loser) - rankOf(winner) : rankOf(winner) - rankOf(loser));
      const int bonus = centerDistance(loser) * 12 + (14 - distance) * 5;
      if (c == WHITE)
        white += bonus;
      else
        black += bonus;
    }
  }
  const int score = white - black + (p.side == WHITE ? 10 : -10);
  return p.side == WHITE ? score : -score;
}

void Engine::poll() {
  if (hooks_.idle) hooks_.idle(hooks_.ctx);
  if (hooks_.cancelled && hooks_.cancelled(hooks_.ctx)) stop_ = true;
  if (limits_.maxNodes && nodes_ >= limits_.maxNodes) stop_ = true;
  if (limits_.maxMillis && hooks_.now && hooks_.now(hooks_.ctx) - startMs_ >= limits_.maxMillis) stop_ = true;
}

bool Engine::repeated() const {
  // Same side to move two, four, ... plies back, within the reversible stretch.
  const int earliest = pathLen_ - pos_.halfmove;
  for (int i = pathLen_ - 2; i >= 0 && i >= earliest; i -= 2) {
    if (path_[i] == pos_.hash) return true;
  }
  return false;
}

void Engine::scoreMoves(int start, int count, const Move& ttMove, int ply) {
  for (int i = start; i < start + count; i++) {
    const Move& m = moves_[i];
    int32_t s;
    if (!ttMove.isNull() && m == ttMove) {
      s = 1000000;
    } else if (m.flags & CAPTURE) {
      const uint8_t victim = (m.flags & EN_PASSANT) ? static_cast<uint8_t>(PAWN) : typeOf(pos_.board[m.to]);
      s = 200000 + VALUE[victim] * 16 - typeOf(pos_.board[m.from]);
      if (m.promo) s += VALUE[m.promo];
    } else if (m.promo) {
      s = 190000 + VALUE[m.promo];
    } else if (ply < MAX_PLY && m == killers_[ply][0]) {
      s = 180000;
    } else if (ply < MAX_PLY && m == killers_[ply][1]) {
      s = 179000;
    } else {
      s = history_[pos_.board[m.from] & 15][index64(m.to)];
    }
    scores_[i] = s;
  }
}

int Engine::pickNext(int from, int end) {
  int best = from;
  for (int i = from + 1; i < end; i++) {
    if (scores_[i] > scores_[best]) best = i;
  }
  if (best != from) {
    const Move m = moves_[from];
    moves_[from] = moves_[best];
    moves_[best] = m;
    const int32_t s = scores_[from];
    scores_[from] = scores_[best];
    scores_[best] = s;
  }
  return from;
}

int Engine::quiesce(int alpha, int beta, int ply) {
  if ((++nodes_ & 1023) == 0) poll();
  if (stop_) return 0;
  const int stand = evaluate(pos_);
  if (ply >= MAX_PLY + 12 || top_ + MAX_MOVES > STACK_MOVES) return stand;
  if (stand >= beta) return stand;
  if (stand > alpha) alpha = stand;

  const int start = top_;
  const int count = pos_.generate(&moves_[start], true);
  top_ += count;
  scoreMoves(start, count, Move{}, MAX_PLY);
  for (int i = start; i < start + count; i++) {
    pickNext(i, start + count);
    const Move m = moves_[i];
    // Skip captures that can't lift us back to alpha even if they win the piece.
    if (!m.promo && !(m.flags & EN_PASSANT) && stand + VALUE[typeOf(pos_.board[m.to])] + 200 < alpha) continue;
    Undo u;
    if (!pos_.make(m, u)) continue;
    const int score = -quiesce(-beta, -alpha, ply + 1);
    pos_.unmake(m, u);
    if (stop_) break;
    if (score >= beta) {
      top_ = start;
      return score;
    }
    if (score > alpha) alpha = score;
  }
  top_ = start;
  return alpha;
}

int Engine::search(int depth, int alpha, int beta, int ply) {
  if ((++nodes_ & 1023) == 0) poll();
  if (stop_) return 0;

  if (ply > 0) {
    if (pos_.halfmove >= 100 || repeated()) return 0;
    // Mate-distance pruning: no line from here can beat a faster mate already found.
    if (alpha < -SCORE_MATE + ply) alpha = -SCORE_MATE + ply;
    if (beta > SCORE_MATE - ply - 1) beta = SCORE_MATE - ply - 1;
    if (alpha >= beta) return alpha;
  }

  const bool inCheck = pos_.inCheck();
  if (inCheck && ply < MAX_PLY) depth++;
  if (depth <= 0 || ply >= MAX_PLY || pathLen_ >= PATH_CAPACITY || top_ + MAX_MOVES > STACK_MOVES) {
    return quiesce(alpha, beta, ply);
  }

  Move ttMove;
  TTEntry* entry = table_ ? &table_[pos_.hash & tableMask_] : nullptr;
  const uint32_t key = static_cast<uint32_t>(pos_.hash >> 32);
  if (entry && entry->key == key) {
    ttMove = entry->move;
    if (ply > 0 && entry->depth >= depth) {
      const int s = scoreFromTable(entry->score, ply);
      if (entry->flag == TT_EXACT) return s;
      if (entry->flag == TT_LOWER && s >= beta) return s;
      if (entry->flag == TT_UPPER && s <= alpha) return s;
    }
  }

  const int start = top_;
  const int count = pos_.generate(&moves_[start], false);
  top_ += count;
  scoreMoves(start, count, ttMove, ply);

  const int originalAlpha = alpha;
  int best = -SCORE_INFINITE;
  Move bestMove;
  int legal = 0;
  for (int i = start; i < start + count; i++) {
    pickNext(i, start + count);
    const Move m = moves_[i];
    Undo u;
    path_[pathLen_++] = pos_.hash;
    if (!pos_.make(m, u)) {
      pathLen_--;
      continue;
    }
    legal++;
    const int score = -search(depth - 1, -beta, -alpha, ply + 1);
    pos_.unmake(m, u);
    pathLen_--;
    if (stop_) {
      top_ = start;
      return 0;
    }
    if (score > best) {
      best = score;
      bestMove = m;
      if (ply == 0) rootBest_ = m;
    }
    if (score > alpha) alpha = score;
    if (alpha >= beta) {
      if (!(m.flags & CAPTURE) && !m.promo && ply < MAX_PLY) {
        if (killers_[ply][0] != m) {
          killers_[ply][1] = killers_[ply][0];
          killers_[ply][0] = m;
        }
        int16_t& h = history_[pos_.board[m.from] & 15][index64(m.to)];
        const int bumped = h + depth * depth;
        h = static_cast<int16_t>(bumped > 30000 ? 30000 : bumped);
      }
      break;
    }
  }
  top_ = start;

  if (legal == 0) return inCheck ? -SCORE_MATE + ply : 0;

  if (entry) {
    entry->key = key;
    entry->score = static_cast<int16_t>(scoreToTable(best, ply));
    entry->depth = static_cast<uint8_t>(depth);
    entry->flag = best >= beta ? TT_LOWER : (best > originalAlpha ? TT_EXACT : TT_UPPER);
    entry->move = bestMove;
  }
  return best;
}

Move Engine::think(const Position& position, const uint64_t* history, int historyCount, const SearchLimits& limits,
                   Rng& rng) {
  pos_ = position;
  limits_ = limits;
  stop_ = false;
  nodes_ = 0;
  top_ = 0;
  startMs_ = hooks_.now ? hooks_.now(hooks_.ctx) : 0;
  lastScore_ = 0;
  lastDepth_ = 0;
  std::memset(killers_, 0, sizeof(killers_));
  // Older history counts for less in a new search.
  for (auto& row : history_) {
    std::transform(std::begin(row), std::end(row), std::begin(row),
                   [](const int16_t h) { return static_cast<int16_t>(h / 4); });
  }

  // Only the reversible stretch can repeat, so the last 100 positions suffice.
  constexpr int KEEP = 100;
  const int first = historyCount > KEEP ? historyCount - KEEP : 0;
  pathLen_ = 0;
  for (int i = first; i < historyCount; i++) path_[pathLen_++] = history[i];

  Move legal[MAX_MOVES];
  const int legalCount = pos_.legalMoves(legal);
  if (legalCount == 0) return Move{};
  if (legalCount == 1) return legal[0];

  if (limits.noise > 0) {
    // Weak levels: score every root move with a short full-width search and
    // add noise, so the engine makes human-looking mistakes but still sees
    // short tactics and mates in one.
    const int depth = limits.maxDepth < 1 ? 1 : limits.maxDepth;
    Move best = legal[0];
    int bestScore = -SCORE_INFINITE;
    for (int i = 0; i < legalCount; i++) {
      Undo u;
      path_[pathLen_++] = pos_.hash;
      pos_.make(legal[i], u);
      int score = -search(depth - 1, -SCORE_INFINITE, SCORE_INFINITE, 1);
      pos_.unmake(legal[i], u);
      pathLen_--;
      if (stop_) break;
      if (score > -SCORE_MATE + 200 && score < SCORE_MATE - 200) {
        score += static_cast<int>(rng.below(static_cast<uint32_t>(2 * limits.noise + 1))) - limits.noise;
      }
      if (score > bestScore) {
        bestScore = score;
        best = legal[i];
      }
    }
    lastScore_ = bestScore;
    lastDepth_ = depth;
    return best;
  }

  Move best = legal[0];
  for (int depth = 1; depth <= limits.maxDepth; depth++) {
    rootBest_ = Move{};
    const int score = search(depth, -SCORE_INFINITE, SCORE_INFINITE, 0);
    if (stop_) break;  // keep the last completed iteration's move
    if (!rootBest_.isNull()) best = rootBest_;
    lastScore_ = score;
    lastDepth_ = depth;
    if (score > SCORE_MATE - 200 || score < -SCORE_MATE + 200) break;  // forced mate found
    // The next iteration takes several times longer; don't start one we
    // can't finish.
    if (limits.maxMillis && hooks_.now && (hooks_.now(hooks_.ctx) - startMs_) * 3 > limits.maxMillis) break;
  }
  return best;
}

}  // namespace games::chess
