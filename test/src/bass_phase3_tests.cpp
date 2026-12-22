// Worship Station phase-3 voicing tests: Matheus's listening feedback
// (preamp texture + Mid Freq, synth weight, drive distortion, compressor
// grip, cabinet character/pressure) and the external cabinet IR
// (convolution, validation, embedded persistence). Measured numbers and
// before/after tables live in FASE3.md.
#include "BassAmpCab.h"
#include "BassCabIr.h"
#include "BassOctSynth.h"
#include "BassPreStage.h"
#include "Processor.h"
#include "test_helpers.h"

#include <gtest/gtest.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <vector>

namespace {
constexpr int kBlock = 128;  // divides 48000: integer-cycle DFT tails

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
double gainDbAt(int voice, float mic, float freq) {
  BassCabinet cab;
  cab.prepare(kFs);
  BassCabinet::Params p;
  p.voice = voice;
  p.mic = mic;
  p.level = 0.8f;
  cab.setParams(p);
  return 20.0 * std::log10(binMag(runMono(sine(freq, 0.25f), cab), freq) / 0.25);
}
}  // namespace

TEST(BassPhase3DriveTest, GainActuallyDistorts) {
  auto runGain = [](float gain) {
    BassDrive drive;
    drive.prepare(kFs);
    BassDrive::Params p;
    p.gain = gain;
    p.boostDb = 0;
    p.limiter = 4;
    p.mix = 0.8f;
    drive.setParams(p);
    return runMono(sine(110, 0.25f), drive);
  };
  // Phase 2 measured 3.3/7.7/17.9% THD at Gain 3/5/8; phase 3 must be
  // clearly distorted by noon and strong (not fuzz) up top.
  EXPECT_GT(thd(runGain(3), 110), 0.05);
  EXPECT_GT(thd(runGain(5), 110), 0.11);
  EXPECT_GT(thd(runGain(8), 110), 0.20);
  EXPECT_LT(thd(runGain(8), 110), 0.40);
  // Fundamental holds its weight as Gain rises (no level collapse).
  EXPECT_GT(binMag(runGain(8), 110), binMag(runGain(5), 110) * 0.75);
  EXPECT_GT(rmsTail(runGain(5)), rmsTail(sine(110, 0.25f)) * 1.2);
}

TEST(BassPhase3PreampTest, AgsTextureAndCleanGrain) {
  auto runPre = [](float gain, bool ags) {
    BassPreamp pre;
    pre.prepare(kFs);
    BassPreamp::Params p;
    p.gain = gain;
    p.ags = ags;
    pre.setParams(p);
    return runMono(sine(110, 0.25f), pre);
  };
  // Clean: near-clean at noon, audible grain at high Gain (phase 2: 0%).
  EXPECT_LT(thd(runPre(5, false), 110), 0.01);
  EXPECT_GT(thd(runPre(8, false), 110), 0.005);
  EXPECT_GT(thd(runPre(10, false), 110), 0.008);
  // AGS zones: clean glassy low, growl mid, warm saturation high, with
  // even harmonics present (H2) and no fundamental collapse at max.
  EXPECT_LT(thd(runPre(3.5f, true), 110), 0.01);
  EXPECT_GT(thd(runPre(5, true), 110), 0.015);
  EXPECT_GT(thd(runPre(6.5f, true), 110), 0.04);
  EXPECT_GT(thd(runPre(8, true), 110), 0.07);
  EXPECT_GT(binMag(runPre(6.5f, true), 220), 0.008);  // H2 warmth
  EXPECT_GT(binMag(runPre(10, true), 110), binMag(runPre(8, true), 110) * 0.8);
  // Mid Freq sweep actually moves the mid band (the knob Matheus missed).
  auto runMid = [](float midFreq) {
    BassPreamp pre;
    pre.prepare(kFs);
    BassPreamp::Params p;
    p.midDb = 12;
    p.midFreq = midFreq;
    pre.setParams(p);
    return runMono(sine(250, 0.25f), pre);
  };
  EXPECT_GT(binMag(runMid(250), 250), binMag(runMid(1000), 250) * 1.5);
}

