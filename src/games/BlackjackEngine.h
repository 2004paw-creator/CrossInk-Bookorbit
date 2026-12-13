#pragma once

#include <cstdint>

#include "games/Cards.h"
#include "games/GameRandom.h"

// Blackjack against the dealer, no drawing and no input.
//
// House rules: six decks, reshuffled below a quarter; the dealer stands on soft 17 and
// peeks for blackjack under an ace or ten; blackjack pays 3:2; double on any first two
// cards, also after a split; one split, so at most two hands; a split hand's 21 is not a
// blackjack. A session starts with 1,000 chips.
namespace games::blackjack {

constexpr int MAX_CARDS = 11;  // 4 aces, 4 twos, 3 threes = 21
constexpr int MAX_HANDS = 2;
constexpr int START_CHIPS = 1000;
constexpr int BET_STEPS[] = {10, 25, 50, 100, 250, 500};
constexpr int BET_STEP_COUNT = sizeof(BET_STEPS) / sizeof(BET_STEPS[0]);

struct Hand {
  Card cards[MAX_CARDS];
  int count = 0;
  int bet = 0;
  bool doubled = false;
  bool fromSplit = false;
  bool done = false;

  void add(const Card card) {
    if (count < MAX_CARDS) cards[count++] = card;
  }

  // Best total at or under 21 when there is one; `soft` when an ace still counts 11.
  int total(bool* soft = nullptr) const {
    int sum = 0;
    int aces = 0;
    for (int i = 0; i < count; i++) {
      const int rank = cards[i].rank;
      if (rank == 14) {
        sum += 11;
        aces++;
      } else {
        sum += rank > 10 ? 10 : rank;
      }
    }
    while (sum > 21 && aces > 0) {
      sum -= 10;
      aces--;
    }
    if (soft) *soft = aces > 0;
    return sum;
  }
  bool busted() const { return total() > 21; }
  bool blackjack() const { return count == 2 && !fromSplit && total() == 21; }
};

enum class Phase : uint8_t { Betting, PlayerTurn, Settled };
enum class Action : uint8_t { Hit, Stand, Double, Split };
enum class Outcome : uint8_t { None, Win, Blackjack, Push, Lose, Bust };

inline int cardValue(const Card card) { return card.rank == 14 ? 11 : (card.rank > 10 ? 10 : card.rank); }

class Engine {
 public:
  explicit Engine(const uint64_t seed) : rng(seed) { newSession(); }

  void newSession() {
    chips = START_CHIPS;
    betIndex = 1;
    phase = Phase::Betting;
    shoe.shuffle(rng);
    handCount = 0;
    dealer = Hand{};
  }

  // Betting
  int bet() const { return BET_STEPS[betIndex]; }
  void changeBet(const int delta) {
    int next = betIndex + delta;
    if (next < 0) next = 0;
    if (next >= BET_STEP_COUNT) next = BET_STEP_COUNT - 1;
    while (next > 0 && BET_STEPS[next] > chips) next--;
    betIndex = next;
  }
  bool canDeal() const { return phase != Phase::PlayerTurn && chips >= BET_STEPS[0]; }

  void deal() {
    if (!canDeal()) return;
    if (bet() > chips) changeBet(0);
    if (shoe.remaining() < Shoe<6>::SIZE / 4) shoe.shuffle(rng);
    handCount = 1;
    active = 0;
    hands[0] = Hand{};
    hands[1] = Hand{};
    dealer = Hand{};
    hands[0].bet = bet();
    chips -= hands[0].bet;
    hands[0].add(shoe.deal());
    dealer.add(shoe.deal());
    hands[0].add(shoe.deal());
    dealer.add(shoe.deal());
    outcomes[0] = outcomes[1] = Outcome::None;
    phase = Phase::PlayerTurn;

    // The dealer peeks under an ace or ten; a blackjack on either side ends the round.
    const int up = cardValue(dealer.cards[0]);
    if (hands[0].blackjack() || ((up == 11 || up == 10) && dealer.blackjack())) {
      hands[0].done = true;
      settle();
    }
  }

