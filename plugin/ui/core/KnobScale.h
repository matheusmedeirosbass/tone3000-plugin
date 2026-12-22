// Display scales for knobs (port of knobScale.ts). Every knob's value is
// normalised 0..1 (APVTS / chain params); a KnobScale maps that to real
// units for the drag readout and the double-click text entry, and back
// again when the user types a value.
#pragma once

#include <juce_core/juce_core.h>

#include <cmath>
#include <functional>

#include "Labels.h"

namespace t3k::ui {

struct KnobScale {
  // Normalised -> real units (dB, %, ms, ...).
  std::function<double(double)> toDisplay;
  // Real units -> normalised. Caller clamps to the knob's min/max.
  std::function<double(double)> fromDisplay;
  // Full readout string, units included (e.g. "-3.2 dB").
  std::function<juce::String(double)> format;
  // Text-entry prefill (number only, no unit, which is easier to retype).
  std::function<juce::String(double)> editText;
};

namespace scales {

inline KnobScale make(std::function<double(double)> toDisplay,
                      std::function<double(double)> fromDisplay, juce::String unit, int decimals) {
  KnobScale s;
  s.toDisplay = toDisplay;
  s.fromDisplay = std::move(fromDisplay);
  s.format = [toDisplay, unit, decimals](double n) {
    return labels::toFixed(toDisplay(n), decimals) + (unit.isNotEmpty() ? " " + unit : juce::String());
  };
  s.editText = [toDisplay, decimals](double n) { return labels::toFixed(toDisplay(n), decimals); };
  return s;
}

// Straight-line map from normalised 0..1 to [min..max] display units.
inline KnobScale linear(double min, double max, juce::String unit = {}, int decimals = 1) {
  return make([=](double n) { return min + n * (max - min); },
              [=](double d) { return (d - min) / (max - min); }, std::move(unit), decimals);
}

// 0..1 -> 0..100 %. Default for knobs that don't declare a scale.
inline const KnobScale& percent() {
  static const KnobScale s = make([](double n) { return n * 100; }, [](double d) { return d / 100; },
                                  "%", 0);
  return s;
}

// Main / per-block gain: normalised 0.5 = unity, full range ±24 dB.
inline const KnobScale& gainDb() {
  static const KnobScale s = linear(-24, 24, "dB", 1);
  return s;
}

// Stereo balance trim: 0.5 = centred, ±12 dB per channel at the ends.
inline const KnobScale& balanceDb() {
  static const KnobScale s = linear(-12, 12, "dB", 1);
  return s;
}

// Gate threshold: normalised spans -100..0 dB.
inline const KnobScale& gateDb() {
  static const KnobScale s = linear(-100, 0, "dB", 0);
  return s;
}

// Gate deck. These mirror the APVTS ranges in Processor.cpp (the parameters
// are stored in real units): release is a log map over 5-500 ms so the
// tight end has resolution, hold and range are linear.
inline const KnobScale& gateReleaseMs() {
  static const KnobScale s = make([](double n) { return 5.0 * std::pow(100.0, n); },
                                  [](double d) { return std::log(d / 5.0) / std::log(100.0); },
                                  "ms", 0);
  return s;
}
inline const KnobScale& gateHoldMs() {
  static const KnobScale s = linear(0, 200, "ms", 0);
  return s;
}
// Depth of the closed gate as positive attenuation, so clockwise gates
// harder (80 dB is effectively silence, and the default).
inline const KnobScale& gateRangeDb() {
  static const KnobScale s = linear(20, 80, "dB", 0);
  return s;
}

// Pitch shift: bipolar semitones, centre = 0, ±24. The parameter is
// continuous; with the deck's STEP on the knob detents to whole semitones
// and the readout shows them whole ("+3 st"), with STEP off it sweeps and
// reads to a tenth ("+2.5 st"). The sign is spelled out so "+3 st" and
// "-3 st" can't be confused at a glance.
inline const KnobScale& semitones() {
  static const KnobScale s = [] {
    KnobScale c;
    const auto st = [](double n) { return -24 + n * 48; };
    const auto text = [st](double n) {
      const double v = st(n);
      const double whole = std::round(v);
      const bool isWhole = std::abs(v - whole) < 0.05;
      const juce::String digits = isWhole ? juce::String(static_cast<int>(whole)) : labels::toFixed(v, 1);
      return ((isWhole ? whole : v) > 0 ? "+" : "") + digits;
    };
    c.toDisplay = st;
    c.fromDisplay = [](double d) { return (d + 24) / 48; };
    c.format = [text](double n) { return text(n) + " st"; };
    c.editText = [text](double n) { return text(n).trimCharactersAtStart("+"); };
    return c;
  }();
  return s;
}

// Pitch deck. The tonality limit rides a log map whose top end reads
// "Off" (a pure shift; the processor treats the end value the same way);
// the buffer is the four detents in PitchShift.h (20 / 30 / 40 / 60 ms),
// read out as the buffer size itself. (The latency each reports to the
// host, 11 / 16 / 21 / 31 ms, is the help text's business.)
inline const KnobScale& tonalityHz() {
  static const KnobScale s = [] {
    KnobScale c;
    const auto hz = [](double n) { return 1000.0 * std::pow(20.0, n); };
    c.toDisplay = hz;
    c.fromDisplay = [](double d) { return std::log(d / 1000.0) / std::log(20.0); };
    c.format = [hz](double n) {
      if (n >= 1.0 - 1e-6) return juce::String("Off");
      return labels::toFixed(hz(n) / 1000.0, 1) + " kHz";
    };
    c.editText = [hz](double n) { return juce::String(juce::roundToInt(hz(n))); };
    return c;
  }();
  return s;
}
inline const KnobScale& bufferMs() {
  static const KnobScale s = [] {
    KnobScale c;
    static constexpr int kMs[] = {20, 30, 40, 60};  // static: the lambdas index it without a capture
    const auto index = [](double n) { return juce::jlimit(0, 3, juce::roundToInt(n * 3)); };
    c.toDisplay = [index](double n) { return kMs[index(n)]; };
    // Snaps typed values to the nearest detent.
    c.fromDisplay = [](double d) { return d < 25 ? 0.0 : d < 35 ? 1.0 / 3 : d < 50 ? 2.0 / 3 : 1.0; };
    c.format = [index](double n) { return juce::String(kMs[index(n)]) + " ms"; };
    c.editText = [index](double n) { return juce::String(kMs[index(n)]); };
    return c;
  }();
  return s;
}

// Faceplate tone stack knobs: 0..10, 5 = flat.
inline const KnobScale& tone() {
  static const KnobScale s = linear(0, 10, {}, 1);
  return s;
}

// Bipolar one-sided delay: centre = 0 ms, ends reach ±maxMs. Display shows
// the magnitude plus the delayed side ("15.0 ms R").
inline KnobScale sidedMs(double maxMs) {
  const double span = 2 * maxMs;
  KnobScale s;
  s.toDisplay = [span](double n) { return (n - 0.5) * span; };
  s.fromDisplay = [span](double d) { return 0.5 + d / span; };
  s.format = [span](double n) {
    const double ms = (n - 0.5) * span;
    if (std::abs(ms) < 0.05) return juce::String("0 ms");
    return labels::toFixed(std::abs(ms), 1) + " ms " + (ms < 0 ? "L" : "R");
  };
  s.editText = [span](double n) { return labels::toFixed((n - 0.5) * span, 1); };
  return s;
}

// Offset (bipolar), shared by the mono-mode Spread lag and the stereo-mode
// Align delay: centre = 0 ms, ends reach 24 ms toward L or R.
inline const KnobScale& offsetMs() {
  static const KnobScale s = sidedMs(24);
  return s;
}

// Deck crossover cutoff: log map over 32.5-520 Hz, centre = 130 Hz.
inline const KnobScale& crossoverHz() {
  static const KnobScale s = [] {
    KnobScale c;
    const auto hz = [](double n) { return 32.5 * std::pow(16.0, n); };
    c.toDisplay = hz;
    c.fromDisplay = [](double d) { return std::log(d / 32.5) / std::log(16.0); };
    c.format = [hz](double n) { return juce::String(juce::roundToInt(hz(n))) + " Hz"; };
    c.editText = [hz](double n) { return juce::String(juce::roundToInt(hz(n))); };
    return c;
  }();
  return s;
}

// Chain pan halves. The left knob covers normalised 0..0.5 (hard left ..
// centre), the right 0.5..1 (centre .. hard right). Display is the pan
// amount toward the side, 100 = hard, 0 = centre.
inline const KnobScale& pan(bool left) {
  static const auto make = [](bool l) {
    KnobScale s;
    const auto toDisplay = [l](double n) { return l ? (0.5 - n) * 200 : (n - 0.5) * 200; };
    s.toDisplay = toDisplay;
    s.fromDisplay = [l](double d) { return l ? 0.5 - d / 200 : 0.5 + d / 200; };
    s.format = [toDisplay, l](double n) {
      const int amount = juce::roundToInt(toDisplay(n));
      return amount == 0 ? juce::String("C") : juce::String(amount) + (l ? "L" : "R");
    };
    s.editText = [toDisplay](double n) { return juce::String(juce::roundToInt(toDisplay(n))); };
    return s;
  };
  static const KnobScale leftScale = make(true), rightScale = make(false);
  return left ? leftScale : rightScale;
}

// Bass pre-stage (BassPreStage.h). These mirror the APVTS ranges in
// Processor.cpp (real units): threshold/makeup/level linear, ratio and
// attack/release on log maps like the gate deck's.
inline const KnobScale& compThresholdDb() {
  static const KnobScale s = linear(-48, 0, "dB", 0);
  return s;
}
inline const KnobScale& compRatio() {
  static const KnobScale s = [] {
    KnobScale c;
    const auto r = [](double n) { return std::pow(20.0, n); };
    c.toDisplay = r;
    c.fromDisplay = [](double d) { return std::log(d) / std::log(20.0); };
    c.format = [r](double n) { return labels::toFixed(r(n), 1) + ":1"; };
    c.editText = [r](double n) { return labels::toFixed(r(n), 1); };
    return c;
  }();
  return s;
}
inline const KnobScale& compAttackMs() {
  static const KnobScale s = make([](double n) { return 0.1 * std::pow(1000.0, n); },
                                  [](double d) { return std::log(d / 0.1) / std::log(1000.0); },
                                  "ms", 0);
  return s;
}
inline const KnobScale& compReleaseMs() {
  static const KnobScale s = make([](double n) { return 20.0 * std::pow(50.0, n); },
                                  [](double d) { return std::log(d / 20.0) / std::log(50.0); },
                                  "ms", 0);
  return s;
}
inline const KnobScale& compMakeupDb() {
  static const KnobScale s = linear(0, 24, "dB", 1);
  return s;
}
// Drive amount and tone share the 0..10 knob span.
inline const KnobScale& driveAmt() {
  static const KnobScale s = linear(0, 10, {}, 1);
  return s;
}
inline const KnobScale& driveBoostDb() {
  static const KnobScale s = linear(0, 31, "dB", 1);
  return s;
}
// Preamp EQ: Bass/Treble +/-18 dB, Mid +/-17 dB, Mid Freq 180-1000 Hz log.
inline const KnobScale& preampEqDb() {
  static const KnobScale s = linear(-18, 18, "dB", 1);
  return s;
}
inline const KnobScale& preampMidDb() {
  static const KnobScale s = linear(-17, 17, "dB", 1);
  return s;
}
inline const KnobScale& preampMidFreqHz() {
  static const KnobScale s = make(
      [](double n) { return 180.0 * std::pow(1000.0 / 180.0, n); },
      [](double d) { return std::log(d / 180.0) / std::log(1000.0 / 180.0); }, "Hz", 0);
  return s;
}

// Classic head EQ ranges (BassAmpCab.h / manual): Bass +/-12, Mid +10/-20,
// Treble +15/-20 dB.
inline const KnobScale& headBassDb() {
  static const KnobScale s = linear(-12, 12, "dB", 1);
  return s;
}
inline const KnobScale& headMidDb() {
  static const KnobScale s = linear(-20, 10, "dB", 1);
  return s;
}
inline const KnobScale& headTrebleDb() {
  static const KnobScale s = linear(-20, 15, "dB", 1);
  return s;
}
inline const KnobScale& headMidFreqSteps() {
  // SVT mid selector: 220/450/800/1.6k/3k Hz detents (phase 6 Freq knob).
  static const KnobScale s = [] {
    KnobScale c;
    const auto hz = [](double n) {
      static const double f[5] = {220, 450, 800, 1600, 3000};
      return f[std::min(4, std::max(0, static_cast<int>(std::lround(n * 4))))];
    };
    c.toDisplay = hz;
    c.fromDisplay = [](double d) {
      static const double f[5] = {220, 450, 800, 1600, 3000};
      int best = 0;
      for (int i = 1; i < 5; ++i)
        if (std::abs(d - f[i]) < std::abs(d - f[best])) best = i;
      return best / 4.0;
    };
    c.format = [hz](double n) {
      const double v = hz(n);
      return v >= 1000 ? labels::toFixed(v / 1000, 1) + "k Hz" : labels::toFixed(v, 0) + " Hz";
    };
    c.editText = [hz](double n) { return labels::toFixed(hz(n), 0); };
    return c;
  }();
  return s;
}

// Phase 4: M87-style comp (Input/Output +/-20 dB, Attack 20-800 us log,
// Release 50-1100 ms log, Ratio 4/8/12/20 detents), OC-3 mode detents,
// graphic EQ bands +/-15 dB.
inline const KnobScale& compInOutDb() {
  static const KnobScale s = linear(-20, 20, "dB", 1);
  return s;
}
inline const KnobScale& compAttackUs() {
  static const KnobScale s = make([](double n) { return 20.0 * std::pow(40.0, n); },
                                  [](double d) { return std::log(d / 20.0) / std::log(40.0); },
                                  "us", 0);
  return s;
}
inline const KnobScale& compReleaseMs4() {
  static const KnobScale s = make([](double n) { return 50.0 * std::pow(22.0, n); },
                                  [](double d) { return std::log(d / 50.0) / std::log(22.0); },
                                  "ms", 0);
  return s;
}
inline const KnobScale& compRatioSteps() {
  static const KnobScale s = [] {
    KnobScale c;
    const auto r = [](double n) {
      static const double ratios[4] = {4, 8, 12, 20};
      return ratios[std::min(3, std::max(0, static_cast<int>(std::lround(n * 3))))];
    };
    c.toDisplay = r;
    c.fromDisplay = [](double d) { return d <= 4 ? 0.0 : d <= 8 ? 1.0 / 3 : d <= 12 ? 2.0 / 3 : 1.0; };
    c.format = [r](double n) { return labels::toFixed(r(n), 0) + ":1"; };
    c.editText = [r](double n) { return labels::toFixed(r(n), 0); };
    return c;
  }();
  return s;
}
inline const KnobScale& octModeSteps() {
  static const KnobScale s = [] {
    KnobScale c;
    const auto name = [](double n) {
      static const char* names[3] = {"POLY", "OCT2", "DRIVE"};
      return juce::String(names[std::min(2, std::max(0, static_cast<int>(std::lround(n * 2))))]);
    };
    c.toDisplay = [](double n) { return std::lround(n * 2); };
    c.fromDisplay = [](double d) { return d / 2; };
    c.format = [name](double n) { return name(n); };
    c.editText = [name](double n) { return name(n); };
    return c;
  }();
  return s;
}
inline const KnobScale& eqBandDb() {
  static const KnobScale s = linear(-15, 15, "dB", 1);
  return s;
}

}  // namespace scales
}  // namespace t3k::ui
