#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <cmath>

/**
 * Bass pre-stage ("estacao de baixo", phase 1): a compressor and a drive
 * that sit in the input stage, after the noise gate / pitch shift and
 * before the TONE3000 NAM/IR chain, so the amp capture receives an already
 * controlled, optionally saturated bass signal -- the order a bassist
 * would run pedals into an amp.
 *
 * Both effects are header-only, allocation-free in process(), stereo-linked
 * where it matters (the compressor detector reads the louder channel so
 * the image never pumps sideways), and every user parameter is smoothed
 * per sample (~10 ms one-pole) so knob moves and host automation never
 * click or zipper. Bypass is the processor's job: when an effect is off
 * it is simply not called, which keeps a fresh default chain bit-exact
 * (both effects default to off for exactly that reason; their knob
 * defaults are musical the moment they are switched on).
 *
 * Threading, like NoiseGate: prepare()/reset() from prepareToPlay,
 * setParams() and process() from the audio thread.
 */

namespace basspre {

inline float onePoleCoeff(float ms, double sampleRate) {
  if (ms <= 0.0f || sampleRate <= 0.0)
    return 1.0f;
  return 1.0f - std::exp(-1.0f / (0.001f * ms * static_cast<float>(sampleRate)));
}

// Per-sample parameter smoother: glides `current` toward `target`.
struct Smoothed {
  float current = 0.0f;
  float target = 0.0f;
  void snap(float v) { current = target = v; }
  float next(float coeff) {
    current += coeff * (target - current);
    return current;
  }
};

}  // namespace basspre

/**
 * Feed-forward compressor voiced for bass: soft knee (4 dB), a peak
 * detector whose attack/release are the user controls, makeup gain on the
 * wet path only, and a parallel mix (New York compression: crush the wet,
 * blend the dry attack back in). Defaults (threshold -18 dB, 3:1, 20 ms
 * attack so the finger/pick transient survives, 180 ms release, +2 dB
 * makeup, 85% mix) are an "always-on" bass leveller, not a limiter.
 *
 * Phase-3 voicing (Matheus heard it as too weak): the detector runs
 * faster than the knob label (attack x0.45, release x0.85 -- a bass
 * note's body is caught, not just its tail), the ratio curve is firmer
 * than labelled (effective ratio = 1 + (ratio-1)*1.5, so 3:1 behaves
 * like 4:1 and 4:1 like 5.5:1; the detector also reads 1.5 dB hot), the knee tightened 6 -> 4 dB, and a
 * fraction of the gain reduction is handed back as automatic makeup
 * (15% of the GR, capped at +2 dB) on top of the Makeup knob, so
 * digging in squeezes without the level collapsing. Parameter defaults
 * are unchanged; the stronger action is in the voicing, so saved
 * sessions keep their knob values and simply compress with more grip.
 */
class BassCompressor {
public:
  static constexpr int kMaxChannels = 2;
  static constexpr float kKneeDb = 6.0f;

  // Phase 4: M87-style controls (the studio bass compressor Matheus
  // referenced, alternative name on the pedal). INPUT drives the signal
  // against a fixed threshold, OUTPUT is the makeup, RATIO is one of
  // 4/8/12/20:1, ATTACK 20-800 us, RELEASE 50 ms-1.1 s. Transparent,
  // high-headroom character: exact ratios (no phase-3 "firmer than
  // labelled" curve), soft 6 dB knee, no parallel mix (the reference
  // has none; the old Mix parameter stays in the layout for session
  // compatibility but no longer colours the sound).
  struct Params {
    float inputDb = 0.0f;     // -20..+20 dB into the fixed threshold
    float outputDb = 0.0f;    // -20..+20 dB makeup
    float attackUs = 200.0f;  // 20..800 us
    float releaseMs = 200.0f; // 50..1100 ms
    float ratio = 4.0f;       // 4 / 8 / 12 / 20
  };
  static constexpr float kFixedThresholdDb = -18.0f;

  void prepare(double newSampleRate) {
    sampleRate = newSampleRate;
    paramCoeff = basspre::onePoleCoeff(10.0f, sampleRate);
    snapParams();
    paramsPrimed = false;
    reset();
  }

  void reset() { envelope = 0.0f; gainReductionDb = 0.0f; }
  float currentGainReductionDb() const { return gainReductionDb; }

