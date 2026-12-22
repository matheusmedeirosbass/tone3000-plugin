#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include <memory>

#include "BassCabIr.h"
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
 * Cabinet: see BassCabinet below -- built-in filter-network voices with
 * phase-3 character/pressure, DI, and an external-IR convolution voice.
 * Runs after whichever amp source is selected; after a NAM capture that
 * already includes an IR the user can bypass it (its own power switch).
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

/**
 * Cabinet block. Built-in voices are filter networks with real character
 * (phase-3 voicing: Matheus heard the phase-2 voices as "fraquinho",
 * barely changing the sound, with no 8x10 pressure):
 *  - 8x10: wall of pressure -- +6 dB bump at 80 Hz, low-mid body, scooped
 *    mids, dark 10"-without-tweeter top (3-pole rolloff ~3.2 kHz) and the
 *    most speaker breakup when pushed.
 *  - 4x10: articulated -- smaller bump, presence lift, brighter top.
 *  - 1x15: round and deep -- bump lower (62 Hz), mids well back, soft top.
 *  - DI: direct, no colour (level only).
 *  - IR externo: real convolution (juce::dsp::Convolution, zero-latency
 *    engine, same as the TONE3000 chain IRs) of a user .wav loaded via
 *    BassCabIr.h; resampled to the session rate by the convolver, energy-
 *    normalised (gain clamped 0.25..4) so it neither explodes nor
 *    vanishes, silence-trimmed at the edges. Switching back to a built-in
 *    voice keeps the loaded IR. With no IR loaded the external voice
 *    falls back to DI level (never silence, never a blast).
 * Mic moves the character audibly: left = darker/fatter (lower rolloff,
 * more bump, less presence), right = presence/attack (rolloff opens,
 * presence shelf up, brighter parallel path). Per-voice compensation
 * gains keep switching cabs from jumping in level while the weight
 * differences stay obvious. Measured curves: FASE3.md.
 */
class BassCabinet {
public:
  static constexpr int kMaxChannels = 2;
  // Indices 0-4 keep their phase-2/3 meaning (old sessions); the
  // Italiana 4x10 (phase 4) is appended as 5 and the UI orders the
  // buttons Geladeira / DB / Italiana / 1x15 / DI / IR.
  enum Voice { kFridge810 = 0, kDb410 = 1, kCab115 = 2, kDi = 3, kExternalIr = 4, kItaliana410 = 5 };
  struct Params {
    int voice = kFridge810;
    float mic = 0.4f;    // 0..1 dark/fat .. presence/attack
    float level = 0.8f;  // 0..1
  };

  void prepare(double newSampleRate, int maxBlockSize = 512) {
    sampleRate = newSampleRate;
    maxBlock = juce::jlimit(32, 8192, maxBlockSize);
    paramCoeff = basspre::onePoleCoeff(10.0f, sampleRate);
    mic.snap(mic.target);
    level.snap(level.target);
    paramsPrimed = false;
    if (externalIr.isValid())
      convolver = buildConvolver(externalIr, sampleRate, maxBlock);
    reset();
  }
  void reset() {
    for (auto& c : channels) {
      c.hp.reset(); c.bump.reset(); c.body.reset(); c.scoop.reset(); c.pres.reset();
      c.lp[0] = c.lp[1] = c.lp[2] = 0.0f;
      c.brightLp = 0;
      c.irLp = 0;
    }
    if (convolver != nullptr)
      convolver->reset();
  }
  void setParams(const Params& p) {
    voice = juce::jlimit(0, 5, p.voice);
    mic.target = juce::jlimit(0.0f, 1.0f, p.mic);
    level.target = juce::jlimit(0.0f, 1.0f, p.level);
    if (!paramsPrimed) {
      mic.snap(mic.target);
      level.snap(level.target);
      paramsPrimed = true;
    }
  }

