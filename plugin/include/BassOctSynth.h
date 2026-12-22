#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <cmath>
#include <vector>

#include "BassPreStage.h"

/**
 * Phase-2 additions to the bass station: an analog-style octaver and a
 * bass microsynth, sitting between the compressor and the drive, the
 * order a bassist would run them on a board. Both are header-only,
 * allocation-free in process(), default OFF (processor bypass = not
 * called, fresh chain stays bit-exact), parameters smoothed per sample.
 *
 * Octaver: emulates the classic divider architecture (the 1982 analog
 * reference Matheus asked for, no trademark in the product). No pitch
 * detection: a hysteresis comparator latch follows the low-passed note,
 * flip-flops divide its edges by 2 and by 4, and each divided square
 * chops (multiplies) the audio, low-passed per voice. Monophonic
 * tracking that can glitch on very low notes / chords is part of the
 * character; an envelope gate keeps silence silent.
 *
 * Microsynth: four voices (sub octave from the same divider, dry
 * "guitar", octave-up from full-wave rectification, square fuzz),
 * an attack-delay swell envelope, and a resonant 3-pole low-pass whose
 * cutoff sweeps start -> stop when the note envelope crosses the
 * trigger, at the rate slider's speed (start<stop opens up,
 * start>stop closes down), like the analog reference.
 *
 * Phase-3 voicing (Matheus wanted weight and a heavier drive, usable
 * as a third gain stage): the sub voice is hotter and lightly saturated
 * for solidity, the square voice is a two-stage fuzz (denser harmonics,
 * brighter low-pass), the guitar voice carries a touch of drive, the
 * octave voice is up, the ladder feedback is stronger (audible
 * resonance body) and the output has more authority behind a soft
 * ceiling so the extra weight does not explode the level. The swell
 * curve is slightly faster (pow 0.7) so notes speak sooner.
 */

namespace basspre {

// Shared divider core: hysteresis latch + divide-by-2 / divide-by-4.
struct Divider {
  float lp1 = 0.0f, lp2 = 0.0f;   // detector low-pass states
  float envelope = 0.0f;
  bool latch = false;
  bool div1 = false;  // f/2 square
  bool div2 = false;  // f/4 square

  void reset() { *this = {}; }

  // Feed one mono sample; returns the gate (0..1) for voice levels.
  float tick(float x, float lpCoeff, float envAttack, float envRelease) {
    lp1 += lpCoeff * (x - lp1);
    lp2 += lpCoeff * (lp1 - lp2);
    const float peak = std::abs(lp2);
    envelope += (peak > envelope ? envAttack : envRelease) * (peak - envelope);
    const float hyst = 0.12f * envelope + 0.004f;
    if (!latch && lp2 > hyst) {
      latch = true;
      div1 = !div1;
      if (div1)
        div2 = !div2;
    } else if (latch && lp2 < -hyst) {
      latch = false;
    }
    // Silence gate: fade voices out below ~-40 dB of detector level.
    return juce::jlimit(0.0f, 1.0f, (envelope - 0.006f) / 0.02f);
  }
};

inline float lpCoeffHz(float hz, double sampleRate) {
  return 1.0f - std::exp(-juce::MathConstants<float>::twoPi * hz /
                         static_cast<float>(sampleRate));
}

}  // namespace basspre

class BassOctaver {
public:
  static constexpr int kMaxChannels = 2;
  // Phase 4: OC-3-style modes (the reference Matheus asked for, own name
  // on the pedal). Four knobs: DIRECT LEVEL, OCT1 LEVEL, CONTROL and
  // MODE. CONTROL changes job per mode, like the original:
  //  - POLY: polyphonic octave-down (dual-tap granular, stable on
  //    chords), CONTROL = RANGE: only notes below the range frequency
  //    get the octave, higher notes stay dry.
  //  - OCT2: the analog divider (OC-2 character, phase-2 DSP),
  //    CONTROL = OCT2 level. Default mode: old sessions keep their
  //    exact sound (bassOct2 parameter is the CONTROL value).
  //  - DRIVE: distortion on direct+octave, CONTROL = drive amount,
  //    DIRECT LEVEL becomes the overall volume.
  enum Mode { kPoly = 0, kOct2 = 1, kDrive = 2 };
  struct Params {
    float direct = 0.75f;   // 0..1 dry level (volume in DRIVE mode)
    float oct1 = 0.6f;      // 0..1 one octave below
    float control = 0.25f;  // 0..1 RANGE / OCT2 level / drive amount
    int mode = kOct2;
  };

