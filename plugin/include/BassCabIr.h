#pragma once
#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>

/**
 * External cabinet IR loading (phase 3): decode + validate a user .wav
 * impulse response for the Caixa block. The original file bytes are what
 * state/presets embed (see Processor), so a preset carries its IR to
 * another machine; this header turns those bytes into samples.
 *
 * Limits (documented in FASE3.md): file <= 16 MB, duration <= 2 s,
 * 1-2 channels, sample rate 8-192 kHz, at least 16 samples, finite
 * samples, peak above -80 dBFS. Anything else is rejected with a
 * user-facing message and the previous IR/voice stays untouched --
 * a corrupt or absurd file can never break the audio.
 */
namespace basscabir {

inline constexpr size_t kMaxFileBytes = 16 * 1024 * 1024;
inline constexpr double kMaxDurationSeconds = 2.0;
inline constexpr int kMinSamples = 16;

struct IrData {
  juce::AudioBuffer<float> samples;  // 1-2 channels, as decoded
  double sampleRate = 48000.0;
  juce::String name;
  bool isValid() const { return samples.getNumSamples() >= kMinSamples && sampleRate > 0; }
};

// Decode WAV (primary) / AIFF / FLAC bytes via JUCE's basic formats.
// On failure returns false, fills `error` (Portuguese, user-facing) and
// leaves `out` untouched.
inline bool decode(const void* data, size_t size, const juce::String& name, IrData& out,
                   juce::String& error) {
  if (data == nullptr || size == 0) {
    error = "Arquivo de IR vazio.";
    return false;
  }
  if (size > kMaxFileBytes) {
    error = "IR grande demais (limite de 16 MB).";
    return false;
  }
  juce::AudioFormatManager formats;
  formats.registerBasicFormats();
  auto stream = std::make_unique<juce::MemoryInputStream>(data, size, false);
  std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(std::move(stream)));
  if (reader == nullptr) {
    error = "Nao consegui ler esse arquivo como audio (use um .wav de IR).";
    return false;
  }
  const int channels = static_cast<int>(reader->numChannels);
  const double sr = reader->sampleRate;
  const auto length = reader->lengthInSamples;
  if (channels < 1 || channels > 2) {
    error = "IR precisa ser mono ou estereo.";
    return false;
  }
  if (sr < 8000.0 || sr > 192000.0) {
    error = "Taxa de amostragem do IR fora do suportado (8-192 kHz).";
    return false;
  }
  if (length < kMinSamples) {
    error = "IR curto demais.";
    return false;
  }
  if (static_cast<double>(length) / sr > kMaxDurationSeconds) {
    error = "IR longo demais (limite de 2 segundos).";
    return false;
  }
  IrData decoded;
  decoded.samples.setSize(channels, static_cast<int>(length));
  if (!reader->read(decoded.samples.getArrayOfWritePointers(), channels, 0,
                    static_cast<int>(length))) {
    error = "Falha ao decodificar o IR.";
    return false;
  }
  float peak = 0.0f;
  for (int ch = 0; ch < channels; ++ch) {
    const float* s = decoded.samples.getReadPointer(ch);
    for (int i = 0; i < decoded.samples.getNumSamples(); ++i) {
      if (!std::isfinite(s[i])) {
        error = "IR com amostras invalidas.";
        return false;
      }
      peak = juce::jmax(peak, std::abs(s[i]));
    }
  }
  if (peak < 1.0e-4f) {
    error = "IR praticamente silencioso.";
    return false;
  }
  decoded.sampleRate = sr;
  decoded.name = name;
  out = std::move(decoded);
  return true;
}

}  // namespace basscabir