  // --- External IR -----------------------------------------------------
  // Build a ready-to-run convolver off the audio thread (FFT setup +
  // install-fade elapse on silence, like the chain model loader), then
  // installExternalIr() swaps it in. The processor holds its chain lock
  // for the swap; tests call both back to back.
  static std::unique_ptr<juce::dsp::Convolution> buildConvolver(const basscabir::IrData& ir,
                                                                double sessionSampleRate,
                                                                int maxBlockSize) {
    auto conv = std::make_unique<juce::dsp::Convolution>();
    juce::AudioBuffer<float> kernel = ir.samples;
    // Energy normalisation: scale so the IR's total energy is ~unity
    // (a delta IR stays a delta), gain clamped so a whisper-quiet or
    // clipped file cannot explode or vanish.
    double energy = 0.0;
    for (int ch = 0; ch < kernel.getNumChannels(); ++ch) {
      const float* s = kernel.getReadPointer(ch);
      for (int i = 0; i < kernel.getNumSamples(); ++i)
        energy += static_cast<double>(s[i]) * s[i];
    }
    energy /= juce::jmax(1, kernel.getNumChannels());
    const float normGain =
        energy > 0.0 ? juce::jlimit(0.25f, 4.0f, static_cast<float>(1.0 / std::sqrt(energy)))
                     : 1.0f;
    kernel.applyGain(normGain);
    const bool stereo = kernel.getNumChannels() > 1;
    conv->loadImpulseResponse(std::move(kernel), ir.sampleRate,
                              stereo ? juce::dsp::Convolution::Stereo::yes
                                     : juce::dsp::Convolution::Stereo::no,
                              juce::dsp::Convolution::Trim::yes,
                              juce::dsp::Convolution::Normalise::no);
    const juce::dsp::ProcessSpec spec{sessionSampleRate,
                                      static_cast<juce::uint32>(juce::jlimit(32, 8192, maxBlockSize)),
                                      2};
    conv->prepare(spec);
    // Elapse JUCE's ~50 ms install crossfade on silence so the engine is
    // deterministically full-wet when it goes live (loader pattern).
    juce::AudioBuffer<float> silence(2, static_cast<int>(spec.maximumBlockSize));
    silence.clear();
    const int warmup = static_cast<int>(sessionSampleRate * 0.15);
    for (int done = 0; done < warmup; done += static_cast<int>(spec.maximumBlockSize)) {
      juce::AudioBuffer<float> chunk = silence;
      juce::dsp::AudioBlock<float> block(chunk);
      conv->process(juce::dsp::ProcessContextReplacing<float>(block));
    }
    return conv;
  }
  void installExternalIr(basscabir::IrData ir,
                         std::unique_ptr<juce::dsp::Convolution> readyConvolver) {
    externalIr = std::move(ir);
    convolver = std::move(readyConvolver);
  }
  // Convenience for single-threaded callers (tests): build + install.
  void loadExternalIr(basscabir::IrData ir) {
    auto ready = buildConvolver(ir, sampleRate, maxBlock);
    installExternalIr(std::move(ir), std::move(ready));
  }
  void clearExternalIr() {
    externalIr = {};
    convolver.reset();
  }
  bool hasExternalIr() const { return externalIr.isValid() && convolver != nullptr; }
  juce::String externalIrName() const { return externalIr.name; }
  int externalIrLatencySamples() const {
    return convolver != nullptr ? convolver->getLatency() : 0;
  }

