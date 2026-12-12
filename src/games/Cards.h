#pragma once

#include <array>
#include <cstdint>

#include "games/GameRandom.h"

// Playing cards shared by blackjack and hold'em.
namespace games {

enum Suit : uint8_t { Spades = 0, Hearts = 1, Diamonds = 2, Clubs = 3 };

struct Card {
  uint8_t rank = 0;  // 2..14, 14 = ace; 0 = no card
  uint8_t suit = 0;

  bool valid() const { return rank >= 2 && rank <= 14 && suit < 4; }
  bool operator==(const Card& other) const { return rank == other.rank && suit == other.suit; }
};

// "A", "K", "Q", "J", "10" .. "2".
inline const char* rankLabel(const uint8_t rank) {
  static const char* const LABELS[] = {"", "", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K", "A"};
  return rank <= 14 ? LABELS[rank] : "";
}

// One 52-card deck, or a shoe of several, dealt from the top.
template <int Decks>
class Shoe {
 public:
  static constexpr int SIZE = 52 * Decks;

  void shuffle(Rng& rng) {
    int index = 0;
    for (int deck = 0; deck < Decks; deck++) {
      for (uint8_t suit = 0; suit < 4; suit++) {
        for (uint8_t rank = 2; rank <= 14; rank++) cards[index++] = Card{rank, suit};
      }
    }
    for (int i = SIZE - 1; i > 0; i--) {
      const int j = static_cast<int>(rng.below(static_cast<uint32_t>(i + 1)));
      const Card swap = cards[i];
      cards[i] = cards[j];
      cards[j] = swap;
    }
    next = 0;
  }

  Card deal() { return next < SIZE ? cards[next++] : Card{}; }
  int remaining() const { return SIZE - next; }

 private:
  std::array<Card, SIZE> cards{};
  int next = 0;
};

}  // namespace games