  void prepare(double newSampleRate) {
    sampleRate = newSampleRate;
    paramCoeff = basspre::onePoleCoeff(10.0f, sampleRate);
    detectCoeff = basspre::lpCoeffHz(420.0f, sampleRate);
    audioLpCoeff = basspre::lpCoeffHz(900.0f, sampleRate);
    oct1Coeff = basspre::lpCoeffHz(280.0f, sampleRate);
    oct2Coeff = basspre::lpCoeffHz(160.0f, sampleRate);
    envAttack = basspre::onePoleCoeff(2.0f, sampleRate);
    envRelease = basspre::onePoleCoeff(120.0f, sampleRate);
    direct.snap(direct.target);
    oct1.snap(oct1.target);
    control.snap(control.target);
    paramsPrimed = false;
    reset();
  }
  void reset() {
    divider.reset();
    for (auto& c : channels) {
      c = {};
      c.ring.assign(kRingSize, 0.0f);
    }
    writePos = 0;
    readPhase = 0.0;
  }
  void setParams(const Params& p) {
    direct.target = juce::jlimit(0.0f, 1.0f, p.direct);
    oct1.target = juce::jlimit(0.0f, 1.0f, p.oct1);
    control.target = juce::jlimit(0.0f, 1.0f, p.control);
    mode = juce::jlimit(0, 2, p.mode);
    if (!paramsPrimed) {
      direct.snap(direct.target);
      oct1.snap(oct1.target);
      control.snap(control.target);
      paramsPrimed = true;
    }
  }
  void process(juce::AudioBuffer<float>& buffer) {
    const int numChannels = juce::jmin(buffer.getNumChannels(), kMaxChannels);
    const int numSamples = buffer.getNumSamples();
    float* data[kMaxChannels] = {nullptr, nullptr};
    for (int ch = 0; ch < numChannels; ++ch)
      data[ch] = buffer.getWritePointer(ch);
    for (int i = 0; i < numSamples; ++i) {
      float mono = 0.0f;
      for (int ch = 0; ch < numChannels; ++ch)
        mono += data[ch][i];
      mono /= static_cast<float>(juce::jmax(1, numChannels));
      const float gate = divider.tick(mono, detectCoeff, envAttack, envRelease);
      const float sign1 = divider.div1 ? 1.0f : -1.0f;
      const float sign2 = divider.div2 ? 1.0f : -1.0f;
      const float d = direct.next(paramCoeff);
      const float o1 = oct1.next(paramCoeff) * gate;
      const float ctl = control.next(paramCoeff);
      // POLY range: 80 Hz..1200 Hz log; octave generated only from the
      // low-passed part below the range, the rest stays dry.
      const float rangeHz = 80.0f * std::pow(15.0f, ctl);
      const float rangeCoeff = basspre::lpCoeffHz(rangeHz, sampleRate);
      for (int ch = 0; ch < numChannels; ++ch) {
        auto& c = channels[static_cast<size_t>(ch)];
        const float dry = data[ch][i];
        c.audioLp += audioLpCoeff * (dry - c.audioLp);
        c.v1a += oct1Coeff * (c.audioLp * sign1 - c.v1a);
        c.v1b += oct1Coeff * (c.v1a - c.v1b);
        c.v2a += oct2Coeff * (c.audioLp * sign2 - c.v2a);
        c.v2b += oct2Coeff * (c.v2a - c.v2b);
        if (mode == kOct2) {
          data[ch][i] = dry * d + c.v1b * o1 * 1.6f + c.v2b * (ctl * gate) * 1.6f;
        } else if (mode == kDrive) {
          // Distortion on direct + octave; CONTROL = amount, DIRECT =
          // overall volume. Octave level still from OCT1 knob.
          const float driveGain = 1.0f + ctl * ctl * 24.0f;
          const float sum = dry + c.v1b * oct1.current * 1.6f;
          const float driven = std::tanh(sum * driveGain) / std::sqrt(driveGain);
          data[ch][i] = driven * d * 1.4f;
        } else {  // POLY
          c.rangeLp += rangeCoeff * (dry - c.rangeLp);
          const float lowPart = c.rangeLp;
          const float highPart = dry - lowPart;
          // Dual-tap granular octave-down on the low part: read the ring
          // at half rate with two crossfading taps (polyphonic-stable,
          // no divider glitch). Grain ~46 ms at 48 kHz.
          c.ring[static_cast<size_t>(writePos)] = lowPart;
          const double grain = kRingSize * 0.5;
          auto tap = [&](double phase) {
            const double pos = writePos - phase * grain;
            const int i0 = ((static_cast<int>(std::floor(pos)) % kRingSize) + kRingSize) % kRingSize;
            const int i1 = (i0 + 1) % kRingSize;
            const float frac = static_cast<float>(pos - std::floor(pos));
            return c.ring[static_cast<size_t>(i0)] * (1.0f - frac) +
                   c.ring[static_cast<size_t>(i1)] * frac;
          };
          const double ph = readPhase;
          // Each tap is windowed by its own age (sin window peaking at
          // mid-grain), normalised so the crossfade keeps level.
          const double ph2 = std::fmod(ph + 0.5, 1.0);
          const float wa = static_cast<float>(std::sin(3.141592653589793 * ph));
          const float wb = static_cast<float>(std::sin(3.141592653589793 * ph2));
          const float polyOct =
              (tap(ph) * wa + tap(ph2) * wb) / juce::jmax(0.2f, wa + wb);
          data[ch][i] = dry * d + highPart * 0.0f + polyOct * oct1.current * 1.8f * gate;
        }
      }
      writePos = (writePos + 1) % kRingSize;
      readPhase += 0.5 / (kRingSize * 0.5);
      if (readPhase >= 1.0)
        readPhase -= 1.0;
    }
  }

private:
  static constexpr int kRingSize = 8192;
  struct Channel {
    float audioLp = 0, v1a = 0, v1b = 0, v2a = 0, v2b = 0, rangeLp = 0;
    std::vector<float> ring = std::vector<float>(kRingSize, 0.0f);
  };
  double sampleRate = 48000.0;
  float paramCoeff = 0.01f, detectCoeff = 0.01f, audioLpCoeff = 0.01f;
  float oct1Coeff = 0.01f, oct2Coeff = 0.01f, envAttack = 0.01f, envRelease = 0.001f;
  int mode = kOct2;
  int writePos = 0;
  double readPhase = 0.0;
  basspre::Divider divider;
  std::array<Channel, kMaxChannels> channels;
  bool paramsPrimed = false;
  basspre::Smoothed direct{0.75f, 0.75f}, oct1{0.6f, 0.6f}, control{0.25f, 0.25f};
};