  /** Audio thread, once per block. Values become smoothing targets. */
  void setParams(const Params& p) {
    inputDb.target = juce::jlimit(-20.0f, 20.0f, p.inputDb);
    ratio.target = juce::jmax(1.0f, p.ratio);
    outputDb.target = juce::jlimit(-20.0f, 20.0f, p.outputDb);
    if (p.attackUs != attackUs) {
      attackUs = juce::jlimit(20.0f, 800.0f, p.attackUs);
      attackCoeff = basspre::onePoleCoeff(attackUs * 0.001f, sampleRate);
    }
    if (p.releaseMs != releaseMs) {
      releaseMs = juce::jlimit(50.0f, 1100.0f, p.releaseMs);
      releaseCoeff = basspre::onePoleCoeff(releaseMs, sampleRate);
    }
    if (!paramsPrimed) {  // first set after prepare: land exactly, no glide
      snapParams();
      paramsPrimed = true;
    }
  }

  /** Audio thread. Compresses up to kMaxChannels in place, linked. */
  void process(juce::AudioBuffer<float>& buffer) {
    const int numChannels = juce::jmin(buffer.getNumChannels(), kMaxChannels);
    const int numSamples = buffer.getNumSamples();
    float* data[kMaxChannels] = {nullptr, nullptr};
    for (int ch = 0; ch < numChannels; ++ch)
      data[ch] = buffer.getWritePointer(ch);

    for (int i = 0; i < numSamples; ++i) {
      // Linked peak detector: the louder channel drives both gains.
      const float inGainNow = juce::Decibels::decibelsToGain(inputDb.current);
      float peak = 0.0f;
      for (int ch = 0; ch < numChannels; ++ch)
        peak = juce::jmax(peak, std::abs(data[ch][i]) * inGainNow);
      envelope += (peak > envelope ? attackCoeff : releaseCoeff) * (peak - envelope);

      const float inGain = juce::Decibels::decibelsToGain(inputDb.next(paramCoeff));
      const float thr = kFixedThresholdDb;
      const float rat = juce::jmin(20.0f, ratio.next(paramCoeff));
      const float makeup = juce::Decibels::decibelsToGain(outputDb.next(paramCoeff));

      // Gain computer with a soft knee, in dB.
      const float envDb = juce::Decibels::gainToDecibels(juce::jmax(envelope, 1.0e-6f));
      const float over = envDb - thr;
      float grDb = 0.0f;  // gain reduction, <= 0
      if (over > kKneeDb * 0.5f) {
        grDb = over * (1.0f / rat - 1.0f);
      } else if (over > -kKneeDb * 0.5f) {
        const float t = over + kKneeDb * 0.5f;
        grDb = (1.0f / rat - 1.0f) * t * t / (2.0f * kKneeDb);
      }
      // Publish gain reduction for the pedal's LED row (audio thread
      // writes, UI reads; plain float, torn reads are harmless here).
      gainReductionDb = grDb;
      const float wetGain = juce::Decibels::decibelsToGain(grDb) * makeup;
      for (int ch = 0; ch < numChannels; ++ch)
        data[ch][i] = data[ch][i] * inGain * wetGain;
    }
  }

private:
  void snapParams() {
    inputDb.snap(inputDb.target);
    ratio.snap(ratio.target);
    outputDb.snap(outputDb.target);
    attackCoeff = basspre::onePoleCoeff(attackUs * 0.001f, sampleRate);
    releaseCoeff = basspre::onePoleCoeff(releaseMs, sampleRate);
  }

  double sampleRate = 48000.0;
  float paramCoeff = 0.01f;
  float attackUs = 200.0f, releaseMs = 200.0f;
  float attackCoeff = 0.01f, releaseCoeff = 0.001f;
  float envelope = 0.0f;
  float gainReductionDb = 0.0f;
  bool paramsPrimed = false;

  basspre::Smoothed inputDb{0.0f, 0.0f};
  basspre::Smoothed ratio{4.0f, 4.0f};
  basspre::Smoothed outputDb{0.0f, 0.0f};
};