  void process(juce::AudioBuffer<float>& buffer) {
    const int numChannels = juce::jmin(buffer.getNumChannels(), kMaxChannels);
    const int numSamples = buffer.getNumSamples();
    if (voice == kDi || (voice == kExternalIr && !hasExternalIr())) {
      buffer.applyGain(level.next(paramCoeff) * 1.25f);
      return;
    }
    if (voice == kExternalIr) {
      processExternalIr(buffer, numChannels, numSamples);
      return;
    }
    struct VoiceSpec {
      float hpHz, hpDb, bumpHz, bumpDb, bodyHz, bodyDb, scoopHz, scoopDb, presHz, presDb, lpHz,
          breakup, compGain;
    };
    // Phase-4 model voices (alternative names, no trademarks):
    // Geladeira 8x10 = sealed fridge pressure, no tweeter, dark;
    // DB 4x10 = punchy ported 4x10 with tweeter, firm lows, present top;
    // Italiana 4x10 = light neodymium 4x10, articulate mids, soft top;
    // 1x15 = round/deep. Index order here is by voice enum for the
    // built-ins: 0 fridge, 1 DB, 2 1x15, 5 Italiana (see specFor).
    static constexpr VoiceSpec fridge{30.0f, -5.0f, 78.0f, 6.5f, 175.0f, 3.5f, 620.0f, -3.5f,
                                      2400.0f, -3.0f, 3000.0f, 0.34f, 0.76f};
    static constexpr VoiceSpec db410{36.0f, -4.0f, 95.0f, 4.0f, 220.0f, 2.0f, 680.0f, -1.5f,
                                     3200.0f, 3.5f, 7200.0f, 0.16f, 0.84f};
    static constexpr VoiceSpec cab115{28.0f, -4.0f, 60.0f, 6.5f, 135.0f, 2.5f, 460.0f, -5.0f,
                                      2000.0f, -4.0f, 2300.0f, 0.24f, 0.80f};
    static constexpr VoiceSpec italiana{40.0f, -4.5f, 105.0f, 2.5f, 320.0f, 3.0f, 900.0f, 1.0f,
                                        2800.0f, 1.5f, 5800.0f, 0.10f, 0.88f};
    const VoiceSpec& spec = voice == kDb410 ? db410 : voice == kCab115 ? cab115
                            : voice == kItaliana410 ? italiana : fridge;
    // Mic at block rate for coefficients; level stays per-sample.
    const float micAmt = mic.next(
        1.0f - std::pow(1.0f - paramCoeff, static_cast<float>(juce::jmax(1, numSamples))));
    const auto hpC = basspre::peaking(sampleRate, spec.hpHz, 0.7f, spec.hpDb);
    const auto bumpC =
        basspre::peaking(sampleRate, spec.bumpHz, 0.8f, spec.bumpDb * (1.2f - 0.45f * micAmt));
    const auto bodyC = basspre::peaking(sampleRate, spec.bodyHz, 0.9f, spec.bodyDb);
    const auto scoopC = basspre::peaking(sampleRate, spec.scoopHz, 0.9f, spec.scoopDb);
    const auto presC =
        basspre::peaking(sampleRate, spec.presHz, 0.9f, spec.presDb + (micAmt - 0.4f) * 6.0f);
    const float lpHz = spec.lpHz * (0.55f + 1.1f * micAmt);
    const float lpCoeff = 1.0f - std::exp(-juce::MathConstants<float>::twoPi * lpHz /
                                          static_cast<float>(sampleRate));
    const float brightCoeff = 1.0f - std::exp(-juce::MathConstants<float>::twoPi * 8500.0f /
                                              static_cast<float>(sampleRate));
    const float brightBlend = 0.10f + 0.50f * micAmt;
    const float breakupK = 1.0f + 2.0f * spec.breakup;
    for (int i = 0; i < numSamples; ++i) {
      const float lvl = level.next(paramCoeff) * 1.25f * spec.compGain;
      for (int ch = 0; ch < numChannels; ++ch) {
        auto& c = channels[static_cast<size_t>(ch)];
        float x = buffer.getSample(ch, i);
        x = c.hp.process(x, hpC);
        x = c.bump.process(x, bumpC);
        x = c.body.process(x, bodyC);
        // Speaker breakup/compression when pushed.
        x = x * (1.0f - spec.breakup) + std::tanh(x * breakupK) / breakupK * spec.breakup * 1.6f;
        x = c.scoop.process(x, scoopC);
        x = c.pres.process(x, presC);
        c.brightLp += brightCoeff * (x - c.brightLp);
        float dark = x;
        for (int s = 0; s < 3; ++s) {
          c.lp[s] += lpCoeff * (dark - c.lp[s]);
          dark = c.lp[s];
        }
        buffer.setSample(ch, i, (dark * (1.0f - brightBlend) + c.brightLp * brightBlend) * lvl);
      }
    }
  }

private:
  void processExternalIr(juce::AudioBuffer<float>& buffer, int numChannels, int numSamples) {
    // Mono input into a stereo-prepared convolver: duplicate to a scratch
    // stereo view via the second channel pointer trick is unsafe, so mono
    // runs through a small stack copy in chunks.
    const float micAmt = mic.next(
        1.0f - std::pow(1.0f - paramCoeff, static_cast<float>(juce::jmax(1, numSamples))));
    const float lvl = level.next(paramCoeff) * 1.25f;
    const float lpCoeff = 1.0f - std::exp(-juce::MathConstants<float>::twoPi * 2500.0f /
                                          static_cast<float>(sampleRate));
    for (int start = 0; start < numSamples; start += maxBlock) {
      const int chunk = juce::jmin(maxBlock, numSamples - start);
      if (numChannels >= 2) {
        juce::dsp::AudioBlock<float> block(buffer.getArrayOfWritePointers(), 2,
                                           static_cast<size_t>(start),
                                           static_cast<size_t>(chunk));
        convolver->process(juce::dsp::ProcessContextReplacing<float>(block));
      } else {
        // Mono: run the single channel (convolver prepared for 2 channels
        // accepts a 1-channel block; JUCE maps it through channel 0).
        juce::dsp::AudioBlock<float> block(buffer.getArrayOfWritePointers(), 1,
                                           static_cast<size_t>(start),
                                           static_cast<size_t>(chunk));
        convolver->process(juce::dsp::ProcessContextReplacing<float>(block));
      }
    }
    // Mic = presence blend after the IR; Level as on the built-in voices.
    for (int i = 0; i < numSamples; ++i) {
      for (int ch = 0; ch < numChannels; ++ch) {
        auto& c = channels[static_cast<size_t>(ch)];
        const float x = buffer.getSample(ch, i);
        c.irLp += lpCoeff * (x - c.irLp);
        // Unity at low frequencies for every Mic position; Mic only
        // trades top-end presence (1.0 = the IR exactly as loaded).
        const float y = c.irLp * (1.0f - micAmt) * 0.9f + x * (0.1f + micAmt * 0.9f);
        buffer.setSample(ch, i, y * lvl);
      }
    }
  }

  struct Channel {
    basspre::Biquad hp, bump, body, scoop, pres;
    float lp[3] = {0, 0, 0};
    float brightLp = 0;
    float irLp = 0;
  };
  double sampleRate = 48000.0;
  int maxBlock = 512;
  float paramCoeff = 0.01f;
  int voice = kFridge810;
  bool paramsPrimed = false;
  std::array<Channel, kMaxChannels> channels;
  basspre::Smoothed mic{0.4f, 0.4f}, level{0.8f, 0.8f};
  basscabir::IrData externalIr;
  std::unique_ptr<juce::dsp::Convolution> convolver;
};
