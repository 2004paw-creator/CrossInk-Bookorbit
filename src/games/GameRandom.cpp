#include "games/GameRandom.h"

#if defined(ARDUINO) && !defined(SIMULATOR)
#include <esp_random.h>
#else
#include <random>
#endif

namespace games {

uint64_t entropySeed() {
#if defined(ARDUINO) && !defined(SIMULATOR)
  return (static_cast<uint64_t>(esp_random()) << 32) | esp_random();
#else
  std::random_device device;
  return (static_cast<uint64_t>(device()) << 32) | device();
#endif
}

}  // namespace games
