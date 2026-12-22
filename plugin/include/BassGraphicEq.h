#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <cmath>

#include "BassAmpCab.h"  // basspre biquad helpers

/**
 * Graphic bass EQ pedal (phase 4): 8 bands at classic bass-EQ centres
 * (50/100/200/400/800/1600/3200/6400 Hz), +/-15 dB each, peaking
 * biquads (Q ~1.1, gentle overlap like a pedal graphic EQ; the outer
 * bands are shelves so 50 Hz moves the sub and 6.4 kHz moves the top).
 * Flat = bit-exact-ish (0 dB peaking is identity). Defaults off/flat.
 * Coefficients rebuilt once per block from smoothed gains.
 */
class BassGraphicEq {
public:
  static constexpr int kMaxChannels = 2;
  static constexpr int kBands = 8;
  static constexpr float kFreqs[kBands] = {50.0f, 100.0f, 200.0f, 400.0f,
                                           800.0f, 1600.0f, 3200.0f, 6400.0f};
  struct Params {
    std::array<float, kBands> bandDb{};  // +/-15 dB
  };

  void prepare(double newSampleRate) {
    sampleRate = newSampleRate;
    blockCoeff = basspre::onePoleCoeff(30.0f, sampleRate);
    for (auto& s : bands) s.snap(s.target);
    paramsPrimed = false;
    reset();
  }
  void reset() {
    for (auto& c : channels)
      for (auto& b : c) b.reset();
  }
  void setParams(const Params& p) {
    for (int i = 0; i < kBands; ++i)
      bands[static_cast<size_t>(i)].target =
          juce::jlimit(-15.0f, 15.0f, p.bandDb[static_cast<size_t>(i)]);
    if (!paramsPrimed) {
      for (auto& s : bands) s.snap(s.target);
      paramsPrimed = true;
    }
  }
  void process(juce::AudioBuffer<float>& buffer) {
    const int numChannels = juce::jmin(buffer.getNumChannels(), kMaxChannels);
    const int numSamples = buffer.getNumSamples();
    const float coeff = 1.0f - std::pow(1.0f - blockCoeff, (float)juce::jmax(1, numSamples));
    std::array<std::array<float, 5>, kBands> coeffs;
    for (int i = 0; i < kBands; ++i) {
      const float db = bands[static_cast<size_t>(i)].next(coeff);
      if (i == 0)
        coeffs[static_cast<size_t>(i)] = basspre::lowShelf(sampleRate, kFreqs[i], 0.9f, db);
      else if (i == kBands - 1)
        coeffs[static_cast<size_t>(i)] = basspre::highShelf(sampleRate, kFreqs[i], 0.9f, db);
      else
        coeffs[static_cast<size_t>(i)] = basspre::peaking(sampleRate, kFreqs[i], 1.1f, db);
    }
    for (int ch = 0; ch < numChannels; ++ch) {
      float* s = buffer.getWritePointer(ch);
      auto& chain = channels[static_cast<size_t>(ch)];
      for (int i = 0; i < numSamples; ++i) {
        float x = s[i];
        for (int b = 0; b < kBands; ++b)
          x = chain[static_cast<size_t>(b)].process(x, coeffs[static_cast<size_t>(b)]);
        s[i] = x;
      }
    }
  }

private:
  double sampleRate = 48000.0;
  float blockCoeff = 0.001f;
  bool paramsPrimed = false;
  std::array<std::array<basspre::Biquad, kBands>, kMaxChannels> channels;
  std::array<basspre::Smoothed, kBands> bands{};
};