/**
 * Bass drive in the Schaffer-Vega tradition (the architecture Matheus
 * asked to reference: an optical limiter, an EQ "expander", harmonic
 * clipping and a clean boost, as in the classic bass pedal of that
 * lineage -- the block itself carries no trademark name).
 *
 * Three knobs mirror the pedal, plus our parallel Mix:
 *  - Gain: harmonic clipping voiced for the low-mids. A peaking emphasis
 *    around 350 Hz before the clipper (partially undone after it) makes
 *    the saturation grow where bass punch lives instead of fizzing on
 *    top; the clipper itself is a mildly asymmetric tanh (even harmonics,
 *    amp-like) with first-order ADAA anti-aliasing instead of
 *    oversampling (no latency worth reporting).
 *  - Boost: clean output gain, 0..+31 dB, to push the amp capture that
 *    follows. Defaults to 0 dB: the full boost is there when asked for,
 *    never by surprise.
 *  - Limiter: an optical-style limiter BEFORE the clipping, so peaks are
 *    tamed naturally and the clipper sees a controlled signal. Opto
 *    character comes from the release: program-dependent, slower after
 *    sustained loud playing, faster after isolated peaks, so it breathes
 *    instead of pumping.
 *  - Mix (our extra): parallel dry blend, default 80%. On top of that the
 *    saturated path is high-passed and the clean lows below ~120 Hz are
 *    always summed back in, so the fundamental stays firm at any Gain.
 *
 * Internal order: input -> opto limiter -> split (clean lows / saturated
 * path) -> low-mid emphasis -> Gain clipping -> partial de-emphasis ->
 * + clean lows -> Mix blend with dry -> Boost -> out.
 *
 * Phase-3 voicing (Matheus heard boost, not distortion): the clipper is
 * driven much harder (clip gain exp(knob*0.46), ~10x at noon, ~100x at
 * max, vs ~6x/~40x before), the level compensation after clipping is
 * gentler (clipGain^0.22 instead of sqrt) so turning Gain up no longer
 * makes the fundamental shrink, the asymmetry bias grew (0.15 -> 0.28,
 * more even harmonics), the low-mid emphasis deepened (+4 -> +6 dB,
 * de-emphasis -2 -> -2.5 dB), and the opto limiter's threshold moved up
 * (-14+6a -> -12+7a dB) so at the default amount it catches peaks
 * instead of starving the clipper. A fixed 0.72 wet trim keeps the
 * hotter stage from jumping in level; Boost is untouched clean gain.
 * Measured (110 Hz sine, 0.25 peak, Mix 80%, Limiter 4): THD at Gain
 * 3/5/8 went 3.3/7.7/17.9% -> see FASE3.md for the after numbers.
 */
class BassDrive {
public:
  static constexpr int kMaxChannels = 2;

  struct Params {
    float gain = 3.0f;      // 0..10 knob: clipping amount
    float boostDb = 0.0f;   // 0..+31 dB clean output boost
    float limiter = 4.0f;   // 0..10 knob: opto limiter amount (0 = off)
    float mix = 0.8f;       // 0 = dry, 1 = fully driven
  };

  void prepare(double newSampleRate) {
    sampleRate = newSampleRate;
    paramCoeff = basspre::onePoleCoeff(10.0f, sampleRate);
    hpCoeff = onePoleHz(80.0f);
    lowCoeff = onePoleHz(120.0f);
    // Opto detector: ~3 ms attack; release is program-dependent (see
    // process), between these two time constants.
    limAttackCoeff = basspre::onePoleCoeff(3.0f, sampleRate);
    limReleaseFastCoeff = basspre::onePoleCoeff(80.0f, sampleRate);
    limReleaseSlowCoeff = basspre::onePoleCoeff(600.0f, sampleRate);
    gainAmt.snap(gainAmt.target);
    boostDb.snap(boostDb.target);
    limiterAmt.snap(limiterAmt.target);
    mix.snap(mix.target);
    paramsPrimed = false;
    updateEq();
    reset();
  }

  void reset() {
    for (auto& c : channels)
      c = {};
    limEnvelope = 0.0f;
    limGain = 1.0f;
    limSustain = 0.0f;
  }

