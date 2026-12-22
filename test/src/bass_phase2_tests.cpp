// Worship Station phase-2 DSP tests: divider octaver, microsynth,
// classic head, cabinet voices and board-order encoding/reordering.
#include "BassAmpCab.h"
#include "BassBoardOrder.h"
#include "BassOctSynth.h"
#include "test_helpers.h"

#include <gtest/gtest.h>
#include <juce_audio_basics/juce_audio_basics.h>

#include <cmath>
#include <vector>

namespace {
constexpr int kBlock = 256;

std::vector<float> sine(float freq, float amp, size_t n) {
  std::vector<float> x(n);
  for (size_t i = 0; i < n; ++i)
    x[i] = amp * std::sin(juce::MathConstants<float>::twoPi * freq * (float)i / (float)kFs);
  return x;
}
template <typename Fx>
std::vector<float> runMono(const std::vector<float>& in, Fx& fx) {
  juce::AudioBuffer<float> buf(1, kBlock);
  std::vector<float> out;
  for (size_t off = 0; off + kBlock <= in.size(); off += kBlock) {
    buf.copyFrom(0, 0, in.data() + off, kBlock);
    fx.process(buf);
    out.insert(out.end(), buf.getReadPointer(0), buf.getReadPointer(0) + kBlock);
  }
  return out;
}
// Single-bin DFT magnitude (Goertzel), steady-state tail only.
double binMag(const std::vector<float>& x, double freq) {
  const size_t start = x.size() / 2;
  const double w = 2 * 3.14159265358979323846 * freq / kFs;
  const double coeff = 2 * std::cos(w);
  double s1 = 0, s2 = 0;
  for (size_t i = start; i < x.size(); ++i) {
    const double s = x[i] + coeff * s1 - s2;
    s2 = s1;
    s1 = s;
  }
  return std::sqrt(std::max(0.0, s1 * s1 + s2 * s2 - coeff * s1 * s2)) /
         (double)(x.size() - start) * 2;
}
double rmsTail(const std::vector<float>& x) {
  double sum = 0;
  for (size_t i = x.size() / 2; i < x.size(); ++i)
    sum += (double)x[i] * x[i];
  return std::sqrt(sum / (double)(x.size() - x.size() / 2));
}
}  // namespace

TEST(BassOctaverTest, Oct1AndOct2Divide) {
  const auto in = sine(110.0f, 0.5f, 48000);
  {
    BassOctaver oct;
    oct.prepare(kFs);
    BassOctaver::Params p;
    p.direct = 0; p.oct1 = 1; p.control = 0;
    oct.setParams(p);
    const auto out = runMono(in, oct);
    EXPECT_GT(binMag(out, 55), 0.25);
    EXPECT_LT(binMag(out, 110), binMag(out, 55) * 0.4);
  }
  {
    BassOctaver oct;
    oct.prepare(kFs);
    BassOctaver::Params p;
    p.direct = 0; p.oct1 = 0; p.control = 1;
    oct.setParams(p);
    const auto out = runMono(in, oct);
    EXPECT_GT(binMag(out, 27.5), 0.1);
  }
  {
    BassOctaver oct;
    oct.prepare(kFs);
    BassOctaver::Params p;
    p.direct = 0; p.oct1 = 1; p.control = 1;
    oct.setParams(p);
    const std::vector<float> silence(48000, 0.0f);
    const auto out = runMono(silence, oct);
    EXPECT_LT(rmsTail(out), 1e-4);
  }
}

TEST(BassSynthTest, VoicesAndAttack) {
  const auto in = sine(110.0f, 0.5f, 48000);
  {
    BassMicrosynth synth;
    synth.prepare(kFs);
    BassMicrosynth::Params p;
    p.sub = 0; p.guitar = 0; p.octave = 1; p.square = 0;
    p.attack = 0; p.start = 1; p.stop = 1; p.resonance = 0;
    synth.setParams(p);
    const auto out = runMono(in, synth);
    EXPECT_GT(binMag(out, 220), 0.15);
    EXPECT_LT(binMag(out, 110), binMag(out, 220) * 0.5);
  }
  {
    BassMicrosynth synth;
    synth.prepare(kFs);
    BassMicrosynth::Params p;
    p.sub = 1; p.guitar = 0; p.octave = 0; p.square = 0;
    p.attack = 0; p.start = 1; p.stop = 1; p.resonance = 0;
    synth.setParams(p);
    const auto out = runMono(in, synth);
    EXPECT_GT(binMag(out, 55), 0.25);
  }
  {
    // Attack delay: early energy far below late energy.
    BassMicrosynth synth;
    synth.prepare(kFs);
    BassMicrosynth::Params p;
    p.sub = 0; p.guitar = 1; p.octave = 0; p.square = 0;
    p.attack = 0.7f; p.start = 1; p.stop = 1; p.resonance = 0;
    synth.setParams(p);
    const auto out = runMono(sine(110.0f, 0.5f, 96000), synth);
    double early = 0, late = 0;
    for (size_t i = 0; i < 4800; ++i) early += (double)out[i] * out[i];
    for (size_t i = 48000; i < 72000; ++i) late += (double)out[i] * out[i];
    EXPECT_LT(std::sqrt(early / 4800), std::sqrt(late / 24000) * 0.35);
  }
  {
    // Sweep: filter parked low (start=stop=0) is much darker/quieter on
    // the square voice's harmonics than parked open.
    auto runParked = [&](float pos) {
      BassMicrosynth synth;
      synth.prepare(kFs);
      BassMicrosynth::Params p;
      p.sub = 0; p.guitar = 0; p.octave = 0; p.square = 1;
      p.attack = 0; p.start = pos; p.stop = pos; p.resonance = 0.4f;
      synth.setParams(p);
      return runMono(in, synth);
    };
    EXPECT_GT(binMag(runParked(1.0f), 550), binMag(runParked(0.0f), 550) * 2.0);
  }
}

