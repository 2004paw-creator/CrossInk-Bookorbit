#pragma once

#include <cstdint>

#include "games/Cards.h"
#include "games/GameRandom.h"
#include "games/PokerEval.h"

// No-limit Texas Hold'em, you against three computer players. No drawing and no input:
// HoldemActivity asks whose turn it is, shows the table, and feeds actions in.
//
// Each session starts every player with 1,000 chips, blinds 10/20, rising every ten
// hands so a session ends. All-ins make side pots. The computer players estimate their
// chance to win by dealing out the hand a few hundred times (Monte Carlo) and differ
// in how they turn that into a bet (Style).
namespace games::holdem {

constexpr int SEATS = 4;
constexpr int HUMAN = 0;
constexpr int START_CHIPS = 1000;
constexpr int START_BIG_BLIND = 20;
constexpr int HANDS_PER_LEVEL = 10;

enum class Street : uint8_t { Preflop, Flop, Turn, River, HandOver };
enum class Style : uint8_t { Human, Rock, Maniac, Station };
enum class Move : uint8_t { None, Fold, Check, Call, Bet, Raise, AllIn, SmallBlind, BigBlind, Win };

struct Seat {
  const char* name = "";
  Style style = Style::Human;
  int chips = START_CHIPS;
  Card hole[2];
  int streetBet = 0;  // put in on this street
  int handBet = 0;    // put in this hand, all streets
  bool folded = false;
  bool allIn = false;
  bool out = false;    // no chips left, sits out the session
  bool acted = false;  // acted since the last bet or raise on this street
  Move lastMove = Move::None;
  int lastAmount = 0;
  int won = 0;  // chips won at the end of the last hand
  bool showCards = false;

  bool inHand() const { return !out && !folded; }
  bool canAct() const { return inHand() && !allIn; }
};

class Engine {
 public:
  explicit Engine(const uint64_t seed) : rng(seed) { newSession(); }

  void newSession() {
    static const char* const NAMES[SEATS] = {"You", "Rocky", "Mia", "Stan"};
    static const Style STYLES[SEATS] = {Style::Human, Style::Rock, Style::Maniac, Style::Station};
    for (int i = 0; i < SEATS; i++) {
      seats[i] = Seat{};
      seats[i].name = NAMES[i];
      seats[i].style = STYLES[i];
    }
    dealer = static_cast<int>(rng.below(SEATS));
    handNumber = 0;
    street = Street::HandOver;
    winningScore = 0;
  }

  // The session is over when you are out of chips or everyone else is.
  bool humanBusted() const { return seats[HUMAN].out; }
  bool humanWonSession() const {
    for (int i = 1; i < SEATS; i++) {
      if (!seats[i].out) return false;
    }
    return true;
  }

  int bigBlind() const {
    int level = handNumber > 0 ? (handNumber - 1) / HANDS_PER_LEVEL : 0;
    if (level > 8) level = 8;  // 5,120: by then someone holds most of the 4,000 chips
    return START_BIG_BLIND << level;
  }
  int smallBlind() const { return bigBlind() / 2; }

  void startHand() {
    handNumber++;
    for (auto& seat : seats) {
      if (seat.chips <= 0) seat.out = true;
      seat.folded = seat.out;
      seat.allIn = false;
      seat.streetBet = seat.handBet = 0;
      seat.acted = false;
      seat.lastMove = Move::None;
      seat.lastAmount = 0;
      seat.won = 0;
      seat.showCards = false;
      seat.hole[0] = seat.hole[1] = Card{};
    }
    boardCount = 0;
    winningScore = 0;
    dealer = nextActive(dealer);
    deck.shuffle(rng);
    for (int round = 0; round < 2; round++) {
      for (int i = 1; i <= SEATS; i++) {
        Seat& seat = seats[(dealer + i) % SEATS];
        if (!seat.out) seat.hole[round] = deck.deal();
      }
    }
    // Heads-up, the dealer posts the small blind.
    const bool headsUp = activeCount() == 2;
    const int sb = headsUp ? dealer : nextActive(dealer);
    const int bb = nextActive(sb);
    post(sb, smallBlind(), Move::SmallBlind);
    post(bb, bigBlind(), Move::BigBlind);
    currentBet = bigBlind();
    minRaise = bigBlind();
    street = Street::Preflop;
    toAct = nextToAct(bb);
    settleIfRoundOver();
  }

  // Whose turn it is, or -1 when the hand is over.
  int turn() const { return street == Street::HandOver ? -1 : toAct; }
  bool humanToAct() const { return turn() == HUMAN; }

