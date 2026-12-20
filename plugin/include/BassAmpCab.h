#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <cmath>

#include "BassPreStage.h"

/**
 * Classic bass head + cabinet simulation (phase 2), the offline
 * alternative to a NAM capture: works with no account and no internet.
 *
 * Head: voiced after the classic all-tube bass head architecture
 * Matheus referenced (no trademark in the product): Gain with soft
 * preamp saturation, -15 dB input pad, Ultra Lo (+2 dB @ 40 Hz,
 * -10 dB @ 500 Hz) and Ultra Hi (+9 dB @ 8 kHz) switches, Bass
 * +/-12 dB @ 40 Hz, Midrange +10/-20 dB with a 5-position frequency
 * selector (220/450/800/1600/3000 Hz), Treble +15/-20 dB @ 4 kHz, and
 * a Master that drives a soft power-stage saturation/compression --
 * the classic growl is Gain + Master pushed together. Defaults are
 * noon/unity-safe; nothing explodes unasked.
 *
 * Cabinet: filter-network voices (not convolution): each voice is a
 * high-pass (cabinet thump floor), a low-mid resonance peak, and a
 * steep 3-pole low-pass rolloff where a real bass cab gives up, plus
 * a microphone/presence blend that mixes a brighter parallel path.
 * Voices: 8x10 "fridge" (dark, deep), 4x10 (balanced), 1x15 (round,
 * soft top), DI (no cabinet). Runs after whichever amp source is
 * selected; after a NAM capture that already includes an IR the user
 * can bypass it (its own power switch).
 */

namespace basspre {

struct Biquad {
  float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
  float process(float x, const std::array<float, 5>& c) {
    const float y = c[0] * x + c[1] * x1 + c[2] * x2 - c[3] * y1 - c[4] * y2;
    x2 = x1; x1 = x; y2 = y1; y1 = y;
    return y;
  }
  void reset() { x1 = x2 = y1 = y2 = 0.0f; }
};

inline std::array<float, 5> peaking(double sr, float freq, float q, float gainDb) {
  const float a = std::pow(10.0f, gainDb / 40.0f);
  const float w = juce::MathConstants<float>::twoPi * freq / (float)sr;
  const float alpha = std::sin(w) / (2.0f * q);
  const float cosw = std::cos(w);
  const float a0 = 1.0f + alpha / a;
  return {(1.0f + alpha * a) / a0, -2.0f * cosw / a0, (1.0f - alpha * a) / a0,
          -2.0f * cosw / a0, (1.0f - alpha / a) / a0};
}
inline std::array<float, 5> lowShelf(double sr, float freq, float q, float gainDb) {
  const float a = std::pow(10.0f, gainDb / 40.0f);
  const float w = juce::MathConstants<float>::twoPi * freq / (float)sr;
  const float alpha = std::sin(w) / (2.0f * q);
  const float cosw = std::cos(w);
  const float sq = 2.0f * std::sqrt(a) * alpha;
  const float a0 = (a + 1.0f) + (a - 1.0f) * cosw + sq;
  return {a * ((a + 1.0f) - (a - 1.0f) * cosw + sq) / a0,
          2.0f * a * ((a - 1.0f) - (a + 1.0f) * cosw) / a0,
          a * ((a + 1.0f) - (a - 1.0f) * cosw - sq) / a0,
          -2.0f * ((a - 1.0f) + (a + 1.0f) * cosw) / a0,
          ((a + 1.0f) + (a - 1.0f) * cosw - sq) / a0};
}
inline std::array<float, 5> highShelf(double sr, float freq, float q, float gainDb) {
  const float a = std::pow(10.0f, gainDb / 40.0f);
  const float w = juce::MathConstants<float>::twoPi * freq / (float)sr;
  const float alpha = std::sin(w) / (2.0f * q);
  const float cosw = std::cos(w);
  const float sq = 2.0f * std::sqrt(a) * alpha;
  const float a0 = (a + 1.0f) - (a - 1.0f) * cosw + sq;
  return {a * ((a + 1.0f) + (a - 1.0f) * cosw + sq) / a0,
          -2.0f * a * ((a - 1.0f) + (a + 1.0f) * cosw) / a0,
          a * ((a + 1.0f) + (a - 1.0f) * cosw - sq) / a0,
          2.0f * ((a - 1.0f) - (a + 1.0f) * cosw) / a0,
          ((a + 1.0f) - (a - 1.0f) * cosw - sq) / a0};
}

}  // namespace basspre

class BassHead {
public:
  static constexpr int kMaxChannels = 2;
  static constexpr float kMidFreqs[5] = {220.0f, 450.0f, 800.0f, 1600.0f, 3000.0f};
  struct Params {
    float gain = 5.0f;    // 0..10, noon ~ clean unity-ish
    float master = 5.0f;  // 0..10, noon unity, push = power growl
    float bassDb = 0.0f;  // +/-12 @ 40 Hz
    float midDb = 0.0f;   // +10/-20
    int midFreqIdx = 1;   // 0..4
    float trebleDb = 0.0f;  // +15/-20 @ 4 kHz
    bool ultraLo = false;
    bool ultraHi = false;
    bool pad = false;  // -15 dB input
  };

