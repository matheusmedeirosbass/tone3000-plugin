// Bass pre-stage tests (BassPreStage.h): the phase-1 compressor + drive
// that sit before the NAM/IR chain.
//
//   BassCompTest   a loud steady tone is pulled down toward the ratio
//                  curve, a quiet tone below threshold passes ~unchanged,
//                  mix 0 is dry, and the detector is stereo-linked.
//   BassDriveTest  drive adds harmonics, mix 0 is dry, output stays
//                  bounded at maximum drive, tone darkens.
//   ProcessorTest  both effects default off (fresh chain transparent),
//                  parameters exist with musical defaults and survive a
//                  state round trip.
#include "BassPreStage.h"
#include "Processor.h"
#include "test_helpers.h"

#include <gtest/gtest.h>
#include <juce_audio_basics/juce_audio_basics.h>

#include <cmath>
#include <vector>

namespace {

constexpr int kBlock = 256;

double rmsOf(const std::vector<float>& x, size_t from = 0) {
  double sum = 0.0;
  for (size_t i = from; i < x.size(); ++i)
    sum += static_cast<double>(x[i]) * x[i];
  return std::sqrt(sum / static_cast<double>(x.size() - from));
}

template <typename Fx>
std::vector<float> runMono(const std::vector<float>& in, Fx& fx) {
  juce::AudioBuffer<float> buf(1, kBlock);
  std::vector<float> out;
  out.reserve(in.size());
  for (size_t off = 0; off + kBlock <= in.size(); off += kBlock) {
    buf.copyFrom(0, 0, in.data() + off, kBlock);
    fx.process(buf);
    out.insert(out.end(), buf.getReadPointer(0), buf.getReadPointer(0) + kBlock);
  }
  return out;
}

}  // namespace

TEST(BassCompTest, LoudToneIsCompressedQuietTonePasses) {
  BassCompressor comp;
  comp.prepare(kFs);
  BassCompressor::Params p;
  p.inputDb = 0.0f;  // fixed -18 dB threshold (M87 style)
  p.ratio = 4.0f;
  p.attackUs = 200.0f;
  p.releaseMs = 100.0f;
  p.outputDb = 0.0f;
  comp.setParams(p);

  // -6 dBFS peak tone: 12 dB over threshold at 4:1 -> ~9 dB reduction.
  const auto loud = makeSine(static_cast<int>(kFs), 100.0, 0.5f);
  const auto loudOut = runMono(loud, comp);
  const double reductionDb =
      20.0 * std::log10(rmsOf(loud, loud.size() / 2) / rmsOf(loudOut, loudOut.size() / 2));
  EXPECT_GT(reductionDb, 6.0);
  EXPECT_LT(reductionDb, 12.0);

  // -40 dBFS peak tone: well below threshold, passes essentially unchanged.
  comp.reset();
  const auto quiet = makeSine(static_cast<int>(kFs), 100.0, 0.01f);
  const auto quietOut = runMono(quiet, comp);
  EXPECT_NEAR(rmsOf(quietOut, quietOut.size() / 2) / rmsOf(quiet, quiet.size() / 2), 1.0, 0.05);
}

TEST(BassCompTest, InputDownIsDryAndDetectorIsLinked) {
  // M87 style: INPUT all the way down keeps the signal under the fixed
  // threshold, so it passes at the input gain with no reduction.
  BassCompressor comp;
  comp.prepare(kFs);
  BassCompressor::Params p;
  p.inputDb = -20.0f;
  p.outputDb = 20.0f;  // compensate: net unity, still no compression
  comp.setParams(p);
  const auto in = makeSine(kBlock * 10, 100.0, 0.9f);
  const auto out = runMono(in, comp);
  EXPECT_NEAR(rmsOf(out, out.size() / 2) / rmsOf(in, in.size() / 2), 1.0, 0.03);
  EXPECT_GT(comp.currentGainReductionDb(), -0.5f);

  // Linked: a loud left channel compresses the quiet right one by the
  // same gain, so the L/R balance never shifts.
  BassCompressor linked;
  linked.prepare(kFs);
  p.inputDb = 0.0f;
  p.outputDb = 0.0f;
  linked.setParams(p);
  juce::AudioBuffer<float> buf(2, kBlock);
  const auto loudL = makeSine(kBlock, 100.0, 0.5f);
  const auto quietR = makeSine(kBlock, 100.0, 0.05f);
  double ratio = 0.0;
  for (int b = 0; b < 200; ++b) {
    buf.copyFrom(0, 0, loudL.data(), kBlock);
    buf.copyFrom(1, 0, quietR.data(), kBlock);
    linked.process(buf);
    ratio = buf.getSample(1, kBlock / 2) / quietR[static_cast<size_t>(kBlock / 2)];
  }
  EXPECT_LT(ratio, 0.8);  // right channel pulled down by the left's level
}

TEST(BassDriveTest, AddsHarmonicsStaysBoundedMixZeroIsDry) {
  BassDrive drive;
  drive.prepare(kFs);
  BassDrive::Params p;
  p.gain = 6.0f;
  p.boostDb = 0.0f;
  p.limiter = 4.0f;
  p.mix = 1.0f;
  drive.setParams(p);

  const auto in = makeSine(static_cast<int>(kFs), 100.0, 0.3f);
  const auto out = runMono(in, drive);
  const size_t half = out.size() / 2;
  // 3rd harmonic appears under drive; a clean sine has essentially none.
  const double h3 = goertzelPower(out.data() + half, out.size() - half, 300.0);
  const double fund = goertzelPower(out.data() + half, out.size() - half, 100.0);
  EXPECT_GT(h3 / fund, 0.001);
  float peak = 0.0f;
  for (float v : out)
    peak = std::max(peak, std::abs(v));
  EXPECT_LT(peak, 1.5f);

  BassDrive dry;
  dry.prepare(kFs);
  p.mix = 0.0f;
  dry.setParams(p);
  const auto dryOut = runMono(in, dry);
  for (size_t i = 0; i < dryOut.size(); ++i)
    EXPECT_FLOAT_EQ(dryOut[i], in[i]);
}

