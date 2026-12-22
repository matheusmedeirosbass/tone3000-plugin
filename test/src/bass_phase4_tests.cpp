// Worship Station phase-4 tests: capture/shelf UX is UI (compiled, not
// unit-tested here); DSP covered: board order bijection + legacy
// migration, M87-style compressor GR, OC-3 octaver modes, cabinet model
// voices, 8-band graphic EQ, drive/preamp texture, Rat-style fuzz.
// Measured numbers live in FASE4.md.
#include "BassAmpCab.h"
#include "BassBoardOrder.h"
#include "BassGraphicEq.h"
#include "BassOctSynth.h"
#include "BassPreStage.h"
#include "BassRat.h"
#include "test_helpers.h"

#include <gtest/gtest.h>
#include <juce_audio_basics/juce_audio_basics.h>

#include <cmath>
#include <set>
#include <vector>

namespace {
constexpr int kBlock = 128;
std::vector<float> sine(float freq, float amp, size_t n = 48000) {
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
double thd(const std::vector<float>& x, double f0) {
  const double fund = binMag(x, f0);
  double sum = 0;
  for (int h = 2; h <= 8; ++h) {
    const double m = binMag(x, f0 * h);
    sum += m * m;
  }
  return fund > 0 ? std::sqrt(sum) / fund : 0;
}
double rmsTail(const std::vector<float>& x) {
  double sum = 0;
  for (size_t i = x.size() / 2; i < x.size(); ++i)
    sum += (double)x[i] * x[i];
  return std::sqrt(sum / (double)(x.size() - x.size() / 2));
}
}  // namespace

TEST(BassPhase4BoardTest, BijectionAndLegacyIndices) {
  std::set<std::array<int, bassboard::kCount>> seen;
  for (int i = 0; i < bassboard::kPermutations; ++i) {
    const auto order = bassboard::decode(i);
    EXPECT_EQ(bassboard::encode(order), i) << i;
    seen.insert(order);
  }
  EXPECT_EQ((int)seen.size(), bassboard::kPermutations);
  // Phase-2/3 index 0: five original pedals in order, EQ then Rat last.
  const auto legacy = bassboard::decode(0);
  EXPECT_EQ(legacy[0], bassboard::kComp);
  EXPECT_EQ(legacy[4], bassboard::kPreamp);
  EXPECT_EQ(legacy[5], bassboard::kEq);
  EXPECT_EQ(legacy[6], bassboard::kRat);
  // Every legacy index (<120) keeps EQ and Rat last.
  for (int i = 0; i < bassboard::kLegacyPermutations / 6; ++i) {
    const auto o = bassboard::decode(i);
    EXPECT_EQ(o[5], bassboard::kEq);
    EXPECT_EQ(o[6], bassboard::kRat);
  }
}

TEST(BassPhase4CompTest, InputDrivesGainReduction) {
  auto grAt = [](float inputDb, float ratio) {
    BassCompressor c;
    c.prepare(kFs);
    BassCompressor::Params p;
    p.inputDb = inputDb;
    p.ratio = ratio;
    c.setParams(p);
    runMono(sine(110, 0.25f), c);
    return c.currentGainReductionDb();
  };
  EXPECT_NEAR(grAt(-10, 4), 0.0, 0.5);
  EXPECT_LT(grAt(0, 4), -3.0);
  EXPECT_LT(grAt(10, 4), grAt(0, 4) - 4.0);
  EXPECT_LT(grAt(0, 20), grAt(0, 4));  // higher ratio squeezes more
}

TEST(BassPhase4OctTest, ModesAndRange) {
  auto runMode = [](int mode, float control, float freq = 110) {
    BassOctaver o;
    o.prepare(kFs);
    BassOctaver::Params p;
    p.direct = 0;
    p.oct1 = 1;
    p.control = control;
    p.mode = mode;
    o.setParams(p);
    return runMono(sine(freq, 0.25f), o);
  };
  // OCT2 (default/legacy): strong -1 octave, some -2.
  const auto oct2 = runMode(BassOctaver::kOct2, 0.5f);
  EXPECT_GT(binMag(oct2, 55), 0.15);
  EXPECT_GT(binMag(oct2, 27.5), 0.02);
  // POLY: octave energy present (granular, phase-incoherent: RMS check).
  const auto poly = runMode(BassOctaver::kPoly, 0.8f);
  EXPECT_GT(rmsTail(poly), 0.08);
  EXPECT_GT(binMag(poly, 55), binMag(poly, 110));
  // RANGE: 880 Hz note gets far more octave at high range than low.
  const auto low = runMode(BassOctaver::kPoly, 0.0f, 880);
  const auto high = runMode(BassOctaver::kPoly, 1.0f, 880);
  EXPECT_GT(binMag(high, 440), binMag(low, 440) * 3);
  // DRIVE: THD grows with CONTROL.
  auto driveThd = [](float ctl) {
    BassOctaver o;
    o.prepare(kFs);
    BassOctaver::Params p;
    p.direct = 0.8f;
    p.oct1 = 0.6f;
    p.control = ctl;
    p.mode = BassOctaver::kDrive;
    o.setParams(p);
    return thd(runMono(sine(110, 0.25f), o), 110);
  };
  EXPECT_GT(driveThd(1.0f), driveThd(0.0f) + 0.1);
}

TEST(BassPhase4CabTest, ModelVoicesAreDistinct) {
  auto resp = [](int voice, float freq) {
    BassCabinet cab;
    cab.prepare(kFs);
    BassCabinet::Params p;
    p.voice = voice;
    p.mic = 0.4f;
    p.level = 0.8f;
    cab.setParams(p);
    return 20 * std::log10(binMag(runMono(sine(freq, 0.25f), cab), freq) / 0.25);
  };
  // Geladeira 8x10: pressure down low, no tweeter up top.
  EXPECT_GT(resp(BassCabinet::kFridge810, 100), 3.0);
  EXPECT_LT(resp(BassCabinet::kFridge810, 4000), -10.0);
  // DB 4x10: tweeter present.
  EXPECT_GT(resp(BassCabinet::kDb410, 4000), resp(BassCabinet::kFridge810, 4000) + 8.0);
  // Italiana 4x10: articulated mids, leaner lows than the fridge.
  EXPECT_GT(resp(BassCabinet::kItaliana410, 250), resp(BassCabinet::kFridge810, 250));
  EXPECT_LT(resp(BassCabinet::kItaliana410, 60), resp(BassCabinet::kFridge810, 60) - 3.0);
  // 1x15: deepest 60 Hz of the set.
  EXPECT_GT(resp(BassCabinet::kCab115, 60), resp(BassCabinet::kFridge810, 60));
}

TEST(BassPhase4EqTest, BandsAndFlat) {
  const float freqs[8] = {50, 100, 200, 400, 800, 1600, 3200, 6400};
  for (int band = 0; band < 8; ++band) {
    BassGraphicEq eq;
    eq.prepare(kFs);
    BassGraphicEq::Params p;
    p.bandDb[band] = 15.0f;
    eq.setParams(p);
    const double gain =
        20 * std::log10(binMag(runMono(sine(freqs[band], 0.1f), eq), freqs[band]) / 0.1);
    // Inner peaking bands hit +15 dB at centre; shelf ends give half.
    EXPECT_GT(gain, band == 0 || band == 7 ? 6.0 : 13.0) << band;
  }
  BassGraphicEq flat;
  flat.prepare(kFs);
  BassGraphicEq::Params p;
  flat.setParams(p);
  const auto in = sine(110, 0.25f);
  EXPECT_NEAR(rmsTail(runMono(in, flat)) / rmsTail(in), 1.0, 0.01);
}

TEST(BassPhase4RatTest, DistortionFilterVolume) {
  auto runRat = [](float dist, float filter, float vol, float freq = 110) {
    BassRat r;
    r.prepare(kFs);
    BassRat::Params p;
    p.distortion = dist;
    p.filter = filter;
    p.volume = vol;
    r.setParams(p);
    return runMono(sine(freq, 0.25f), r);
  };
  EXPECT_GT(thd(runRat(0.8f, 0.5f, 0.6f), 110), thd(runRat(0.1f, 0.5f, 0.6f), 110) + 0.15);
  // FILTER clockwise = darker (inverted tone, like the original).
  EXPECT_GT(binMag(runRat(0.4f, 0.0f, 0.6f, 4000), 4000),
            binMag(runRat(0.4f, 1.0f, 0.6f, 4000), 4000) * 5);
  // VOLUME changes level, not timbre.
  EXPECT_NEAR(thd(runRat(0.4f, 0.5f, 0.3f), 110), thd(runRat(0.4f, 0.5f, 0.9f), 110), 0.02);
  EXPECT_GT(rmsTail(runRat(0.4f, 0.5f, 0.9f)), rmsTail(runRat(0.4f, 0.5f, 0.3f)) * 3);
  // Bass weight preserved: fundamental stays strong at high distortion.
  EXPECT_GT(binMag(runRat(0.8f, 0.5f, 0.6f), 110), 0.1);
}

TEST(BassPhase4TextureTest, DriveAndPreampThd) {
  auto driveThd = [](float gain) {
    BassDrive d;
    d.prepare(kFs);
    BassDrive::Params p;
    p.gain = gain;
    p.boostDb = 0;
    p.limiter = 4.0f;
    p.mix = 0.8f;
    d.setParams(p);
    return thd(runMono(sine(110, 0.25f), d), 110);
  };
  EXPECT_GT(driveThd(8), 0.15);
  EXPECT_GT(driveThd(8), driveThd(3) * 2);
  auto preThd = [](float gain, bool ags) {
    BassPreamp pre;
    pre.prepare(kFs);
    BassPreamp::Params p;
    p.gain = gain;
    p.master = 5;
    p.ags = ags;
    pre.setParams(p);
    const auto out = runMono(sine(110, 0.25f), pre);
    return std::pair{thd(out, 110), binMag(out, 110)};
  };
  EXPECT_LT(preThd(5, false).first, 0.02);          // clean stays round
  EXPECT_GT(preThd(6.5f, true).first, 0.04);        // AGS growl
  EXPECT_GT(preThd(8, true).second, 0.8);           // lows do not collapse
}
