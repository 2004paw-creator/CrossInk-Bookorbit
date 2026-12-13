// Rules of the built-in games (src/games): poker hand ranking, hold'em betting and side
// pots, blackjack totals and payouts, Wordle scoring.

#include <gtest/gtest.h>

#include <cstring>

#include "games/BlackjackEngine.h"
#include "games/HoldemEngine.h"
#include "games/PokerEval.h"
#include "games/WordleLogic.h"
#include "games/WordleWords.h"

using namespace games;

namespace {

Card c(const char* text) {
  // "As", "Td", "9h", "2c"
  const char r = text[0];
  uint8_t rank = 0;
  switch (r) {
    case 'A':
      rank = 14;
      break;
    case 'K':
      rank = 13;
      break;
    case 'Q':
      rank = 12;
      break;
    case 'J':
      rank = 11;
      break;
    case 'T':
      rank = 10;
      break;
    default:
      rank = static_cast<uint8_t>(r - '0');
  }
  const char* suits = "shdc";
  return Card{rank, static_cast<uint8_t>(std::strchr(suits, text[1]) - suits)};
}

uint32_t eval(std::initializer_list<const char*> cards) {
  Card hand[7];
  int n = 0;
  for (const char* card : cards) hand[n++] = c(card);
  return poker::evaluate(hand, n);
}

}  // namespace

TEST(PokerEval, CategoriesRankInOrder) {
  using namespace poker;
  EXPECT_EQ(categoryOf(eval({"As", "Ks", "Qs", "Js", "Ts", "2d", "3c"})), StraightFlush);
  EXPECT_EQ(categoryOf(eval({"9s", "9h", "9d", "9c", "2s", "3d", "Kc"})), Quads);
  EXPECT_EQ(categoryOf(eval({"9s", "9h", "9d", "Kc", "Ks", "3d", "2c"})), FullHouse);
  EXPECT_EQ(categoryOf(eval({"2h", "7h", "9h", "Jh", "Kh", "3d", "Ac"})), Flush);
  EXPECT_EQ(categoryOf(eval({"As", "2d", "3c", "4h", "5s", "Kd", "Kc"})), Straight);  // wheel beats a pair
  EXPECT_EQ(categoryOf(eval({"9s", "9h", "9d", "Kc", "Qs", "3d", "2c"})), Trips);
  EXPECT_EQ(categoryOf(eval({"9s", "9h", "Kd", "Kc", "Qs", "3d", "2c"})), TwoPair);
  EXPECT_EQ(categoryOf(eval({"9s", "9h", "Kd", "Jc", "Qs", "3d", "2c"})), OnePair);
  EXPECT_EQ(categoryOf(eval({"9s", "8h", "Kd", "Jc", "Qs", "3d", "2c"})), HighCard);
}

TEST(PokerEval, TiesAndKickers) {
  // Same two pair, the kicker decides.
  EXPECT_GT(eval({"Ks", "Kh", "9d", "9c", "As", "3d", "2c"}), eval({"Kd", "Kc", "9s", "9h", "Qs", "3d", "2c"}));
  // Board plays for both: a split.
  EXPECT_EQ(eval({"2s", "3h", "As", "Ks", "Qs", "Js", "Ts"}), eval({"4d", "5c", "As", "Ks", "Qs", "Js", "Ts"}));
  // Six-high straight beats the wheel.
  EXPECT_GT(eval({"2s", "3h", "4d", "5c", "6s"}), eval({"As", "2h", "3d", "4c", "5s"}));
  // Two trips make a full house of the higher over the lower.
  EXPECT_EQ(eval({"9s", "9h", "9d", "4c", "4s", "4d", "2c"}), eval({"9s", "9h", "9d", "4c", "4s", "2d", "3c"}));
}

TEST(Holdem, BlindsAndChipsAreConserved) {
  for (uint64_t seed = 1; seed <= 40; seed++) {
    holdem::Engine game(seed);
    for (int hand = 0; hand < 30 && !game.humanBusted() && !game.humanWonSession(); hand++) {
      game.startHand();
      int guard = 0;
      while (game.turn() >= 0 && guard++ < 200) {
        if (game.humanToAct()) {
          // Alternate passive and aggressive play from the human seat.
          if ((seed + hand) % 3 == 0)
            game.raiseTo(game.maxRaiseTo(holdem::HUMAN));
          else
            game.checkOrCall();
        } else {
          game.botAct();
        }
      }
      ASSERT_LT(guard, 200) << "hand never ended, seed " << seed;
      int total = 0;
      for (const auto& seat : game.seats) total += seat.chips;
      ASSERT_EQ(total, holdem::SEATS * holdem::START_CHIPS) << "seed " << seed << " hand " << hand;
    }
  }
}