  /** Audio thread, once per block. Values become smoothing targets. */
  void setParams(const Params& p) {
    gainAmt.target = juce::jlimit(0.0f, 10.0f, p.gain);
    boostDb.target = juce::jlimit(0.0f, 31.0f, p.boostDb);
    limiterAmt.target = juce::jlimit(0.0f, 10.0f, p.limiter);
    mix.target = juce::jlimit(0.0f, 1.0f, p.mix);
    if (!paramsPrimed) {
      gainAmt.snap(gainAmt.target);
      boostDb.snap(boostDb.target);
      limiterAmt.snap(limiterAmt.target);
      mix.snap(mix.target);
      paramsPrimed = true;
    }
  }

  /** Audio thread. Drives up to kMaxChannels in place. */
  void process(juce::AudioBuffer<float>& buffer) {
    const int numChannels = juce::jmin(buffer.getNumChannels(), kMaxChannels);
    const int numSamples = buffer.getNumSamples();
    float* data[kMaxChannels] = {nullptr, nullptr};
    for (int ch = 0; ch < numChannels; ++ch)
      data[ch] = buffer.getWritePointer(ch);

    for (int i = 0; i < numSamples; ++i) {
      const float gainKnob = gainAmt.next(paramCoeff);
      const float clipGain = std::exp(gainKnob * 0.46f);  // 1x..~100x
      const float boost = juce::Decibels::decibelsToGain(boostDb.next(paramCoeff));
      const float limAmt = limiterAmt.next(paramCoeff) * 0.1f;  // 0..1
      const float wetMix = mix.next(paramCoeff);
      if (std::abs(gainKnob - lastExpanderGain) > 0.05f) {
        lastExpanderGain = gainKnob;
        const float expandDb = gainKnob * 0.55f;  // 0..+5.5 dB shelves
        expLoCoeffs = lowShelfCoeffs(90.0f, expandDb);
        expHiCoeffs = highShelfCoeffs(3800.0f, expandDb * 0.8f);
      }

      // --- Optical limiter (linked detector, before everything) ---
      float peak = 0.0f;
      for (int ch = 0; ch < numChannels; ++ch)
        peak = juce::jmax(peak, std::abs(data[ch][i]));
      // Program-dependent release: sustained level above threshold charges
      // limSustain, which stretches the release toward the slow constant
      // (the opto cell "remembers" loud passages).
      const float threshold = juce::Decibels::decibelsToGain(-12.0f + 7.0f * limAmt);
      limSustain += 0.0005f * ((peak > threshold ? 1.0f : 0.0f) - limSustain);
      const float releaseCoeff =
          limReleaseFastCoeff + limSustain * (limReleaseSlowCoeff - limReleaseFastCoeff);
      limEnvelope += (peak > limEnvelope ? limAttackCoeff : releaseCoeff) * (peak - limEnvelope);
      float targetGain = 1.0f;
      if (limAmt > 0.001f && limEnvelope > threshold) {
        // Soft, deep ratio scaled by the knob: full amount is a limiter,
        // half amount only rounds the peaks.
        const float overDb = juce::Decibels::gainToDecibels(limEnvelope / threshold);
        targetGain = juce::Decibels::decibelsToGain(-overDb * 1.15f * limAmt);
      }
      // The gain itself glides (opto cells never switch), attack a little
      // faster than release.
      limGain += (targetGain < limGain ? limAttackCoeff : releaseCoeff) * (targetGain - limGain);

      for (int ch = 0; ch < numChannels; ++ch) {
        auto& c = channels[static_cast<size_t>(ch)];
        const float dry = data[ch][i];
        const float limited = dry * limGain;

        // Split: clean lows always survive; the saturated path is
        // high-passed so the fundamental never turns to mud.
        c.lowState += lowCoeff * (limited - c.lowState);
        const float cleanLows = c.lowState;
        c.hpState += hpCoeff * (limited - c.hpState);
        float sat = limited - c.hpState;

        // EQ expander (Schaffer-Vega): as Gain rises the lows and highs
        // expand around the clipping -- shelf gains follow the knob, so
        // low Gain is focused and high Gain opens up top and bottom.
        sat = c.expLo.process(sat, expLoCoeffs);
        sat = c.expHi.process(sat, expHiCoeffs);
        // Low-mid emphasis -> asymmetric clipping -> partial de-emphasis.
        // Gentle compensation (clipGain^0.32): the fundamental holds its
        // weight as Gain rises instead of shrinking under the harmonics.
        sat = c.preEq.process(sat, preEqCoeffs);
        sat = adaaTanh(c, sat * clipGain) / std::pow(clipGain, 0.22f);
        sat = c.postEq.process(sat, postEqCoeffs);

        // Output buffer stage: gentle vintage compression (soft ceiling)
        // so the driven path breathes instead of spiking.
        float wetRaw = (sat + cleanLows * 0.9f) * 0.72f;
        const float wet = std::tanh(wetRaw * 1.15f) / 1.15f;
        data[ch][i] = (dry * (1.0f - wetMix) + wet * wetMix) * boost;
      }
    }
  }

private:
  struct Biquad {
    float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    float process(float x, const std::array<float, 5>& c) {
      const float y = c[0] * x + c[1] * x1 + c[2] * x2 - c[3] * y1 - c[4] * y2;
      x2 = x1; x1 = x; y2 = y1; y1 = y;
      return y;
    }
  };
  struct Channel {
    float hpState = 0.0f;
    float lowState = 0.0f;
    float prevDriven = 0.0f;
    float prevLogCosh = 0.0f;
    Biquad preEq, postEq, expLo, expHi;
  };

