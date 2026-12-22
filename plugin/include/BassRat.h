#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <cmath>

#include "BassPreStage.h"

/**
 * Rat-style distortion (phase 4, alternative name "Roedor" on the pedal):
 * DISTORTION / FILTER / VOLUME like the reference.
 *  - Distortion: op-amp gain up to ~67 dB into hard silicon-diode
 *    clipping to ground (+/-0.6 V knees, modelled as a steep tanh at
 *    that threshold), with the slow op-amp's slew limiting: a low-pass
 *    before the clipper that closes as gain rises, so high gain gets
 *    darker and fuzzier instead of fizzier.
 *  - Mid hump ~1 kHz and lows below ~500 Hz preserved in the voicing.
 *  - Filter: inverted tone -- clockwise CUTS highs, passive low-pass
 *    sweeping ~32 kHz (counter-clockwise) down to ~475 Hz (clockwise),
 *    after the clipping.
 *  - Volume: output level only, no tone change.
 * Bass weight: a discreet clean-lows blend (below ~90 Hz, -6 dB) is
 * summed after the filter so the fundamental survives high Distortion;
 * documented choice -- the reference on bass otherwise eats the bottom.
 * Defaults off / musical.
 */
class BassRat {
public:
  static constexpr int kMaxChannels = 2;
  struct Params {
    float distortion = 0.4f;  // 0..1
    float filter = 0.5f;      // 0..1, clockwise = darker
    float volume = 0.6f;      // 0..1
  };

  void prepare(double newSampleRate) {
    sampleRate = newSampleRate;
    paramCoeff = basspre::onePoleCoeff(10.0f, sampleRate);
    lowCoeff = 1.0f - std::exp(-juce::MathConstants<float>::twoPi * 90.0f / (float)sampleRate);
    for (auto* s : {&distortion, &filter, &volume}) s->snap(s->target);
    paramsPrimed = false;
    reset();
  }
  void reset() {
    for (auto& c : channels) c = {};
  }
  void setParams(const Params& p) {
    distortion.target = juce::jlimit(0.0f, 1.0f, p.distortion);
    filter.target = juce::jlimit(0.0f, 1.0f, p.filter);
    volume.target = juce::jlimit(0.0f, 1.0f, p.volume);
    if (!paramsPrimed) {
      for (auto* s : {&distortion, &filter, &volume}) s->snap(s->target);
      paramsPrimed = true;
    }
  }
  void process(juce::AudioBuffer<float>& buffer) {
    const int numChannels = juce::jmin(buffer.getNumChannels(), kMaxChannels);
    const int numSamples = buffer.getNumSamples();
    for (int i = 0; i < numSamples; ++i) {
      const float dist = distortion.next(paramCoeff);
      const float filt = filter.next(paramCoeff);
      const float vol = volume.next(paramCoeff);
      // Op-amp gain: ~0 dB at min to ~67 dB at max (log knob).
      const float gain = std::pow(10.0f, dist * 67.0f / 20.0f);
      // Slew limiting: pre-clip low-pass closes 12 kHz -> 2.2 kHz.
      const float slewHz = 12000.0f * std::pow(2200.0f / 12000.0f, dist);
      const float slewCoeff =
          1.0f - std::exp(-juce::MathConstants<float>::twoPi * slewHz / (float)sampleRate);
      // Filter: 32 kHz -> 475 Hz log, clockwise darker.
      const float filtHz = 32000.0f * std::pow(475.0f / 32000.0f, filt);
      const float filtCoeff =
          1.0f - std::exp(-juce::MathConstants<float>::twoPi * juce::jmin(filtHz, 18000.0f) /
                          (float)sampleRate);
      const float outGain = vol * vol * 1.2f;
      for (int ch = 0; ch < numChannels; ++ch) {
        auto& c = channels[static_cast<size_t>(ch)];
        const float dry = buffer.getSample(ch, i);
        c.lowState += lowCoeff * (dry - c.lowState);
        // Mid hump ~1 kHz via one-pole split emphasis.
        c.midLp += midCoeff() * (dry - c.midLp);
        float x = dry + (dry - c.midLp) * 0.35f;
        c.slew += slewCoeff * (x - c.slew);
        // Hard diode clipping at +/-0.6 (scaled): steep tanh knee.
        float clipped = 0.6f * std::tanh(c.slew * gain / 0.6f);
        // Two-pole passive filter after clipping.
        c.f1 += filtCoeff * (clipped - c.f1);
        c.f2 += filtCoeff * (c.f1 - c.f2);
        const float wet = c.f2 * 1.4f + c.lowState * 0.5f;  // clean-lows blend
        buffer.setSample(ch, i, wet * outGain);
      }
    }
  }

private:
  float midCoeff() const {
    return 1.0f - std::exp(-juce::MathConstants<float>::twoPi * 1000.0f / (float)sampleRate);
  }
  struct Channel {
    float slew = 0, f1 = 0, f2 = 0, lowState = 0, midLp = 0;
  };
  double sampleRate = 48000.0;
  float paramCoeff = 0.01f, lowCoeff = 0.01f;
  bool paramsPrimed = false;
  std::array<Channel, kMaxChannels> channels;
  basspre::Smoothed distortion{0.4f, 0.4f}, filter{0.5f, 0.5f}, volume{0.6f, 0.6f};
};