  int pot() const {
    int total = 0;
    for (const auto& seat : seats) total += seat.handBet;
    return total;
  }
  int toCall(const int seat) const {
    const int owed = currentBet - seats[seat].streetBet;
    return owed < seats[seat].chips ? owed : seats[seat].chips;
  }
  // The smallest and largest total street bet a raise (or opening bet) may make.
  int minRaiseTo(const int seat) const {
    const int target = currentBet + minRaise;
    const int cap = maxRaiseTo(seat);
    return target < cap ? target : cap;
  }
  int maxRaiseTo(const int seat) const { return seats[seat].streetBet + seats[seat].chips; }
  bool canRaise(const int seat) const { return maxRaiseTo(seat) > currentBet && othersCanAct(seat); }

  void fold() { apply(Move::Fold, 0); }
  void checkOrCall() { apply(toCall(toAct) > 0 ? Move::Call : Move::Check, 0); }
  // Raise (or bet) so this street's bet becomes `to`; clamped to what is allowed.
  void raiseTo(const int to) { apply(Move::Raise, to); }

  // The computer player whose turn it is decides and acts.
  void botAct() {
    if (turn() < 0 || turn() == HUMAN) return;
    decide(toAct);
  }

  Seat seats[SEATS];
  Card board[5];
  int boardCount = 0;
  int dealer = 0;
  int handNumber = 0;
  Street street = Street::HandOver;
  // The best hand shown at the end, for the summary (0 when everyone else folded).
  uint32_t winningScore = 0;

 private:
  int activeCount() const {
    int n = 0;
    for (const auto& seat : seats) n += seat.out ? 0 : 1;
    return n;
  }
  int nextActive(const int from) const {
    for (int i = 1; i <= SEATS; i++) {
      const int seat = (from + i) % SEATS;
      if (!seats[seat].out) return seat;
    }
    return from;
  }
  int nextToAct(const int from) const {
    for (int i = 1; i <= SEATS; i++) {
      const int seat = (from + i) % SEATS;
      if (seats[seat].canAct()) return seat;
    }
    return -1;
  }
  int inHandCount() const {
    int n = 0;
    for (const auto& seat : seats) n += seat.inHand() ? 1 : 0;
    return n;
  }
  bool othersCanAct(const int seat) const {
    for (int i = 0; i < SEATS; i++) {
      if (i != seat && seats[i].canAct()) return true;
    }
    return false;
  }

  void post(const int seatIndex, const int amount, const Move move) {
    Seat& seat = seats[seatIndex];
    const int paid = amount < seat.chips ? amount : seat.chips;
    seat.chips -= paid;
    seat.streetBet += paid;
    seat.handBet += paid;
    if (seat.chips == 0) seat.allIn = true;
    seat.lastMove = move;
    seat.lastAmount = paid;
  }

  void apply(Move move, int to) {
    if (turn() < 0) return;
    Seat& seat = seats[toAct];
    if (move == Move::Raise) {
      if (!canRaise(toAct)) {
        move = toCall(toAct) > 0 ? Move::Call : Move::Check;
      } else {
        const int low = minRaiseTo(toAct);
        const int high = maxRaiseTo(toAct);
        if (to < low) to = low;
        if (to > high) to = high;
      }
    }
    if (move == Move::Check && toCall(toAct) > 0) move = Move::Call;

    switch (move) {
      case Move::Fold:
        seat.folded = true;
        seat.lastMove = Move::Fold;
        seat.lastAmount = 0;
        break;
      case Move::Check:
        seat.lastMove = Move::Check;
        seat.lastAmount = 0;
        break;
      case Move::Call: {
        const int paid = toCall(toAct);
        post(toAct, paid, Move::Call);
        if (seat.allIn) seat.lastMove = Move::AllIn;
        break;
      }
      case Move::Raise: {
        const int raiseBy = to - currentBet;
        const bool opening = currentBet == 0;
        post(toAct, to - seat.streetBet, opening ? Move::Bet : Move::Raise);
        if (seat.allIn) seat.lastMove = Move::AllIn;
        seat.lastAmount = to;
        // A short all-in raise does not reopen the betting for those who already acted.
        if (raiseBy >= minRaise) {
          minRaise = raiseBy;
          for (int i = 0; i < SEATS; i++) {
            if (i != toAct) seats[i].acted = false;
          }
        }
        currentBet = to > currentBet ? to : currentBet;
        break;
      }
      default:
        break;
    }
    seat.acted = true;

    if (inHandCount() == 1) {
      finishHand();
      return;
    }
    const int next = nextToAct(toAct);
    toAct = next;
    settleIfRoundOver();
  }

  bool roundOver() const {
    for (const auto& seat : seats) {
      if (!seat.canAct()) continue;
      if (!seat.acted || seat.streetBet < currentBet) return false;
    }
    return true;
  }