  float onePoleHz(float hz) const {
    return 1.0f - std::exp(-juce::MathConstants<float>::twoPi * hz /
                           static_cast<float>(sampleRate));
  }

  // RBJ peaking coefficients, normalised (b0,b1,b2,a1,a2).
  std::array<float, 5> peaking(float freq, float q, float gainDb) const {
    const float a = std::pow(10.0f, gainDb / 40.0f);
    const float w = juce::MathConstants<float>::twoPi * freq / static_cast<float>(sampleRate);
    const float alpha = std::sin(w) / (2.0f * q);
    const float cosw = std::cos(w);
    const float a0 = 1.0f + alpha / a;
    return {(1.0f + alpha * a) / a0, -2.0f * cosw / a0, (1.0f - alpha * a) / a0,
            -2.0f * cosw / a0, (1.0f - alpha / a) / a0};
  }

  std::array<float, 5> lowShelfCoeffs(float freq, float gainDb) const {
    const float a = std::pow(10.0f, gainDb / 40.0f);
    const float w = juce::MathConstants<float>::twoPi * freq / static_cast<float>(sampleRate);
    const float alpha = std::sin(w) / (2.0f * 0.7f);
    const float cosw = std::cos(w);
    const float sq = 2.0f * std::sqrt(a) * alpha;
    const float a0 = (a + 1.0f) + (a - 1.0f) * cosw + sq;
    return {a * ((a + 1.0f) - (a - 1.0f) * cosw + sq) / a0,
            2.0f * a * ((a - 1.0f) - (a + 1.0f) * cosw) / a0,
            a * ((a + 1.0f) - (a - 1.0f) * cosw - sq) / a0,
            -2.0f * ((a - 1.0f) + (a + 1.0f) * cosw) / a0,
            ((a + 1.0f) + (a - 1.0f) * cosw - sq) / a0};
  }
  std::array<float, 5> highShelfCoeffs(float freq, float gainDb) const {
    const float a = std::pow(10.0f, gainDb / 40.0f);
    const float w = juce::MathConstants<float>::twoPi * freq / static_cast<float>(sampleRate);
    const float alpha = std::sin(w) / (2.0f * 0.7f);
    const float cosw = std::cos(w);
    const float sq = 2.0f * std::sqrt(a) * alpha;
    const float a0 = (a + 1.0f) - (a - 1.0f) * cosw + sq;
    return {a * ((a + 1.0f) + (a - 1.0f) * cosw + sq) / a0,
            -2.0f * a * ((a - 1.0f) + (a + 1.0f) * cosw) / a0,
            a * ((a + 1.0f) + (a - 1.0f) * cosw - sq) / a0,
            2.0f * ((a - 1.0f) - (a + 1.0f) * cosw) / a0,
            ((a + 1.0f) - (a - 1.0f) * cosw - sq) / a0};
  }
  void updateEq() {
    preEqCoeffs = peaking(350.0f, 0.9f, 6.0f);
    postEqCoeffs = peaking(350.0f, 0.9f, -2.5f);
    lastExpanderGain = -1.0f;  // force expander refresh at new rate
  }