TEST(BassPhase3SynthTest, WeightAndSquareDrive) {
  const auto in = sine(110, 0.25f);
  {
    BassMicrosynth synth;
    synth.prepare(kFs);
    BassMicrosynth::Params p;  // defaults
    synth.setParams(p);
    const auto out = runMono(sine(110, 0.25f, 96000), synth);
    // Phase 2 default RMS was 0.152; phase 3 carries real weight.
    EXPECT_GT(rmsTail(out), 0.18);
    EXPECT_GT(binMag(out, 55), 0.06);  // sub present under the note
    float peak = 0;
    for (float v : out)
      peak = std::max(peak, std::abs(v));
    EXPECT_LT(peak, 0.8f);
  }
  {
    BassMicrosynth synth;
    synth.prepare(kFs);
    BassMicrosynth::Params p;
    p.sub = 1; p.guitar = 0; p.octave = 0; p.square = 0;
    p.attack = 0; p.start = 1; p.stop = 1; p.resonance = 0;
    synth.setParams(p);
    EXPECT_GT(binMag(runMono(in, synth), 55), 0.38);  // was 0.37, now solid
  }
  {
    BassMicrosynth synth;
    synth.prepare(kFs);
    BassMicrosynth::Params p;
    p.sub = 0; p.guitar = 0; p.octave = 0; p.square = 1;
    p.attack = 0; p.start = 1; p.stop = 1; p.resonance = 0.5f;
    synth.setParams(p);
    const auto out = runMono(in, synth);
    EXPECT_GT(thd(out, 110), 0.35);          // dense square harmonics
    EXPECT_GT(binMag(out, 110), 0.45);       // was 0.33: third-stage level
    EXPECT_GT(binMag(out, 550), 0.07);       // H5 density
  }
}

TEST(BassPhase3CompTest, StrongerGripAtDefaults) {
  auto runDefault = [](const std::vector<float>& in) {
    BassCompressor comp;
    comp.prepare(kFs);
    BassCompressor::Params p;  // defaults
    comp.setParams(p);
    return runMono(in, comp);
  };
  // Steady tones: phase 2 pulled -0.97 dB (0.25 peak) / -4.17 dB (0.5);
  // phase 3 must squeeze clearly more at the same knob defaults.
  const auto soft = sine(110, 0.25f);
  EXPECT_LT(20 * std::log10(rmsTail(runDefault(soft)) / rmsTail(soft)), -1.4);
  const auto hot = sine(110, 0.5f);
  EXPECT_LT(20 * std::log10(rmsTail(runDefault(hot)) / rmsTail(hot)), -4.4);
  // Dynamics: loud bursts land lower than phase 2 (0.240 RMS), quiet
  // notes are not buried.
  std::vector<float> dyn;
  for (int seg = 0; seg < 8; ++seg) {
    const auto s = sine(82.4f, seg % 2 == 0 ? 0.15f : 0.6f, 12000);
    dyn.insert(dyn.end(), s.begin(), s.end());
  }
  const auto dynOut = runDefault(dyn);
  auto segRms = [](const std::vector<float>& x, int seg) {
    double sum = 0;
    for (size_t i = seg * 12000 + 6000; i < (size_t)(seg + 1) * 12000 && i < x.size(); ++i)
      sum += (double)x[i] * x[i];
    return std::sqrt(sum / 6000);
  };
  EXPECT_LT(segRms(dynOut, 1), 0.235);
  EXPECT_GT(segRms(dynOut, 0), 0.085);  // phase 4: M87 defaults
}

TEST(BassPhase3CabTest, VoicesHaveCharacterAndPressure) {
  // Mic at the 0.4 default, Level 0.8. Phase 2 8x10 was +1.9 dB @100 Hz
  // and -1.0 dB @1 kHz; phase 3 is a wall, and voices differ obviously.
  EXPECT_GT(gainDbAt(BassCabinet::kFridge810, 0.4f, 100), 3.5);
  EXPECT_GT(gainDbAt(BassCabinet::kFridge810, 0.4f, 60), 1.0);
  EXPECT_LT(gainDbAt(BassCabinet::kFridge810, 0.4f, 1000), -2.5);
  EXPECT_LT(gainDbAt(BassCabinet::kFridge810, 0.4f, 4000), -9.0);
  // 4x10 articulated: less low weight than the fridge, far more top.
  EXPECT_LT(gainDbAt(BassCabinet::kCab410, 0.4f, 60),
            gainDbAt(BassCabinet::kFridge810, 0.4f, 60) - 2.0);
  EXPECT_GT(gainDbAt(BassCabinet::kCab410, 0.4f, 4000),
            gainDbAt(BassCabinet::kFridge810, 0.4f, 4000) + 4.0);
  // 1x15 round/deep: deepest 60 Hz, mids back, soft top.
  EXPECT_GT(gainDbAt(BassCabinet::kCab115, 0.4f, 60),
            gainDbAt(BassCabinet::kFridge810, 0.4f, 60) + 1.0);
  EXPECT_LT(gainDbAt(BassCabinet::kCab115, 0.4f, 1000),
            gainDbAt(BassCabinet::kCab410, 0.4f, 1000) - 2.5);
  // DI stays direct.
  EXPECT_NEAR(gainDbAt(BassCabinet::kDi, 0.4f, 100), 0.0, 0.1);
  EXPECT_NEAR(gainDbAt(BassCabinet::kDi, 0.4f, 8000), 0.0, 0.1);
  // Mic sweeps character audibly (dark/fat -> presence/attack).
  EXPECT_GT(gainDbAt(BassCabinet::kFridge810, 1.0f, 4000),
            gainDbAt(BassCabinet::kFridge810, 0.0f, 4000) + 12.0);
  EXPECT_GT(gainDbAt(BassCabinet::kFridge810, 0.0f, 100),
            gainDbAt(BassCabinet::kFridge810, 1.0f, 100) + 1.0);
  // Speaker breakup grows when pushed (phase 2: 0% at any level).
  auto cabThd = [](float amp) {
    BassCabinet cab;
    cab.prepare(kFs);
    BassCabinet::Params p;
    p.voice = BassCabinet::kFridge810;
    cab.setParams(p);
    return thd(runMono(sine(110, amp), cab), 110);
  };
  EXPECT_GT(cabThd(0.8f), cabThd(0.25f) * 1.8);
  EXPECT_GT(cabThd(0.8f), 0.03);
}