  void prepare(double newSampleRate) {
    sampleRate = newSampleRate;
    blockCoeff = basspre::onePoleCoeff(30.0f, sampleRate);
    envAttack = basspre::onePoleCoeff(5.0f, sampleRate);
    envRelease = basspre::onePoleCoeff(180.0f, sampleRate);
    snapAll();
    paramsPrimed = false;
    reset();
  }
  void reset() {
    for (auto& c : channels) {
      c.bass.reset(); c.mid.reset(); c.treble.reset();
      c.ultraLoShelf.reset(); c.ultraLoDip.reset(); c.ultraHiShelf.reset();
    }
    powerEnv = 0.0f;
  }
  void setParams(const Params& p) {
    gain.target = juce::jlimit(0.0f, 10.0f, p.gain);
    master.target = juce::jlimit(0.0f, 10.0f, p.master);
    bassDb.target = juce::jlimit(-12.0f, 12.0f, p.bassDb);
    midDb.target = juce::jlimit(-20.0f, 10.0f, p.midDb);
    trebleDb.target = juce::jlimit(-20.0f, 15.0f, p.trebleDb);
    midFreqIdx = juce::jlimit(0, 4, p.midFreqIdx);
    ultraLo = p.ultraLo;
    ultraHi = p.ultraHi;
    pad = p.pad;
    if (!paramsPrimed) {
      snapAll();
      paramsPrimed = true;
    }
  }
  void process(juce::AudioBuffer<float>& buffer) {
    const int numChannels = juce::jmin(buffer.getNumChannels(), kMaxChannels);
    const int numSamples = buffer.getNumSamples();
    const float coeff = 1.0f - std::pow(1.0f - blockCoeff, (float)numSamples);
    const float gainKnob = gain.next(coeff);
    const float masterKnob = master.next(coeff);
    const float bass = bassDb.next(coeff);
    const float mid = midDb.next(coeff);
    const float treble = trebleDb.next(coeff);

    const auto bassC = basspre::lowShelf(sampleRate, 40.0f, 0.7f, bass);
    const auto midC = basspre::peaking(sampleRate, kMidFreqs[midFreqIdx], 0.9f, mid);
    const auto trebleC = basspre::highShelf(sampleRate, 4000.0f, 0.7f, treble);
    const auto uloShelfC = basspre::lowShelf(sampleRate, 40.0f, 0.7f, ultraLo ? 2.0f : 0.0f);
    const auto uloDipC = basspre::peaking(sampleRate, 500.0f, 0.8f, ultraLo ? -10.0f : 0.0f);
    const auto uhiC = basspre::highShelf(sampleRate, 8000.0f, 0.7f, ultraHi ? 9.0f : 0.0f);

    const float padGain = pad ? juce::Decibels::decibelsToGain(-15.0f) : 1.0f;
    // Preamp: gain knob drives soft saturation; noon is near-clean.
    const float preDrive = std::exp((gainKnob - 5.0f) * 0.32f);  // 0.2x..5x
    const float preMakeup = 1.0f / std::sqrt(preDrive);
    // Power stage: master pushes into saturation/compression.
    const float powerDrive = std::exp((masterKnob - 5.0f) * 0.28f);
    const float masterGain = juce::Decibels::decibelsToGain((masterKnob - 5.0f) * 1.6f);

    for (int i = 0; i < numSamples; ++i) {
      float peak = 0.0f;
      for (int ch = 0; ch < numChannels; ++ch)
        peak = juce::jmax(peak, std::abs(buffer.getSample(ch, i)));
      powerEnv += (peak > powerEnv ? envAttack : envRelease) * (peak - powerEnv);
      // Power compression: sustained loud playing squeezes a few dB.
      const float squeeze =
          1.0f - 0.35f * juce::jlimit(0.0f, 1.0f, (masterKnob - 5.0f) / 5.0f) *
                     juce::jlimit(0.0f, 1.0f, powerEnv * 1.5f);
      for (int ch = 0; ch < numChannels; ++ch) {
        auto& c = channels[static_cast<size_t>(ch)];
        float x = buffer.getSample(ch, i) * padGain;
        x = std::tanh(x * preDrive * 1.4f) / 1.4f * preMakeup * 1.15f;
        x = c.ultraLoShelf.process(x, uloShelfC);
        x = c.ultraLoDip.process(x, uloDipC);
        x = c.bass.process(x, bassC);
        x = c.mid.process(x, midC);
        x = c.treble.process(x, trebleC);
        x = c.ultraHiShelf.process(x, uhiC);
        x = std::tanh(x * powerDrive * 1.2f) / 1.2f;
        buffer.setSample(ch, i, x * masterGain * squeeze * 0.9f);
      }
    }
  }

private:
  struct Channel {
    basspre::Biquad bass, mid, treble, ultraLoShelf, ultraLoDip, ultraHiShelf;
  };
  void snapAll() {
    gain.snap(gain.target); master.snap(master.target); bassDb.snap(bassDb.target);
    midDb.snap(midDb.target); trebleDb.snap(trebleDb.target);
  }
  double sampleRate = 48000.0;
  float blockCoeff = 0.001f, envAttack = 0.01f, envRelease = 0.001f, powerEnv = 0.0f;
  int midFreqIdx = 1;
  bool ultraLo = false, ultraHi = false, pad = false, paramsPrimed = false;
  std::array<Channel, kMaxChannels> channels;
  basspre::Smoothed gain{5, 5}, master{5, 5}, bassDb{0, 0}, midDb{0, 0}, trebleDb{0, 0};
};