  // Playing
  bool can(const Action action) const {
    if (phase != Phase::PlayerTurn) return false;
    const Hand& hand = hands[active];
    switch (action) {
      case Action::Hit:
      case Action::Stand:
        return true;
      case Action::Double:
        return hand.count == 2 && chips >= hand.bet;
      case Action::Split:
        return handCount == 1 && hand.count == 2 && cardValue(hand.cards[0]) == cardValue(hand.cards[1]) &&
               chips >= hand.bet;
    }
    return false;
  }

  void act(const Action action) {
    if (!can(action)) return;
    Hand& hand = hands[active];
    switch (action) {
      case Action::Hit:
        hand.add(shoe.deal());
        if (hand.total() >= 21) hand.done = true;
        break;
      case Action::Stand:
        hand.done = true;
        break;
      case Action::Double:
        chips -= hand.bet;
        hand.bet *= 2;
        hand.doubled = true;
        hand.add(shoe.deal());
        hand.done = true;
        break;
      case Action::Split: {
        Hand& second = hands[1];
        second = Hand{};
        second.bet = hand.bet;
        chips -= hand.bet;
        second.fromSplit = hand.fromSplit = true;
        second.add(hand.cards[1]);
        hand.count = 1;
        hand.add(shoe.deal());
        second.add(shoe.deal());
        handCount = 2;
        // Split aces take one card each.
        if (hand.cards[0].rank == 14) hand.done = second.done = true;
        if (hand.total() == 21) hand.done = true;
        if (second.total() == 21) second.done = true;
        break;
      }
    }
    advance();
  }

  // Settled
  Outcome outcome(const int hand) const { return outcomes[hand]; }
  int lastNet() const { return net; }
  bool broke() const { return phase == Phase::Settled && chips < BET_STEPS[0]; }

  Phase phase = Phase::Betting;
  Hand hands[MAX_HANDS];
  int handCount = 0;
  int active = 0;
  Hand dealer;
  int chips = START_CHIPS;

 private:
  void advance() {
    while (active < handCount && hands[active].done) active++;
    if (active >= handCount) {
      active = handCount - 1;
      settle();
    }
  }

  void settle() {
    bool anyLive = false;
    for (int i = 0; i < handCount; i++) anyLive |= !hands[i].busted();
    const bool playerBlackjack = handCount == 1 && hands[0].blackjack();
    if (anyLive && !playerBlackjack && !dealer.blackjack()) {
      bool soft = false;
      int total = dealer.total(&soft);
      while (total < 17) {
        dealer.add(shoe.deal());
        total = dealer.total(&soft);
      }
    }
    net = 0;
    const int dealerTotal = dealer.total();
    for (int i = 0; i < handCount; i++) {
      Hand& hand = hands[i];
      const int bet = hand.bet;
      Outcome result;
      if (hand.busted()) {
        result = Outcome::Bust;
      } else if (hand.blackjack() && !dealer.blackjack()) {
        result = Outcome::Blackjack;
      } else if (dealer.blackjack() && !hand.blackjack()) {
        result = Outcome::Lose;
      } else if (hand.blackjack() && dealer.blackjack()) {
        result = Outcome::Push;
      } else if (dealerTotal > 21 || hand.total() > dealerTotal) {
        result = Outcome::Win;
      } else if (hand.total() == dealerTotal) {
        result = Outcome::Push;
      } else {
        result = Outcome::Lose;
      }
      int paid = 0;
      if (result == Outcome::Blackjack)
        paid = bet + bet * 3 / 2;
      else if (result == Outcome::Win)
        paid = 2 * bet;
      else if (result == Outcome::Push)
        paid = bet;
      chips += paid;
      net += paid - bet;
      outcomes[i] = result;
    }
    phase = Phase::Settled;
    changeBet(0);
  }

  Rng rng;
  Shoe<6> shoe;
  int betIndex = 1;
  Outcome outcomes[MAX_HANDS] = {Outcome::None, Outcome::None};
  int net = 0;
};

}  // namespace games::blackjack
