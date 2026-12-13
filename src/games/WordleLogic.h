#pragma once

#include <cstdint>
#include <cstring>

// Wordle rules: scoring a guess against the answer, checking a word against the list,
// and the best mark each keyboard letter has earned. No drawing, no input.
namespace games::wordle {

constexpr int WORD_LENGTH = 5;
constexpr int MAX_GUESSES = 6;

enum class Mark : uint8_t { Unknown = 0, Absent, Present, Correct };

// Marks a guess as the original game does: exact positions first, then each remaining
// letter is Present only as many times as the answer has it unmatched. Both words are
// five lowercase letters.
inline void score(const char* guess, const char* answer, Mark out[WORD_LENGTH]) {
  int unmatched[26] = {};
  for (int i = 0; i < WORD_LENGTH; i++) {
    if (guess[i] == answer[i]) {
      out[i] = Mark::Correct;
    } else {
      out[i] = Mark::Absent;
      unmatched[answer[i] - 'a']++;
    }
  }
  for (int i = 0; i < WORD_LENGTH; i++) {
    if (out[i] == Mark::Correct) continue;
    int& left = unmatched[guess[i] - 'a'];
    if (left > 0) {
      out[i] = Mark::Present;
      left--;
    }
  }
}

// True when `word` is in a sorted list packed five letters per word.
inline bool inList(const char* word, const char* packed, const uint16_t count) {
  int low = 0;
  int high = static_cast<int>(count) - 1;
  while (low <= high) {
    const int mid = (low + high) / 2;
    const int cmp = std::strncmp(word, packed + mid * WORD_LENGTH, WORD_LENGTH);
    if (cmp == 0) return true;
    if (cmp < 0)
      high = mid - 1;
    else
      low = mid + 1;
  }
  return false;
}

// What the keyboard shows for each letter: the best mark any guess gave it.
struct Keyboard {
  Mark letters[26] = {};

  void apply(const char* guess, const Mark marks[WORD_LENGTH]) {
    for (int i = 0; i < WORD_LENGTH; i++) {
      Mark& current = letters[guess[i] - 'a'];
      if (static_cast<uint8_t>(marks[i]) > static_cast<uint8_t>(current)) current = marks[i];
    }
  }
  Mark of(const char letter) const { return letters[letter - 'a']; }
};

}  // namespace games::wordle