class BassMicrosynth {
public:
  static constexpr int kMaxChannels = 2;
  struct Params {
    float trigger = 0.5f;    // 0..1 sensitivity (higher = easier)
    float sub = 0.5f;        // voice levels 0..1
    float guitar = 0.7f;
    float octave = 0.3f;
    float square = 0.3f;
    float attack = 0.15f;    // 0..1 -> 0..2 s swell (log-ish)
    float resonance = 0.5f;  // 0..1 filter Q
    float start = 0.35f;     // 0..1 -> 80 Hz..4 kHz log
    float stop = 0.65f;
    float rate = 0.5f;       // 0..1 -> sweep 4 s..0.05 s
  };

  void prepare(double newSampleRate) {
    sampleRate = newSampleRate;
    paramCoeff = basspre::onePoleCoeff(10.0f, sampleRate);
    detectCoeff = basspre::lpCoeffHz(420.0f, sampleRate);
    audioLpCoeff = basspre::lpCoeffHz(900.0f, sampleRate);
    subCoeff = basspre::lpCoeffHz(280.0f, sampleRate);
    envAttack = basspre::onePoleCoeff(2.0f, sampleRate);
    envRelease = basspre::onePoleCoeff(150.0f, sampleRate);
    for (auto* s : {&trigger, &sub, &guitar, &octave, &square, &attack, &resonance, &start,
                    &stop, &rate})
      s->snap(s->target);
    paramsPrimed = false;
    reset();
  }
  void reset() {
    divider.reset();
    for (auto& c : channels)
      c = {};
    envelope = 0.0f;
    attackEnv = 0.0f;
    sweepPhase = 1.0f;  // parked at stop until first trigger
    armed = true;
  }
  void setParams(const Params& p) {
    trigger.target = juce::jlimit(0.0f, 1.0f, p.trigger);
    sub.target = juce::jlimit(0.0f, 1.0f, p.sub);
    guitar.target = juce::jlimit(0.0f, 1.0f, p.guitar);
    octave.target = juce::jlimit(0.0f, 1.0f, p.octave);
    square.target = juce::jlimit(0.0f, 1.0f, p.square);
    attack.target = juce::jlimit(0.0f, 1.0f, p.attack);
    resonance.target = juce::jlimit(0.0f, 1.0f, p.resonance);
    start.target = juce::jlimit(0.0f, 1.0f, p.start);
    stop.target = juce::jlimit(0.0f, 1.0f, p.stop);
    rate.target = juce::jlimit(0.0f, 1.0f, p.rate);
    if (!paramsPrimed) {
      for (auto* s : {&trigger, &sub, &guitar, &octave, &square, &attack, &resonance, &start,
                      &stop, &rate})
        s->snap(s->target);
      paramsPrimed = true;
    }
  }
  void process(juce::AudioBuffer<float>& buffer) {
    const int numChannels = juce::jmin(buffer.getNumChannels(), kMaxChannels);
    const int numSamples = buffer.getNumSamples();
    float* data[kMaxChannels] = {nullptr, nullptr};
    for (int ch = 0; ch < numChannels; ++ch)
      data[ch] = buffer.getWritePointer(ch);

    for (int i = 0; i < numSamples; ++i) {
      float mono = 0.0f;
      for (int ch = 0; ch < numChannels; ++ch)
        mono += data[ch][i];
      mono /= static_cast<float>(juce::jmax(1, numChannels));

      const float trig = trigger.next(paramCoeff);
      const float subLvl = sub.next(paramCoeff);
      const float guiLvl = guitar.next(paramCoeff);
      const float octLvl = octave.next(paramCoeff);
      const float sqLvl = square.next(paramCoeff);
      const float atk = attack.next(paramCoeff);
      const float res = resonance.next(paramCoeff);
      const float startN = start.next(paramCoeff);
      const float stopN = stop.next(paramCoeff);
      const float rateN = rate.next(paramCoeff);

      const float gate = divider.tick(mono, detectCoeff, envAttack, envRelease);
      const float sign1 = divider.div1 ? 1.0f : -1.0f;

      // Note envelope + trigger (re-arms when the note dies down).
      const float peak = std::abs(mono);
      envelope += (peak > envelope ? envAttack : envRelease) * (peak - envelope);
      const float threshold = std::pow(10.0f, (-46.0f + 34.0f * (1.0f - trig)) / 20.0f);
      if (armed && envelope > threshold) {
        armed = false;
        sweepPhase = 0.0f;
        attackEnv = 0.0f;
      } else if (!armed && envelope < threshold * 0.55f) {
        armed = true;
      }

      // Attack-delay swell: ramp to full over the attack time while the
      // note sustains; decay with the note when it ends.
      const float attackSeconds = 0.002f + 2.0f * atk * atk;
      if (!armed)
        attackEnv = juce::jmin(1.0f, attackEnv + 1.0f / (attackSeconds * (float)sampleRate));
      else
        attackEnv += envRelease * (0.0f - attackEnv);
      const float swell = std::pow(attackEnv, 0.7f) * gate;

      // Filter sweep start -> stop.
      const float sweepSeconds = 4.0f * std::pow(0.0125f, rateN);  // 4 s..0.05 s
      sweepPhase = juce::jmin(1.0f, sweepPhase + 1.0f / (sweepSeconds * (float)sampleRate));
      const float cutoffN = startN + (stopN - startN) * sweepPhase;
      const float cutoffHz = 80.0f * std::pow(50.0f, cutoffN);  // 80 Hz..4 kHz
      const float fCoeff = basspre::lpCoeffHz(cutoffHz, sampleRate);
      const float feedback = res * 3.55f;  // 3-pole ladder, tanh-bounded

      for (int ch = 0; ch < numChannels; ++ch) {
        auto& c = channels[static_cast<size_t>(ch)];
        const float dry = data[ch][i];
        c.audioLp += audioLpCoeff * (dry - c.audioLp);
        // Sub voice (divider chopper), lightly saturated so it reads as
        // solid weight rather than a sine hiding under the note.
        c.subA += subCoeff * (c.audioLp * sign1 - c.subA);
        c.subB += subCoeff * (c.subA - c.subB);
        const float subVoice = std::tanh(c.subB * 1.7f) / 1.7f;
        // Octave up: full-wave rectification, DC removed by slow tracker.
        const float rect = std::abs(dry);
        c.dcTrack += basspre::lpCoeffHz(30.0f, sampleRate) * (rect - c.dcTrack);
        c.octLp += basspre::lpCoeffHz(3200.0f, sampleRate) * ((rect - c.dcTrack) - c.octLp);
        // Square fuzz: two tanh stages for a denser, heavier square,
        // level following the note envelope.
        const float sq = std::tanh(std::tanh(dry * 18.0f) * 3.2f) *
                         juce::jmin(1.0f, envelope * 3.5f);
        c.sqLp += basspre::lpCoeffHz(3400.0f, sampleRate) * (sq - c.sqLp);
        // Guitar voice with a touch of drive (third-stage weight).
        const float guiVoice = std::tanh(dry * 2.2f) / 2.2f * 1.18f;

        float mix = subVoice * subLvl * 2.0f * gate + guiVoice * guiLvl +
                    c.octLp * octLvl * 1.7f + c.sqLp * sqLvl * 1.1f;
        mix *= swell;
        // Resonant 3-pole ladder (simplified, tanh-bounded feedback).
        const float fb = std::tanh(feedback * c.ladder[2]);
        c.ladder[0] += fCoeff * (mix - fb - c.ladder[0]);
        c.ladder[1] += fCoeff * (c.ladder[0] - c.ladder[1]);
        c.ladder[2] += fCoeff * (c.ladder[1] - c.ladder[2]);
        // More output authority behind a soft ceiling.
        const float out = c.ladder[2] * 1.35f;
        data[ch][i] = std::tanh(out * 0.9f) / 0.9f;
      }
    }
  }

private:
  struct Channel {
    float audioLp = 0, subA = 0, subB = 0, dcTrack = 0, octLp = 0, sqLp = 0;
    float ladder[3] = {0, 0, 0};
  };
  double sampleRate = 48000.0;
  float paramCoeff = 0.01f, detectCoeff = 0.01f, audioLpCoeff = 0.01f, subCoeff = 0.01f;
  float envAttack = 0.01f, envRelease = 0.001f;
  float envelope = 0.0f, attackEnv = 0.0f, sweepPhase = 1.0f;
  bool armed = true;
  basspre::Divider divider;
  std::array<Channel, kMaxChannels> channels;
  bool paramsPrimed = false;
  basspre::Smoothed trigger{0.5f, 0.5f}, sub{0.5f, 0.5f}, guitar{0.7f, 0.7f},
      octave{0.3f, 0.3f}, square{0.3f, 0.3f}, attack{0.15f, 0.15f},
      resonance{0.5f, 0.5f}, start{0.35f, 0.35f}, stop{0.65f, 0.65f}, rate{0.5f, 0.5f};
};