namespace {
// Encode a mono float buffer as 16-bit WAV bytes (test fixture builder).
juce::MemoryBlock makeWavBytes(const std::vector<float>& samples, double sr = 48000.0) {
  juce::MemoryBlock bytes;
  auto stream = std::make_unique<juce::MemoryOutputStream>(bytes, false);
  juce::WavAudioFormat wav;
  std::unique_ptr<juce::OutputStream> outStream = std::move(stream);
  std::unique_ptr<juce::AudioFormatWriter> writer(wav.createWriterFor(
      outStream, juce::AudioFormatWriterOptions{}
                     .withSampleRate(sr)
                     .withNumChannels(1)
                     .withBitsPerSample(16)));
  EXPECT_NE(writer, nullptr);
  juce::AudioBuffer<float> buf(1, (int)samples.size());
  buf.copyFrom(0, 0, samples.data(), (int)samples.size());
  writer->writeFromAudioSampleBuffer(buf, 0, (int)samples.size());
  writer.reset();
  return bytes;
}
}  // namespace

TEST(BassPhase3CabIrTest, DeltaAndEchoConvolve) {
  // Delta IR: signal passes intact (energy normalisation keeps it unity;
  // Mic at 1.0 is the most open presence blend, Level 0.8 = unity gain).
  {
    basscabir::IrData ir;
    ir.samples.setSize(1, 64);
    ir.samples.clear();
    ir.samples.setSample(0, 0, 1.0f);
    ir.sampleRate = kFs;
    ir.name = "delta.wav";
    BassCabinet cab;
    cab.prepare(kFs);
    cab.loadExternalIr(ir);
    BassCabinet::Params p;
    p.voice = BassCabinet::kExternalIr;
    p.mic = 1.0f;
    p.level = 0.8f;
    cab.setParams(p);
    const auto in = sine(110, 0.25f);
    const auto out = runMono(in, cab);
    EXPECT_NEAR(binMag(out, 110), 0.25, 0.03);
    EXPECT_EQ(cab.externalIrLatencySamples(), 0);
  }
  // Echo IR: a second tap at 100 ms comes back at the right delay.
  {
    basscabir::IrData ir;
    ir.samples.setSize(1, 8192);
    ir.samples.clear();
    ir.samples.setSample(0, 0, 1.0f);
    ir.samples.setSample(0, 4800, 0.5f);
    ir.sampleRate = kFs;
    ir.name = "eco.wav";
    BassCabinet cab;
    cab.prepare(kFs);
    cab.loadExternalIr(ir);
    BassCabinet::Params p;
    p.voice = BassCabinet::kExternalIr;
    p.mic = 1.0f;
    p.level = 0.8f;
    cab.setParams(p);
    std::vector<float> impulse(24000, 0.0f);
    impulse[0] = 0.8f;
    const auto out = runMono(impulse, cab);
    size_t peakIdx = 0;
    float peak = 0;
    for (size_t i = 100; i < out.size(); ++i)
      if (std::abs(out[i]) > peak) {
        peak = std::abs(out[i]);
        peakIdx = i;
      }
    EXPECT_NEAR((double)peakIdx, 4800.0, 64.0);
    EXPECT_GT(peak, 0.15f);
    EXPECT_GT(std::abs(out[0]), peak);  // direct tap louder than echo
  }
  // No IR loaded: external voice falls back to DI level, never silence.
  {
    BassCabinet cab;
    cab.prepare(kFs);
    BassCabinet::Params p;
    p.voice = BassCabinet::kExternalIr;
    cab.setParams(p);
    EXPECT_NEAR(binMag(runMono(sine(110, 0.25f), cab), 110), 0.25, 0.02);
  }
}