  static float logCosh(float x) {
    const float ax = std::abs(x);
    return ax + std::log1p(std::exp(-2.0f * ax)) - 0.6931471805599453f;
  }

  // Asymmetric tanh via ADAA: tanh(x + bias) - tanh(bias), normalised so
  // full-scale stays ~full-scale. The bias adds even harmonics.
  static float adaaTanh(Channel& c, float x) {
    constexpr float bias = 0.28f;
    const float shifted = x + bias;
    const float lc = logCosh(shifted);
    const float dx = shifted - c.prevDriven;
    float y;
    if (std::abs(dx) < 1.0e-4f)
      y = std::tanh(0.5f * (shifted + c.prevDriven));
    else
      y = (lc - c.prevLogCosh) / dx;
    c.prevDriven = shifted;
    c.prevLogCosh = lc;
    return (y - std::tanh(bias)) * 1.05f;
  }

  double sampleRate = 48000.0;
  float paramCoeff = 0.01f;
  float hpCoeff = 0.01f, lowCoeff = 0.01f;
  float limAttackCoeff = 0.01f, limReleaseFastCoeff = 0.001f, limReleaseSlowCoeff = 0.0001f;
  float limEnvelope = 0.0f, limGain = 1.0f, limSustain = 0.0f;
  std::array<float, 5> preEqCoeffs{1, 0, 0, 0, 0}, postEqCoeffs{1, 0, 0, 0, 0};
  std::array<float, 5> expLoCoeffs{1, 0, 0, 0, 0}, expHiCoeffs{1, 0, 0, 0, 0};
  float lastExpanderGain = -1.0f;
  std::array<Channel, kMaxChannels> channels;
  bool paramsPrimed = false;

  basspre::Smoothed gainAmt{3.0f, 3.0f};
  basspre::Smoothed boostDb{0.0f, 0.0f};
  basspre::Smoothed limiterAmt{4.0f, 4.0f};
  basspre::Smoothed mix{0.8f, 0.8f};
};

/**
 * Bass preamp in the Aguilar OBP-3 tradition (the architecture Matheus
 * asked to reference: a warm 3-band EQ with a semi-parametric mid and an
 * adaptive-gain mode -- the block itself carries no trademark name).
 *
 * Controls mirror the pedal: Gain (input sensitivity, noon = unity),
 * Bass +/-18 dB low shelf at 40 Hz, Mid +/-17 dB peaking with Mid Freq
 * swept 180 Hz..1 kHz, Treble +/-18 dB high shelf at 4 kHz, Master
 * (noon = unity), and AGS (adaptive gain shaping).
 *
 * AGS curve as implemented (interpolating the manual's three zones by
 * Gain position): extra clean boost rises 0 -> +12 dB across the low
 * third of the Gain knob, +12 -> +15 dB through the middle (with a
 * growing touch of soft saturation, the "growl"), and +15 -> +16 dB to
 * maximum (warm saturation). Simultaneously the low end firms up: a
 * high-pass before the EQ sweeps 25 -> 85 Hz and a gentle 40 Hz shelf
 * trim reaches -3 dB at full Gain, so boosted lows stay controlled.
 * AGS defaults off and the preamp defaults off: with AGS on, expect a
 * big level jump into the amp -- that is the pedal's point, but it is
 * never the surprise default.
 *
 * EQ coefficients are recomputed once per block from block-smoothed
 * parameter values; biquad state is continuous, so knob moves and
 * automation do not click or zipper.
 *
 * Phase-3 voicing (Matheus missed the reference's texture/drive): the
 * saturation stage is now an asymmetric tanh (bias 0.4, even harmonics
 * -- the warm "grão") whose drive factor grows with the Gain knob
 * (k = 1.4 + 2.4*gainNorm) instead of a fixed gentle tanh. With AGS on,
 * the saturation blend follows the manual's zones more assertively
 * (0 below ~1/3 Gain = clean glassy boost, then ((gn-0.33)/0.67)^1.15
 * up to 0.82 at max). With AGS off there is still a slight grain at high
 * Gain (blend 0.10*gainNorm^2), because the reference is never 100%
 * clean up there. The stage is small-signal normalised and the blend
 * carries a mild makeup, so the extra harmonics do not come with a
 * bigger level explosion than phase 2 (peak at AGS/Gain 10 is in fact
 * a touch lower); Master still tames the AGS jump as before.
 *
 * Order: Gain (+AGS boost/saturation/low-tightening) -> Bass/Mid/Treble
 * EQ -> Master -> out.
 */