  // Moves to the next street (or the showdown) once every player still able to act has
  // matched the bet; deals the rest of the board straight away when nobody can bet.
  void settleIfRoundOver() {
    while (street != Street::HandOver && (toAct < 0 || roundOver())) {
      int canActCount = 0;
      for (const auto& seat : seats) canActCount += seat.canAct() ? 1 : 0;
      // One player left who can bet, facing nothing more: no more betting this hand.
      nextStreet();
      if (street == Street::HandOver) return;
      if (canActCount < 2) {
        toAct = -1;
        continue;
      }
      toAct = nextToAct(dealer);
      if (toAct < 0) continue;
      return;
    }
  }

  void nextStreet() {
    for (auto& seat : seats) {
      seat.streetBet = 0;
      seat.acted = false;
    }
    currentBet = 0;
    minRaise = bigBlind();
    switch (street) {
      case Street::Preflop:
        for (int i = 0; i < 3; i++) board[boardCount++] = deck.deal();
        street = Street::Flop;
        break;
      case Street::Flop:
        board[boardCount++] = deck.deal();
        street = Street::Turn;
        break;
      case Street::Turn:
        board[boardCount++] = deck.deal();
        street = Street::River;
        break;
      case Street::River:
      case Street::HandOver:
        finishHand();
        break;
    }
  }

  void finishHand() {
    street = Street::HandOver;
    toAct = -1;
    uint32_t scores[SEATS] = {};
    const bool showdown = inHandCount() > 1;
    if (showdown) {
      while (boardCount < 5) board[boardCount++] = deck.deal();
      for (int i = 0; i < SEATS; i++) {
        if (!seats[i].inHand()) continue;
        Card cards[7] = {seats[i].hole[0], seats[i].hole[1]};
        for (int b = 0; b < 5; b++) cards[2 + b] = board[b];
        scores[i] = poker::evaluate(cards, 7);
        seats[i].showCards = true;
      }
    }

    // Side pots: each distinct all-in level splits the pot between the players who put
    // in at least that much and are still in the hand.
    int levels[SEATS];
    int levelCount = 0;
    for (const auto& seat : seats) {
      if (seat.handBet <= 0) continue;
      bool seen = false;
      for (int l = 0; l < levelCount; l++) seen |= levels[l] == seat.handBet;
      if (!seen) levels[levelCount++] = seat.handBet;
    }
    for (int a = 0; a < levelCount; a++) {
      for (int b = a + 1; b < levelCount; b++) {
        if (levels[b] < levels[a]) {
          const int swap = levels[a];
          levels[a] = levels[b];
          levels[b] = swap;
        }
      }
    }
    int previous = 0;
    for (int l = 0; l < levelCount; l++) {
      const int level = levels[l];
      int amount = 0;
      for (const auto& seat : seats) {
        const int capped = seat.handBet < level ? seat.handBet : level;
        amount += capped > previous ? capped - previous : 0;
      }
      previous = level;
      if (amount == 0) continue;

      uint32_t best = 0;
      int winners[SEATS];
      int winnerCount = 0;
      for (int i = 0; i < SEATS; i++) {
        const Seat& seat = seats[i];
        if (!seat.inHand() || seat.handBet < level) continue;
        const uint32_t score = showdown ? scores[i] : 1;
        if (winnerCount == 0 || score > best) {
          best = score;
          winnerCount = 0;
          winners[winnerCount++] = i;
        } else if (score == best) {
          winners[winnerCount++] = i;
        }
      }
      if (winnerCount == 0) {
        // Everyone who reached this level folded: it goes back to whoever put it in.
        for (int i = 0; i < SEATS; i++) {
          if (seats[i].handBet >= level) {
            seats[i].chips += amount;
            break;
          }
        }
        continue;
      }
      const int share = amount / winnerCount;
      int remainder = amount - share * winnerCount;
      // The odd chip goes to the first winner left of the dealer.
      for (int i = 1; i <= SEATS; i++) {
        const int seatIndex = (dealer + i) % SEATS;
        for (int w = 0; w < winnerCount; w++) {
          if (winners[w] != seatIndex) continue;
          int paid = share;
          if (remainder > 0) {
            paid++;
            remainder--;
          }
          seats[seatIndex].chips += paid;
          seats[seatIndex].won += paid;
        }
      }
      if (showdown && best > winningScore) winningScore = best;
    }
    for (auto& seat : seats) {
      if (seat.won > 0) seat.lastMove = Move::Win;
      if (seat.chips <= 0) seat.out = true;
    }
  }

