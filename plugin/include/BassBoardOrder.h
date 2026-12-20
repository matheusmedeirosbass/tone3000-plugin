#pragma once
#include <array>
#include <string>
#include <vector>

// Pedalboard order (Worship Station phase 2): the five rearrangeable
// effect pedals, encoded as a permutation index 0..119 in the
// bassBoardOrder APVTS choice parameter, so the order persists in DAW
// state and presets with no extra state plumbing, and old sessions
// (parameter absent) land on index 0 = the default order below.
// Tuner stays at the input; amp then cabinet stay at the end.
namespace bassboard {

enum Pedal { kComp = 0, kOctaver = 1, kSynth = 2, kDrive = 3, kPreamp = 4, kCount = 5 };

inline const char* pedalName(int pedal) {
  static const char* names[kCount] = {"Comp", "Octaver", "Synth", "Drive", "Preamp"};
  return (pedal >= 0 && pedal < kCount) ? names[pedal] : "?";
}

inline constexpr int kPermutations = 120;  // 5!

// Factorial number system: index -> order[slot] = pedal.
inline std::array<int, kCount> decode(int index) {
  std::vector<int> pool = {kComp, kOctaver, kSynth, kDrive, kPreamp};
  std::array<int, kCount> order{};
  int n = ((index % kPermutations) + kPermutations) % kPermutations;
  for (int slot = 0; slot < kCount; ++slot) {
    int fact = 1;
    for (int i = 2; i < kCount - slot; ++i)
      fact *= i;
    const int pick = fact > 0 ? n / fact : 0;
    n -= pick * fact;
    order[static_cast<size_t>(slot)] = pool[static_cast<size_t>(pick)];
    pool.erase(pool.begin() + pick);
  }
  return order;
}

inline int encode(const std::array<int, kCount>& order) {
  std::vector<int> pool = {kComp, kOctaver, kSynth, kDrive, kPreamp};
  int index = 0;
  for (int slot = 0; slot < kCount; ++slot) {
    int pick = 0;
    while (pick < static_cast<int>(pool.size()) && pool[static_cast<size_t>(pick)] != order[static_cast<size_t>(slot)])
      ++pick;
    int fact = 1;
    for (int i = 2; i < kCount - slot; ++i)
      fact *= i;
    index += pick * fact;
    if (pick < static_cast<int>(pool.size()))
      pool.erase(pool.begin() + pick);
  }
  return index;
}

inline std::string label(int index) {
  const auto order = decode(index);
  std::string s;
  for (int slot = 0; slot < kCount; ++slot) {
    if (slot)
      s += " > ";
    s += pedalName(order[static_cast<size_t>(slot)]);
  }
  return s;
}

}  // namespace bassboard