TEST(Holdem, FoldingToABetEndsTheHand) {
  holdem::Engine game(7);
  game.startHand();
  int guard = 0;
  while (game.turn() >= 0 && guard++ < 50) {
    if (game.humanToAct())
      game.fold();
    else
      game.botAct();
  }
  EXPECT_EQ(game.street, holdem::Street::HandOver);
  EXPECT_TRUE(game.seats[holdem::HUMAN].folded || game.seats[holdem::HUMAN].won > 0);
}

TEST(Blackjack, TotalsCountAcesSoftAndHard) {
  blackjack::Hand hand;
  hand.add(c("As"));
  hand.add(c("6d"));
  bool soft = false;
  EXPECT_EQ(hand.total(&soft), 17);
  EXPECT_TRUE(soft);
  hand.add(c("9c"));
  EXPECT_EQ(hand.total(&soft), 16);
  EXPECT_FALSE(soft);
  blackjack::Hand bj;
  bj.add(c("As"));
  bj.add(c("Kd"));
  EXPECT_TRUE(bj.blackjack());
  bj.fromSplit = true;
  EXPECT_FALSE(bj.blackjack());
}

TEST(Blackjack, ChipsBalanceOverManyRounds) {
  for (uint64_t seed = 1; seed <= 20; seed++) {
    blackjack::Engine game(seed);
    for (int round = 0; round < 200 && !game.broke(); round++) {
      const int before = game.chips;
      game.deal();
      int guard = 0;
      while (game.phase == blackjack::Phase::PlayerTurn && guard++ < 30) {
        const auto& hand = game.hands[game.active];
        if (game.can(blackjack::Action::Split))
          game.act(blackjack::Action::Split);
        else if (hand.total() == 11 && game.can(blackjack::Action::Double))
          game.act(blackjack::Action::Double);
        else if (hand.total() < 17)
          game.act(blackjack::Action::Hit);
        else
          game.act(blackjack::Action::Stand);
      }
      ASSERT_EQ(game.phase, blackjack::Phase::Settled);
      ASSERT_EQ(game.chips - before, game.lastNet()) << "seed " << seed << " round " << round;
      ASSERT_GE(game.chips, 0);
    }
  }
}

TEST(Wordle, ScoresRepeatedLettersLikeTheOriginal) {
  using wordle::Mark;
  Mark m[5];
  wordle::score("speed", "abide", m);  // one e in the answer: only one e marked
  EXPECT_EQ(m[2], Mark::Present);
  EXPECT_EQ(m[3], Mark::Absent);
  EXPECT_EQ(m[4], Mark::Present);  // d is in abide, not in place
  wordle::score("eerie", "there", m);
  EXPECT_EQ(m[0], Mark::Present);
  EXPECT_EQ(m[1], Mark::Absent);
  EXPECT_EQ(m[2], Mark::Present);
  EXPECT_EQ(m[3], Mark::Absent);
  EXPECT_EQ(m[4], Mark::Correct);
  wordle::score("crane", "crane", m);
  for (const auto mark : m) EXPECT_EQ(mark, Mark::Correct);
}

TEST(Wordle, WordListsAreSortedAndAnswersAreValid) {
  EXPECT_TRUE(wordle::inList("crane", wordle_words::VALID, wordle_words::VALID_COUNT));
  EXPECT_FALSE(wordle::inList("xqzzt", wordle_words::VALID, wordle_words::VALID_COUNT));
  for (uint16_t i = 0; i < wordle_words::ANSWER_COUNT; i++) {
    ASSERT_TRUE(wordle::inList(wordle_words::ANSWERS + i * 5, wordle_words::VALID, wordle_words::VALID_COUNT)) << i;
  }
  for (uint16_t i = 1; i < wordle_words::VALID_COUNT; i++) {
    ASSERT_LT(std::strncmp(wordle_words::VALID + (i - 1) * 5, wordle_words::VALID + i * 5, 5), 0) << i;
  }
}