  // Monte Carlo: how often this seat's hand wins (ties count shared) against the players
  // still in, dealing their cards and the rest of the board at random.
  float equity(const int seatIndex, const int trials) {
    int opponents = 0;
    for (int i = 0; i < SEATS; i++) opponents += (i != seatIndex && seats[i].inHand()) ? 1 : 0;
    Card known[7];
    int knownCount = 0;
    known[knownCount++] = seats[seatIndex].hole[0];
    known[knownCount++] = seats[seatIndex].hole[1];
    for (int b = 0; b < boardCount; b++) known[knownCount++] = board[b];

    Card pool[52];
    int poolCount = 0;
    for (uint8_t suit = 0; suit < 4; suit++) {
      for (uint8_t rank = 2; rank <= 14; rank++) {
        const Card card{rank, suit};
        bool used = false;
        for (int k = 0; k < knownCount; k++) used |= known[k] == card;
        if (!used) pool[poolCount++] = card;
      }
    }

    float wins = 0;
    for (int t = 0; t < trials; t++) {
      // Partial shuffle: draw what this trial needs from the front of the pool.
      const int need = (5 - boardCount) + 2 * opponents;
      for (int i = 0; i < need; i++) {
        const int j = i + static_cast<int>(rng.below(static_cast<uint32_t>(poolCount - i)));
        const Card swap = pool[i];
        pool[i] = pool[j];
        pool[j] = swap;
      }
      Card full[7];
      for (int b = 0; b < boardCount; b++) full[2 + b] = board[b];
      int drawn = 0;
      for (int b = boardCount; b < 5; b++) full[2 + b] = pool[drawn++];
      full[0] = seats[seatIndex].hole[0];
      full[1] = seats[seatIndex].hole[1];
      const uint32_t mine = poker::evaluate(full, 7);
      bool lost = false;
      int ties = 0;
      for (int o = 0; o < opponents && !lost; o++) {
        full[0] = pool[drawn++];
        full[1] = pool[drawn++];
        const uint32_t theirs = poker::evaluate(full, 7);
        if (theirs > mine)
          lost = true;
        else if (theirs == mine)
          ties++;
      }
      if (!lost) wins += 1.0f / static_cast<float>(ties + 1);
    }
    return trials > 0 ? wins / static_cast<float>(trials) : 0.0f;
  }

  void decide(const int seatIndex) {
    const Seat& seat = seats[seatIndex];
    int opponents = 0;
    for (int i = 0; i < SEATS; i++) opponents += (i != seatIndex && seats[i].inHand()) ? 1 : 0;
    const float win = equity(seatIndex, 300);
    const int owed = toCall(seatIndex);
    const int potNow = pot();
    const float potOdds = owed > 0 ? static_cast<float>(owed) / static_cast<float>(potNow + owed) : 0.0f;
    // A fair share: what a random hand would win against this many opponents.
    const float fair = 1.0f / static_cast<float>(opponents + 1);
    const float roll = rng.unit();

    float raiseAbove = 0, callMargin = 0, bluff = 0;
    switch (seat.style) {
      case Style::Rock:  // folds a lot, bets big when strong
        raiseAbove = fair * 1.9f;
        callMargin = 0.06f;
        bluff = 0.02f;
        break;
      case Style::Maniac:  // raises often, bluffs
        raiseAbove = fair * 1.25f;
        callMargin = -0.04f;
        bluff = 0.18f;
        break;
      case Style::Station:  // calls almost anything, rarely raises
        raiseAbove = fair * 2.3f;
        callMargin = -0.12f;
        bluff = 0.01f;
        break;
      case Style::Human:
        break;
    }

    const bool wantsRaise = (win >= raiseAbove || roll < bluff) && canRaise(seatIndex);
    if (wantsRaise) {
      // Strength sets the size: half the pot to the whole pot, more when very strong.
      float fraction = 0.5f + (win - fair) * 1.5f;
      if (fraction < 0.5f) fraction = 0.5f;
      if (fraction > 1.5f) fraction = 1.5f;
      int to = currentBet + static_cast<int>(static_cast<float>(potNow + owed) * fraction);
      const int step = bigBlind() / 2 > 0 ? bigBlind() / 2 : 1;
      to = (to + step / 2) / step * step;
      if (win > 0.85f && roll < 0.15f) to = maxRaiseTo(seatIndex);
      raiseTo(to);
      return;
    }
    if (owed == 0) {
      checkOrCall();
      return;
    }
    if (win >= potOdds + callMargin) {
      checkOrCall();
      return;
    }
    fold();
  }

  Rng rng;
  Shoe<1> deck;
  int currentBet = 0;
  int minRaise = START_BIG_BLIND;
  int toAct = -1;
};

}  // namespace games::holdem