class BassPreamp {
public:
  static constexpr int kMaxChannels = 2;

  struct Params {
    float gain = 5.0f;       // 0..10 knob, 5 = unity
    float bassDb = 0.0f;     // +/-18 dB @ 40 Hz shelf
    float midDb = 0.0f;      // +/-17 dB peaking
    float midFreq = 400.0f;  // 180..1000 Hz
    float trebleDb = 0.0f;   // +/-18 dB @ 4 kHz shelf
    float master = 5.0f;     // 0..10 knob, 5 = unity
    bool ags = false;
  };

  void prepare(double newSampleRate) {
    sampleRate = newSampleRate;
    blockCoeff = basspre::onePoleCoeff(30.0f, sampleRate);  // per-sample base
    snapAll();
    paramsPrimed = false;
    reset();
  }

  void reset() {
    for (auto& c : channels)
      c = {};
  }

  /** Audio thread, once per block. Values become smoothing targets. */
  void setParams(const Params& p) {
    gain.target = juce::jlimit(0.0f, 10.0f, p.gain);
    bassDb.target = juce::jlimit(-18.0f, 18.0f, p.bassDb);
    midDb.target = juce::jlimit(-17.0f, 17.0f, p.midDb);
    midFreq.target = juce::jlimit(180.0f, 1000.0f, p.midFreq);
    trebleDb.target = juce::jlimit(-18.0f, 18.0f, p.trebleDb);
    master.target = juce::jlimit(0.0f, 10.0f, p.master);
    agsOn = p.ags;
    if (!paramsPrimed) {
      snapAll();
      paramsPrimed = true;
    }
  }

  /** Audio thread. Processes up to kMaxChannels in place. */
  void process(juce::AudioBuffer<float>& buffer) {
    const int numChannels = juce::jmin(buffer.getNumChannels(), kMaxChannels);
    const int numSamples = buffer.getNumSamples();

    // Block-rate smoothing: advance each parameter by the equivalent of
    // numSamples one-pole steps, then rebuild coefficients once.
    const float coeff = 1.0f - std::pow(1.0f - blockCoeff, static_cast<float>(numSamples));
    const float gainKnob = gain.next(coeff);
    const float bass = bassDb.next(coeff);
    const float mid = midDb.next(coeff);
    const float midF = midFreq.next(coeff);
    const float treble = trebleDb.next(coeff);
    const float masterKnob = master.next(coeff);

    const float gainNorm = gainKnob * 0.1f;
    float inputDb = (gainKnob - 5.0f) * 2.4f;       // -12..+12 dB, noon unity
    // Clean grain: a whisper of saturation that grows with Gain even
    // with AGS off (phase-3 voicing, see class comment).
    float satAmount = 0.16f * gainNorm * gainNorm;  // phase 4: more grain
    float tightenHz = 0.0f;                          // AGS low firming
    float agsBassTrimDb = 0.0f;
    if (agsOn) {
      float extraDb;
      if (gainNorm < 1.0f / 3.0f)
        extraDb = 12.0f * (gainNorm * 3.0f);
      else if (gainNorm < 0.55f)
        extraDb = 12.0f + 3.0f * ((gainNorm - 1.0f / 3.0f) / (0.55f - 1.0f / 3.0f));
      else
        extraDb = 15.0f + 1.0f * ((gainNorm - 0.55f) / 0.45f);
      inputDb += extraDb;
      // Manual zones: clean boost low, growl mid, warm saturation high.
      const float zone = juce::jlimit(0.0f, 1.0f, (gainNorm - 0.33f) / 0.67f);
      satAmount = juce::jmax(satAmount, std::pow(zone, 1.05f) * 0.90f);
      tightenHz = 25.0f + 60.0f * gainNorm;
      agsBassTrimDb = -3.0f * gainNorm;
    }
    const float satDrive = 1.7f + 3.1f * gainNorm;  // phase 4: hotter texture
    const float inputGain = juce::Decibels::decibelsToGain(inputDb);
    const float masterGain = juce::Decibels::decibelsToGain((masterKnob - 5.0f) * 2.4f);
    const float hpCoeff =
        tightenHz > 0.0f
            ? 1.0f - std::exp(-juce::MathConstants<float>::twoPi * tightenHz /
                              static_cast<float>(sampleRate))
            : 0.0f;

    const auto bassCoeffs = lowShelf(40.0f, 0.7f, bass + agsBassTrimDb);
    const auto midCoeffs = peaking(midF, 0.9f, mid);
    const auto trebleCoeffs = highShelf(4000.0f, 0.7f, treble);

    for (int ch = 0; ch < numChannels; ++ch) {
      auto& c = channels[static_cast<size_t>(ch)];
      float* samples = buffer.getWritePointer(ch);
      for (int i = 0; i < numSamples; ++i) {
        float x = samples[i] * inputGain;
        if (hpCoeff > 0.0f) {
          c.hpState += hpCoeff * (x - c.hpState);
          x -= c.hpState;
        }
        if (satAmount > 0.001f) {
          // Asymmetric tanh, small-signal normalised: even harmonics
          // (warmth) without the fundamental ballooning.
          constexpr float bias = 0.52f;  // phase 4: more even harmonics
          const float norm = satDrive * (1.0f - std::tanh(bias) * std::tanh(bias));
          const float driven = (std::tanh(satDrive * x + bias) - std::tanh(bias)) / norm;
          x = x * (1.0f - satAmount) +
              driven * satAmount * (1.0f + 2.6f * satAmount * satAmount);
        }
        x = c.bass.process(x, bassCoeffs);
        x = c.mid.process(x, midCoeffs);
        x = c.treble.process(x, trebleCoeffs);
        samples[i] = x * masterGain;
      }
    }
  }

private:
  struct Biquad {
    float x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    float process(float x, const std::array<float, 5>& c) {
      const float y = c[0] * x + c[1] * x1 + c[2] * x2 - c[3] * y1 - c[4] * y2;
      x2 = x1; x1 = x; y2 = y1; y1 = y;
      return y;
    }
  };
  struct Channel {
    float hpState = 0.0f;
    Biquad bass, mid, treble;
  };

