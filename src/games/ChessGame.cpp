#include "ChessGame.h"

#include <cstdio>
#include <cstring>

namespace games::chess {

void Game::reset() {
  pos_.setStart();
  count_ = 0;
}

bool Game::play(const Move& m) {
  if (count_ >= MAX_PLIES) return false;
  Move legal;
  if (!pos_.findMove(m.from, m.to, m.promo, legal)) return false;
  hashes_[count_] = pos_.hash;
  Undo u;
  pos_.make(legal, u);
  moves_[count_++] = legal;
  return true;
}

void Game::replay(const int plies) {
  const int target = plies < 0 ? 0 : plies;
  pos_.setStart();
  int kept = 0;
  for (int i = 0; i < target; i++) {
    hashes_[i] = pos_.hash;
    Undo u;
    pos_.make(moves_[i], u);
    kept++;
  }
  count_ = kept;
}

void Game::takeBack(const int count) { replay(count_ - count); }

Result Game::result() const {
  if (!pos_.hasLegalMove()) {
    if (!pos_.inCheck()) return Result::Stalemate;
    return pos_.side == WHITE ? Result::BlackMates : Result::WhiteMates;
  }
  if (pos_.halfmove >= 100) return Result::FiftyMoves;
  if (pos_.insufficientMaterial()) return Result::NoMaterial;
  // Threefold: this position twice before, with the same side to move.
  int seen = 0;
  for (int i = count_ - 2; i >= 0 && i >= count_ - pos_.halfmove; i -= 2) {
    if (hashes_[i] == pos_.hash && ++seen >= 2) return Result::Repetition;
  }
  return Result::Ongoing;
}

bool Game::toText(char* out, const size_t size) const {
  size_t used = 0;
  out[0] = '\0';
  for (int i = 0; i < count_; i++) {
    char uci[6];
    toUci(moves_[i], uci);
    const int n = std::snprintf(out + used, size - used, i ? " %s" : "%s", uci);
    if (n < 0 || used + static_cast<size_t>(n) >= size) return false;
    used += static_cast<size_t>(n);
  }
  return true;
}

bool Game::fromText(const char* text) {
  reset();
  char token[8];
  const char* c = text;
  while (*c) {
    while (*c == ' ' || *c == '\n' || *c == '\r') c++;
    if (!*c) break;
    size_t n = 0;
    while (*c && *c != ' ' && *c != '\n' && *c != '\r') {
      if (n + 1 < sizeof(token)) token[n++] = *c;
      c++;
    }
    token[n] = '\0';
    Move m;
    if (!pos_.parseUci(token, m) || !play(m)) {
      reset();
      return false;
    }
  }
  return true;
}

void Game::recentSan(char* out, const size_t size, const int maxPlies) const {
  // Rebuild the positions for the last few moves to name them in SAN.
  const int first = count_ > maxPlies ? count_ - maxPlies : 0;
  Position p;
  p.setStart();
  for (int i = 0; i < first; i++) {
    Undo u;
    p.make(moves_[i], u);
  }
  size_t used = 0;
  out[0] = '\0';
  for (int i = first; i < count_; i++) {
    char san[12];
    p.toSan(moves_[i], san, sizeof(san));
    char part[24];
    if (p.side == WHITE) {
      std::snprintf(part, sizeof(part), "%s%d. %s", used ? " " : "", p.fullmove, san);
    } else if (i == first) {
      std::snprintf(part, sizeof(part), "%d... %s", p.fullmove, san);
    } else {
      std::snprintf(part, sizeof(part), " %s", san);
    }
    const size_t len = std::strlen(part);
    if (used + len + 1 > size) break;
    std::memcpy(out + used, part, len + 1);
    used += len;
    Undo u;
    p.make(moves_[i], u);
  }
}

}  // namespace games::chess
