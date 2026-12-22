#pragma once
#include <algorithm>
#include <array>
#include <string>
#include <vector>

// Pedalboard order (Worship Station): rearrangeable effect pedals encoded
// as a permutation index in the bassBoardOrder APVTS choice parameter, so
// the order persists in DAW state and presets with no extra plumbing.
// Tuner stays at the input; amp then cabinet stay at the end.
//
// Phase 4 added a sixth pedal (graphic EQ). Migration: indices 0..119 keep
// their phase-2/3 meaning exactly (the five old pedals in the old order,
// EQ appended last, switched off by default), so old sessions/presets open
// with the same chain. Indices 120..719 enumerate the remaining 600
// permutations (EQ not last) in factorial order. encode/decode are exact
// inverses over all 720.
namespace bassboard {

enum Pedal { kComp = 0, kOctaver = 1, kSynth = 2, kDrive = 3, kPreamp = 4, kEq = 5, kRat = 6, kCount = 7 };

inline const char* pedalName(int pedal) {
  static const char* names[kCount] = {"Comp", "Octaver", "Synth", "Drive", "Preamp", "EQ", "Rat"};
  return (pedal >= 0 && pedal < kCount) ? names[pedal] : "?";
}

inline constexpr int kPermutations = 5040;  // 7!
inline constexpr int kLegacyPermutations = 720;  // 6! (Rat last; 0..119 also EQ last)

namespace detail {
inline int factorial(int n) {
  int f = 1;
  for (int i = 2; i <= n; ++i) f *= i;
  return f;
}
// Factorial-number-system decode of `index` over `pool`.
inline std::vector<int> decodePool(int index, std::vector<int> pool) {
  std::vector<int> order;
  int n = index;
  while (!pool.empty()) {
    const int fact = factorial(static_cast<int>(pool.size()) - 1);
    const int pick = fact > 0 ? n / fact : 0;
    n -= pick * fact;
    order.push_back(pool[static_cast<size_t>(pick)]);
    pool.erase(pool.begin() + pick);
  }
  return order;
}
inline int encodePool(const std::vector<int>& order, std::vector<int> pool) {
  int index = 0;
  for (int pedal : order) {
    int pick = 0;
    while (pick < static_cast<int>(pool.size()) && pool[static_cast<size_t>(pick)] != pedal)
      ++pick;
    index += pick * factorial(static_cast<int>(pool.size()) - 1);
    if (pick < static_cast<int>(pool.size()))
      pool.erase(pool.begin() + pick);
  }
  return index;
}
}  // namespace detail

inline std::array<int, kCount> decode(int index) {
  const int n = ((index % kPermutations) + kPermutations) % kPermutations;
  std::array<int, kCount> order{};
  if (n < kLegacyPermutations) {
    // Phase-4 six-pedal scheme (itself preserving 0..119 = five pedals +
    // EQ last), with the Rat appended last and off by default.
    std::array<int, 6> six{};
    if (n < 120) {
      const auto five = detail::decodePool(n, {kComp, kOctaver, kSynth, kDrive, kPreamp});
      std::copy(five.begin(), five.end(), six.begin());
      six[5] = kEq;
    } else {
      int seen = -1;
      for (int i = 0; i < 720; ++i) {
        const auto perm = detail::decodePool(i, {kComp, kOctaver, kSynth, kDrive, kPreamp, kEq});
        if (perm.back() == kEq) continue;
        if (++seen == n - 120) { std::copy(perm.begin(), perm.end(), six.begin()); break; }
      }
    }
    std::copy(six.begin(), six.end(), order.begin());
    order[kCount - 1] = kRat;
    return order;
  }
  // Remaining permutations: enumerate all 720 in factorial order and take
  // the (n-120)-th whose last pedal is not the EQ. 720 iterations of a
  // tiny decode, called once per block / UI layout -- negligible, and it
  // keeps the mapping obviously bijective.
  int seen = -1;
  for (int i = 0; i < kPermutations; ++i) {
    const auto perm = detail::decodePool(i, {kComp, kOctaver, kSynth, kDrive, kPreamp, kEq, kRat});
    if (perm.back() == kRat)
      continue;
    if (++seen == n - kLegacyPermutations) {
      std::copy(perm.begin(), perm.end(), order.begin());
      return order;
    }
  }
  return order;  // unreachable
}

inline int encode(const std::array<int, kCount>& order) {
  if (order[kCount - 1] == kRat) {
    // Inverse of the legacy six-pedal scheme.
    std::array<int, 6> six{};
    std::copy(order.begin(), order.end() - 1, six.begin());
    if (six[5] == kEq) {
      const std::vector<int> five(six.begin(), six.end() - 1);
      return detail::encodePool(five, {kComp, kOctaver, kSynth, kDrive, kPreamp});
    }
    int seen = -1;
    for (int i = 0; i < 720; ++i) {
      const auto perm = detail::decodePool(i, {kComp, kOctaver, kSynth, kDrive, kPreamp, kEq});
      if (perm.back() == kEq) continue;
      ++seen;
      bool same = true;
      for (int s2 = 0; s2 < 6; ++s2) same = same && perm[static_cast<size_t>(s2)] == six[static_cast<size_t>(s2)];
      if (same) return 120 + seen;
    }
    return 0;
  }
  int seen = -1;
  for (int i = 0; i < kPermutations; ++i) {
    const auto perm = detail::decodePool(i, {kComp, kOctaver, kSynth, kDrive, kPreamp, kEq, kRat});
    if (perm.back() == kRat)
      continue;
    ++seen;
    bool same = true;
    for (int s = 0; s < kCount; ++s)
      same = same && perm[static_cast<size_t>(s)] == order[static_cast<size_t>(s)];
    if (same)
      return kLegacyPermutations + seen;
  }
  return 0;  // unreachable for a valid permutation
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
