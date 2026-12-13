#pragma once

#include <cstdint>

#include "games/Cards.h"

// Ranks poker hands: the best five of up to seven cards, as one number where a bigger
// number is a better hand and equal numbers split the pot.
//
// Layout: category in bits 20-23, then up to five rank nibbles (16..0) breaking ties
// within the category, most significant first.
namespace games::poker {

enum Category : uint8_t {
  HighCard = 0,
  OnePair,
  TwoPair,
  Trips,
  Straight,
  Flush,
  FullHouse,
  Quads,
  StraightFlush,
};

inline Category categoryOf(const uint32_t score) { return static_cast<Category>(score >> 20); }

namespace detail {

inline uint32_t pack(const Category category, const int* ranks, const int count) {
  uint32_t score = static_cast<uint32_t>(category) << 20;
  for (int i = 0; i < count && i < 5; i++) score |= static_cast<uint32_t>(ranks[i]) << (16 - 4 * i);
  return score;
}

// The highest straight in a rank bitmask (bit r set = rank r present; ace also counts
// as 1), as its top rank, or 0.
inline int topOfStraight(const uint16_t mask) {
  const uint16_t withLowAce = static_cast<uint16_t>(mask | ((mask >> 14) & 1u) << 1);
  for (int top = 14; top >= 5; top--) {
    const uint16_t run = static_cast<uint16_t>(0x1Fu << (top - 4));
    if ((withLowAce & run) == run) return top;
  }
  return 0;
}

}  // namespace detail

// Best five-card hand among `count` cards (5..7).
inline uint32_t evaluate(const Card* cards, const int count) {
  int rankCount[15] = {};
  int suitCount[4] = {};
  uint16_t rankMask = 0;
  uint16_t suitMask[4] = {};
  for (int i = 0; i < count; i++) {
    rankCount[cards[i].rank]++;
    suitCount[cards[i].suit]++;
    rankMask |= static_cast<uint16_t>(1u << cards[i].rank);
    suitMask[cards[i].suit] |= static_cast<uint16_t>(1u << cards[i].rank);
  }

  int ranks[5];
  for (int suit = 0; suit < 4; suit++) {
    if (suitCount[suit] < 5) continue;
    const int top = detail::topOfStraight(suitMask[suit]);
    if (top) {
      ranks[0] = top;
      return detail::pack(StraightFlush, ranks, 1);
    }
  }

  int quads = 0, tripsHigh = 0, tripsLow = 0, pairHigh = 0, pairLow = 0;
  for (int rank = 14; rank >= 2; rank--) {
    const int n = rankCount[rank];
    if (n == 4 && !quads) {
      quads = rank;
    } else if (n == 3) {
      if (!tripsHigh)
        tripsHigh = rank;
      else if (!tripsLow)
        tripsLow = rank;
    } else if (n == 2) {
      if (!pairHigh)
        pairHigh = rank;
      else if (!pairLow)
        pairLow = rank;
    }
  }

  // The highest ranks not in `skip1`/`skip2`, into ranks[from..].
  auto fillKickers = [&](int from, const int want, const int skip1, const int skip2) {
    for (int rank = 14; rank >= 2 && from < want; rank--) {
      if (rankCount[rank] == 0 || rank == skip1 || rank == skip2) continue;
      ranks[from++] = rank;
    }
  };

  if (quads) {
    ranks[0] = quads;
    fillKickers(1, 2, quads, 0);
    return detail::pack(Quads, ranks, 2);
  }
  if (tripsHigh && (tripsLow || pairHigh)) {
    ranks[0] = tripsHigh;
    ranks[1] = tripsLow > pairHigh ? tripsLow : pairHigh;
    return detail::pack(FullHouse, ranks, 2);
  }
  for (int suit = 0; suit < 4; suit++) {
    if (suitCount[suit] < 5) continue;
    int n = 0;
    for (int rank = 14; rank >= 2 && n < 5; rank--) {
      if (suitMask[suit] & (1u << rank)) ranks[n++] = rank;
    }
    return detail::pack(Flush, ranks, 5);
  }
  if (const int top = detail::topOfStraight(rankMask)) {
    ranks[0] = top;
    return detail::pack(Straight, ranks, 1);
  }
  if (tripsHigh) {
    ranks[0] = tripsHigh;
    fillKickers(1, 3, tripsHigh, 0);
    return detail::pack(Trips, ranks, 3);
  }
  if (pairHigh && pairLow) {
    ranks[0] = pairHigh;
    ranks[1] = pairLow;
    fillKickers(2, 3, pairHigh, pairLow);
    return detail::pack(TwoPair, ranks, 3);
  }
  if (pairHigh) {
    ranks[0] = pairHigh;
    fillKickers(1, 4, pairHigh, 0);
    return detail::pack(OnePair, ranks, 4);
  }
  fillKickers(0, 5, 0, 0);
  return detail::pack(HighCard, ranks, 5);
}

}  // namespace games::poker