TEST(BassPhase3CabIrTest, InvalidFilesRejectedSafely) {
  basscabir::IrData out;
  out.name = "anterior.wav";
  juce::String error;
  const char garbage[] = "isto nao e um wav de verdade, so texto solto";
  EXPECT_FALSE(basscabir::decode(garbage, sizeof(garbage), "lixo.wav", out, error));
  EXPECT_TRUE(error.isNotEmpty());
  EXPECT_EQ(out.name, "anterior.wav");  // untouched on rejection
  EXPECT_FALSE(basscabir::decode(nullptr, 0, "vazio.wav", out, error));
  // Too long (> 2 s) and silent IRs are rejected too.
  const auto longBytes = makeWavBytes(std::vector<float>(48000 * 3, 0.5f));
  EXPECT_FALSE(
      basscabir::decode(longBytes.getData(), longBytes.getSize(), "longo.wav", out, error));
  const auto silentBytes = makeWavBytes(std::vector<float>(4096, 0.0f));
  EXPECT_FALSE(
      basscabir::decode(silentBytes.getData(), silentBytes.getSize(), "mudo.wav", out, error));
  // A valid short IR decodes.
  std::vector<float> good(2048, 0.0f);
  good[0] = 0.9f;
  good[100] = 0.3f;
  const auto goodBytes = makeWavBytes(good);
  EXPECT_TRUE(basscabir::decode(goodBytes.getData(), goodBytes.getSize(), "boa.wav", out, error));
  EXPECT_EQ(out.name, "boa.wav");
  EXPECT_EQ(out.samples.getNumSamples(), 2048);
}

TEST(BassPhase3CabIrTest, EmbeddedInStateAndPreset) {
  std::vector<float> irSamples(4096, 0.0f);
  irSamples[0] = 0.9f;
  irSamples[2400] = 0.4f;
  const auto bytes = makeWavBytes(irSamples);

  TONE3000Processor proc;
  proc.prepareToPlay(kFs, 512);
  const juce::var loaded = proc.loadCabIrData(bytes, "minha-caixa.wav");
  EXPECT_TRUE(loaded.getProperty("error", "").toString().isEmpty());
  EXPECT_TRUE(proc.hasCabIr());
  EXPECT_EQ(proc.getCabIrName(), "minha-caixa.wav");
  auto* voice = proc.parameters.getParameter("bassCabVoice");
  ASSERT_NE(voice, nullptr);
  EXPECT_NEAR(voice->convertFrom0to1(voice->getValue()),
              (float)BassCabinet::kExternalIr, 0.01f);

  // Invalid load keeps the previous IR.
  const juce::var rejected =
      proc.loadCabIrData(juce::MemoryBlock("lixo", 4), "lixo.wav");
  EXPECT_TRUE(rejected.getProperty("error", "").toString().isNotEmpty());
  EXPECT_EQ(proc.getCabIrName(), "minha-caixa.wav");

  // Session state round trip embeds the IR bytes.
  juce::MemoryBlock state;
  proc.getStateInformation(state);
  TONE3000Processor restored;
  restored.prepareToPlay(kFs, 512);
  restored.setStateInformation(state.getData(), (int)state.getSize());
  EXPECT_TRUE(restored.hasCabIr());
  EXPECT_EQ(restored.getCabIrName(), "minha-caixa.wav");

  // Internal preset round trip embeds it too.
  const auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                       .getChildFile("worship-station-phase3-test");
  dir.deleteRecursively();
  proc.setPresetStoreForTesting(dir);
  const juce::var saved = proc.savePreset("Caixa IR Teste");
  ASSERT_TRUE(saved.getProperty("id", "").toString().isNotEmpty());
  proc.clearCabIr();
  EXPECT_FALSE(proc.hasCabIr());
  ASSERT_TRUE(proc.loadPreset(saved.getProperty("id", "").toString()));
  EXPECT_TRUE(proc.hasCabIr());
  EXPECT_EQ(proc.getCabIrName(), "minha-caixa.wav");
  dir.deleteRecursively();
}