TEST(BassHeadTest, UltraSwitchesAndSaturation) {
  auto runHead = [&](BassHead::Params p, float freq) {
    BassHead head;
    head.prepare(kFs);
    head.setParams(p);
    return runMono(sine(freq, 0.12f, 48000), head);
  };
  BassHead::Params base;
  BassHead::Params ultraLo = base;
  ultraLo.ultraLo = true;
  // Ultra Lo scoops 500 Hz hard.
  EXPECT_LT(binMag(runHead(ultraLo, 500), 500), binMag(runHead(base, 500), 500) * 0.55);
  BassHead::Params ultraHi = base;
  ultraHi.ultraHi = true;
  EXPECT_GT(binMag(runHead(ultraHi, 12000), 12000), binMag(runHead(base, 12000), 12000) * 1.8);
  // More gain = more harmonics.
  BassHead::Params hot = base;
  hot.gain = 10; hot.master = 10;
  const auto clean = runHead(base, 110);
  const auto driven = runHead(hot, 110);
  EXPECT_GT(binMag(driven, 330) / binMag(driven, 110),
            binMag(clean, 330) / binMag(clean, 110) * 2.0);
  // Pad drops level ~15 dB.
  BassHead::Params padded = base;
  padded.pad = true;
  EXPECT_LT(rmsTail(runHead(padded, 110)), rmsTail(clean) * 0.35);
}

TEST(BassCabinetTest, VoicesRollOffTop) {
  auto runCab = [&](int voice, float freq) {
    BassCabinet cab;
    cab.prepare(kFs);
    BassCabinet::Params p;
    p.voice = voice; p.mic = 0; p.level = 0.8f;
    cab.setParams(p);
    return runMono(sine(freq, 0.4f, 48000), cab);
  };
  // 8x10 at 8 kHz is far below DI at 8 kHz; lows survive.
  EXPECT_LT(binMag(runCab(BassCabinet::kFridge810, 8000), 8000),
            binMag(runCab(BassCabinet::kDi, 8000), 8000) * 0.25);
  EXPECT_GT(binMag(runCab(BassCabinet::kFridge810, 80), 80), 0.2);
  // 1x15 darker than 4x10 up top.
  EXPECT_LT(binMag(runCab(BassCabinet::kCab115, 6000), 6000),
            binMag(runCab(BassCabinet::kCab410, 6000), 6000));
}

TEST(BassBoardOrderTest, EncodeDecodeAndReorderMatters) {
  for (int i = 0; i < bassboard::kPermutations; ++i)
    EXPECT_EQ(bassboard::encode(bassboard::decode(i)), i);
  const auto def = bassboard::decode(0);
  EXPECT_EQ(def[0], bassboard::kComp);
  EXPECT_EQ(def[4], bassboard::kPreamp);

  // Drive before octaver vs octaver before drive: different spectra.
  const auto in = sine(110.0f, 0.4f, 48000);
  auto chain = [&](bool driveFirst) {
    BassOctaver oct;
    oct.prepare(kFs);
    BassOctaver::Params op;
    op.direct = 0; op.oct1 = 1; op.control = 0;
    oct.setParams(op);
    BassDrive drive;
    drive.prepare(kFs);
    BassDrive::Params dp;
    dp.gain = 8; dp.boostDb = 0; dp.limiter = 0; dp.mix = 1;
    drive.setParams(dp);
    auto stage1 = driveFirst ? runMono(in, drive) : runMono(in, oct);
    // Fresh instances for stage 2 state cleanliness is not required for
    // the spectral comparison; reuse the same objects in order.
    return driveFirst ? runMono(stage1, oct) : runMono(stage1, drive);
  };
  const auto a = chain(true);
  const auto b = chain(false);
  EXPECT_GT(std::abs(binMag(a, 165) - binMag(b, 165)) +
                std::abs(binMag(a, 55) - binMag(b, 55)),
            0.03);
}
