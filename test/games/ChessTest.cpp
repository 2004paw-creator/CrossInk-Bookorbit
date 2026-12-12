#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <cstring>

#include "games/Chess.h"
#include "games/ChessEngine.h"

using namespace games::chess;

namespace {

uint64_t perft(Position& p, int depth) {
  if (depth == 0) return 1;
  Move moves[MAX_MOVES];
  const int n = p.generate(moves, false);
  uint64_t total = 0;
  for (int i = 0; i < n; i++) {
    Undo u;
    if (!p.make(moves[i], u)) continue;
    total += perft(p, depth - 1);
    p.unmake(moves[i], u);
  }
  return total;
}

uint64_t perftFen(const char* fen, int depth) {
  Position p;
  EXPECT_TRUE(p.setFen(fen));
  const uint64_t before = p.hash;
  const uint64_t n = perft(p, depth);
  EXPECT_EQ(before, p.hash) << "unmake must restore the hash";
  return n;
}

uint32_t nowMs(void*) {
  using namespace std::chrono;
  return static_cast<uint32_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

std::string bestMove(const char* fen, int level) {
  Position p;
  EXPECT_TRUE(p.setFen(fen));
  Engine::Hooks hooks;
  hooks.now = nowMs;
  Engine engine(hooks);
  games::Rng rng(42);
  const Move m = engine.think(p, nullptr, 0, limitsForLevel(level), rng);
  char uci[6];
  toUci(m, uci);
  return uci;
}

}  // namespace

// Reference counts from the Chess Programming Wiki's perft results.
TEST(ChessRules, PerftStart) {
  const char* start = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
  EXPECT_EQ(perftFen(start, 1), 20u);
  EXPECT_EQ(perftFen(start, 2), 400u);
  EXPECT_EQ(perftFen(start, 3), 8902u);
  EXPECT_EQ(perftFen(start, 4), 197281u);
}

TEST(ChessRules, PerftKiwipete) {
  const char* fen = "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1";
  EXPECT_EQ(perftFen(fen, 1), 48u);
  EXPECT_EQ(perftFen(fen, 2), 2039u);
  EXPECT_EQ(perftFen(fen, 3), 97862u);
}

TEST(ChessRules, PerftEndgameAndPromotions) {
  EXPECT_EQ(perftFen("8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 4), 43238u);
  EXPECT_EQ(perftFen("r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 3), 9467u);
  EXPECT_EQ(perftFen("rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 3), 62379u);
}

TEST(ChessRules, FenRoundTripAndSan) {
  Position p;
  p.setStart();
  char fen[100];
  p.toFen(fen, sizeof(fen));
  EXPECT_STREQ(fen, "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");

  Move m;
  ASSERT_TRUE(p.parseUci("g1f3", m));
  char san[12];
  p.toSan(m, san, sizeof(san));
  EXPECT_STREQ(san, "Nf3");

  // Fool's mate: the last move is shown as mate.
  Position q;
  ASSERT_TRUE(q.setFen("rnbqkbnr/pppp1ppp/8/4p3/6P1/5P2/PPPPP2P/RNBQKBNR b KQkq - 0 2"));
  ASSERT_TRUE(q.parseUci("d8h4", m));
  q.toSan(m, san, sizeof(san));
  EXPECT_STREQ(san, "Qh4#");

  // Two knights on the same rank need the file.
  Position r;
  ASSERT_TRUE(r.setFen("4k3/8/8/8/8/8/8/1N2KN2 w - - 0 1"));
  ASSERT_TRUE(r.parseUci("b1d2", m));
  r.toSan(m, san, sizeof(san));
  EXPECT_STREQ(san, "Nbd2");

  // Castling and promotion.
  Position c;
  ASSERT_TRUE(c.setFen("4k3/1P6/8/8/8/8/8/4K2R w K - 0 1"));
  ASSERT_TRUE(c.parseUci("e1g1", m));
  c.toSan(m, san, sizeof(san));
  EXPECT_STREQ(san, "O-O");
  ASSERT_TRUE(c.parseUci("b7b8n", m));
  c.toSan(m, san, sizeof(san));
  EXPECT_STREQ(san, "b8=N");
}

TEST(ChessRules, Draws) {
  Position p;
  ASSERT_TRUE(p.setFen("8/8/8/4k3/8/8/8/4KB2 w - - 0 1"));
  EXPECT_TRUE(p.insufficientMaterial());
  ASSERT_TRUE(p.setFen("8/8/8/4k3/8/8/8/4KR2 w - - 0 1"));
  EXPECT_FALSE(p.insufficientMaterial());
  // Stalemate: black to move, no legal moves, not in check.
  ASSERT_TRUE(p.setFen("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1"));
  EXPECT_FALSE(p.inCheck());
  EXPECT_FALSE(p.hasLegalMove());
}

TEST(ChessEngine, FindsMateInOne) {
  // Back-rank mate.
  EXPECT_EQ(bestMove("6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1", 3), "d1d8");
  // Even the weakest level takes a mate in one.
  EXPECT_EQ(bestMove("6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1", 1), "d1d8");
}

TEST(ChessEngine, TakesFreeQueen) { EXPECT_EQ(bestMove("4k3/8/8/3q4/8/8/3R4/4K3 w - - 0 1", 5), "d2d5"); }

TEST(ChessEngine, FindsScholarsMate) {
  EXPECT_EQ(bestMove("r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 4 4", 6), "h5f7");
}

TEST(ChessEngine, LevelsStayFastOnHost) {
  // The top level on a fast host should finish well under its device budget.
  const auto t0 = std::chrono::steady_clock::now();
  bestMove("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 8);
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
  EXPECT_LT(ms, 10000);
}

#include "games/ChessPuzzles.h"

TEST(ChessPuzzles, EveryPuzzleDecodesAndPlays) {
  namespace pz = games::chess::puzzles;
  ASSERT_GT(pz::count(), 0);
  int lastRating = 0;
  for (int i = 0; i < pz::count(); i++) {
    pz::Puzzle p;
    ASSERT_TRUE(pz::load(i, p)) << i;
    EXPECT_GE(p.rating, lastRating) << "sorted by rating";
    lastRating = p.rating;
    Position pos = p.start;
    for (int k = 0; k < p.moveCount; k++) {
      Move m;
      ASSERT_TRUE(pos.findMove(p.moves[k].from, p.moves[k].to, p.moves[k].promo, m)) << "puzzle " << i << " move " << k;
      ASSERT_EQ(m.promo, p.moves[k].promo);
      Undo u;
      ASSERT_TRUE(pos.make(m, u));
    }
  }
}

TEST(ChessPuzzles, RatingAndPicking) {
  namespace pz = games::chess::puzzles;
  EXPECT_GT(pz::updateRating(1200, 1200, true, 0), 1200);
  EXPECT_LT(pz::updateRating(1200, 1200, false, 0), 1200);
  // Beating a much harder puzzle is worth more than an easy one.
  EXPECT_GT(pz::updateRating(1200, 1600, true, 50) - 1200, pz::updateRating(1200, 800, true, 50) - 1200);
  const int i = pz::pick(1500, nullptr, 12345);
  ASSERT_GE(i, 0);
  EXPECT_LE(std::abs(pz::ratingAt(i) - 1500), 100);
}

#include "games/ChessGame.h"

TEST(ChessGame, SaveReplayTakeBackAndRepetition) {
  Game g;
  g.reset();
  Move m;
  for (const char* uci : {"e2e4", "e7e5", "g1f3", "b8c6"}) {
    ASSERT_TRUE(g.position().parseUci(uci, m));
    ASSERT_TRUE(g.play(m));
  }
  char text[64];
  ASSERT_TRUE(g.toText(text, sizeof(text)));
  EXPECT_STREQ(text, "e2e4 e7e5 g1f3 b8c6");
  Game h;
  ASSERT_TRUE(h.fromText(text));
  EXPECT_EQ(h.position().hash, g.position().hash);
  char san[64];
  h.recentSan(san, sizeof(san), 3);
  EXPECT_STREQ(san, "1... e5 2. Nf3 Nc6");
  h.takeBack(2);
  EXPECT_EQ(h.plies(), 2);

  // Knights out and back twice: threefold repetition.
  Game r;
  r.reset();
  for (int i = 0; i < 2; i++) {
    for (const char* uci : {"g1f3", "g8f6", "f3g1", "f6g8"}) {
      ASSERT_TRUE(r.position().parseUci(uci, m));
      ASSERT_TRUE(r.play(m));
    }
  }
  EXPECT_EQ(r.result(), Result::Repetition);
}