TEST(BassDriveTest, BoostPushesAndLimiterTamesPeaks) {
  const auto in = makeSine(static_cast<int>(kFs), 100.0, 0.3f);
  auto runWith = [&](const BassDrive::Params& p) {
    BassDrive drive;
    drive.prepare(kFs);
    drive.setParams(p);
    return runMono(in, drive);
  };
  BassDrive::Params p;
  p.gain = 3.0f;
  p.mix = 1.0f;
  const auto plain = runWith(p);
  p.boostDb = 12.0f;
  const auto boosted = runWith(p);
  const double boostRatio = rmsOf(boosted, boosted.size() / 2) / rmsOf(plain, plain.size() / 2);
  EXPECT_NEAR(boostRatio, std::pow(10.0, 12.0 / 20.0), 0.4);

  // Limiter at full amount pulls a hot signal down before clipping.
  const auto hot = makeSine(static_cast<int>(kFs), 100.0, 0.9f);
  auto runHot = [&](float limiter) {
    BassDrive drive;
    drive.prepare(kFs);
    BassDrive::Params hp;
    hp.gain = 0.0f;
    hp.limiter = limiter;
    hp.mix = 1.0f;
    drive.setParams(hp);
    return runMono(hot, drive);
  };
  EXPECT_LT(rmsOf(runHot(10.0f), static_cast<size_t>(kFs) / 2),
            rmsOf(runHot(0.0f), static_cast<size_t>(kFs) / 2) * 0.8);
}

TEST(BassPreampTest, EqBandsAndAgs) {
  const auto in = makeSine(static_cast<int>(kFs), 40.0, 0.2f);
  auto runWith = [&](const BassPreamp::Params& p, const std::vector<float>& x) {
    BassPreamp pre;
    pre.prepare(kFs);
    pre.setParams(p);
    return runMono(x, pre);
  };
  // Flat preamp at noon gain/master is ~unity.
  BassPreamp::Params flat;
  const auto flatOut = runWith(flat, in);
  EXPECT_NEAR(rmsOf(flatOut, flatOut.size() / 2) / rmsOf(in, in.size() / 2), 1.0, 0.1);

  // +18 dB bass shelf lifts a 40 Hz tone a lot; -18 cuts it.
  BassPreamp::Params boosted = flat;
  boosted.bassDb = 18.0f;
  BassPreamp::Params cut = flat;
  cut.bassDb = -18.0f;
  EXPECT_GT(rmsOf(runWith(boosted, in), static_cast<size_t>(kFs) / 2),
            rmsOf(flatOut, flatOut.size() / 2) * 2.0);
  EXPECT_LT(rmsOf(runWith(cut, in), static_cast<size_t>(kFs) / 2),
            rmsOf(flatOut, flatOut.size() / 2) * 0.6);

  // AGS at noon gain adds substantial boost vs AGS off.
  BassPreamp::Params ags = flat;
  ags.ags = true;
  EXPECT_GT(rmsOf(runWith(ags, in), static_cast<size_t>(kFs) / 2),
            rmsOf(flatOut, flatOut.size() / 2) * 2.0);
}

TEST(BassPreStageProcessorTest, DefaultsOffAndStateRoundTrips) {
  TONE3000Processor proc;
  auto* compOn = proc.parameters.getParameter("bassCompOn");
  auto* driveOn = proc.parameters.getParameter("bassDriveOn");
  ASSERT_NE(compOn, nullptr);
  ASSERT_NE(driveOn, nullptr);
  EXPECT_FLOAT_EQ(compOn->getValue(), 0.0f);
  EXPECT_FLOAT_EQ(driveOn->getValue(), 0.0f);
  auto* preampOn = proc.parameters.getParameter("bassPreampOn");
  auto* ags = proc.parameters.getParameter("bassPreampAgs");
  ASSERT_NE(preampOn, nullptr);
  ASSERT_NE(ags, nullptr);
  EXPECT_FLOAT_EQ(preampOn->getValue(), 0.0f);
  EXPECT_FLOAT_EQ(ags->getValue(), 0.0f);
  auto* boost = proc.parameters.getParameter("bassDriveBoost");
  ASSERT_NE(boost, nullptr);
  EXPECT_NEAR(boost->convertFrom0to1(boost->getValue()), 0.0f, 0.01f);
  auto* threshold = proc.parameters.getParameter("bassCompThreshold");
  ASSERT_NE(threshold, nullptr);
  EXPECT_NEAR(threshold->convertFrom0to1(threshold->getValue()), -18.0f, 0.01f);

  compOn->setValueNotifyingHost(1.0f);
  threshold->setValueNotifyingHost(threshold->convertTo0to1(-24.0f));
  juce::MemoryBlock state;
  proc.getStateInformation(state);

  TONE3000Processor restored;
  restored.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
  EXPECT_FLOAT_EQ(restored.parameters.getParameter("bassCompOn")->getValue(), 1.0f);
  auto* restoredThreshold = restored.parameters.getParameter("bassCompThreshold");
  EXPECT_NEAR(restoredThreshold->convertFrom0to1(restoredThreshold->getValue()), -24.0f, 0.01f);
}