  // RBJ biquad coefficients, normalised (b0,b1,b2,a1,a2).
  std::array<float, 5> peaking(float freq, float q, float gainDb) const {
    const float a = std::pow(10.0f, gainDb / 40.0f);
    const float w = juce::MathConstants<float>::twoPi * freq / static_cast<float>(sampleRate);
    const float alpha = std::sin(w) / (2.0f * q);
    const float cosw = std::cos(w);
    const float a0 = 1.0f + alpha / a;
    return {(1.0f + alpha * a) / a0, -2.0f * cosw / a0, (1.0f - alpha * a) / a0,
            -2.0f * cosw / a0, (1.0f - alpha / a) / a0};
  }
  std::array<float, 5> lowShelf(float freq, float q, float gainDb) const {
    const float a = std::pow(10.0f, gainDb / 40.0f);
    const float w = juce::MathConstants<float>::twoPi * freq / static_cast<float>(sampleRate);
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
  std::array<float, 5> highShelf(float freq, float q, float gainDb) const {
    const float a = std::pow(10.0f, gainDb / 40.0f);
    const float w = juce::MathConstants<float>::twoPi * freq / static_cast<float>(sampleRate);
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

  void snapAll() {
    gain.snap(gain.target);
    bassDb.snap(bassDb.target);
    midDb.snap(midDb.target);
    midFreq.snap(midFreq.target);
    trebleDb.snap(trebleDb.target);
    master.snap(master.target);
  }

  double sampleRate = 48000.0;
  float blockCoeff = 0.001f;
  bool agsOn = false;
  bool paramsPrimed = false;
  std::array<Channel, kMaxChannels> channels;

  basspre::Smoothed gain{5.0f, 5.0f};
  basspre::Smoothed bassDb{0.0f, 0.0f};
  basspre::Smoothed midDb{0.0f, 0.0f};
  basspre::Smoothed midFreq{400.0f, 400.0f};
  basspre::Smoothed trebleDb{0.0f, 0.0f};
  basspre::Smoothed master{5.0f, 5.0f};
};