class BassCabinet {
public:
  static constexpr int kMaxChannels = 2;
  enum Voice { kFridge810 = 0, kCab410 = 1, kCab115 = 2, kDi = 3 };
  struct Params {
    int voice = kFridge810;
    float mic = 0.4f;    // 0..1 presence / mic position blend
    float level = 0.8f;  // 0..1
  };

  void prepare(double newSampleRate) {
    sampleRate = newSampleRate;
    paramCoeff = basspre::onePoleCoeff(10.0f, sampleRate);
    mic.snap(mic.target);
    level.snap(level.target);
    paramsPrimed = false;
    reset();
  }
  void reset() {
    for (auto& c : channels) {
      c.hp.reset(); c.bump.reset();
      c.lp[0] = c.lp[1] = c.lp[2] = 0.0f;
      c.brightLp = 0;
    }
  }
  void setParams(const Params& p) {
    voice = juce::jlimit(0, 3, p.voice);
    mic.target = juce::jlimit(0.0f, 1.0f, p.mic);
    level.target = juce::jlimit(0.0f, 1.0f, p.level);
    if (!paramsPrimed) {
      mic.snap(mic.target);
      level.snap(level.target);
      paramsPrimed = true;
    }
  }
  void process(juce::AudioBuffer<float>& buffer) {
    if (voice == kDi) {
      buffer.applyGain(level.next(paramCoeff) * 1.25f);
      return;
    }
    struct VoiceSpec { float hpHz, bumpHz, bumpDb, lpHz; };
    static constexpr VoiceSpec specs[3] = {
        {32.0f, 85.0f, 3.5f, 3600.0f},   // 8x10 fridge: deep, dark
        {40.0f, 100.0f, 2.5f, 5200.0f},  // 4x10: balanced
        {36.0f, 75.0f, 3.0f, 2900.0f},   // 1x15: round, soft top
    };
    const auto& spec = specs[voice];
    const auto hpC = basspre::peaking(sampleRate, spec.hpHz, 0.7f, -6.0f);
    const auto bumpC = basspre::peaking(sampleRate, spec.bumpHz, 0.9f, spec.bumpDb);
    const float lpCoeff = 1.0f - std::exp(-juce::MathConstants<float>::twoPi * spec.lpHz /
                                          (float)sampleRate);
    const float brightCoeff = 1.0f - std::exp(-juce::MathConstants<float>::twoPi * 8500.0f /
                                              (float)sampleRate);
    const int numChannels = juce::jmin(buffer.getNumChannels(), kMaxChannels);
    const int numSamples = buffer.getNumSamples();
    for (int i = 0; i < numSamples; ++i) {
      const float micAmt = mic.next(paramCoeff);
      const float lvl = level.next(paramCoeff) * 1.25f;
      for (int ch = 0; ch < numChannels; ++ch) {
        auto& c = channels[static_cast<size_t>(ch)];
        float x = buffer.getSample(ch, i);
        x = c.hp.process(x, hpC);
        x = c.bump.process(x, bumpC);
        c.brightLp += brightCoeff * (x - c.brightLp);
        float dark = x;
        for (int s = 0; s < 3; ++s) {
          c.lp[s] += lpCoeff * (dark - c.lp[s]);
          dark = c.lp[s];
        }
        buffer.setSample(ch, i, (dark * (1.0f - micAmt * 0.55f) + c.brightLp * micAmt * 0.55f) * lvl);
      }
    }
  }

private:
  struct Channel {
    basspre::Biquad hp, bump;
    float lp[3] = {0, 0, 0};
    float brightLp = 0;
  };
  double sampleRate = 48000.0;
  float paramCoeff = 0.01f;
  int voice = kFridge810;
  bool paramsPrimed = false;
  std::array<Channel, kMaxChannels> channels;
  basspre::Smoothed mic{0.4f, 0.4f}, level{0.8f, 0.8f};
};
