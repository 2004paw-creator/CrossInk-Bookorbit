#pragma once

#include <cstdint>

// Small, fast random numbers for the games: xorshift64*, seeded once from the hardware
// RNG (GameRandom.cpp). Not for anything security-related.
namespace games {

class Rng {
 public:
  explicit Rng(const uint64_t seed = 0) { reseed(seed); }

  void reseed(const uint64_t seed) { state = seed != 0 ? seed : 0x9E3779B97F4A7C15ull; }

  uint32_t next() {
    state ^= state >> 12;
    state ^= state << 25;
    state ^= state >> 27;
    return static_cast<uint32_t>((state * 0x2545F4914F6CDD1Dull) >> 32);
  }

  // Uniform in [0, n). n == 0 returns 0.
  uint32_t below(const uint32_t n) {
    if (n == 0) return 0;
    // Rejection keeps the distribution exact; the loop almost never repeats.
    const uint32_t limit = UINT32_MAX - UINT32_MAX % n;
    uint32_t value;
    do {
      value = next();
    } while (value >= limit);
    return value % n;
  }

  // Uniform in [0, 1).
  float unit() { return static_cast<float>(next() >> 8) / static_cast<float>(1u << 24); }

 private:
  uint64_t state = 0;
};

// A seed from the hardware RNG on the device, std::random_device elsewhere.
uint64_t entropySeed();

}  // namespace games
