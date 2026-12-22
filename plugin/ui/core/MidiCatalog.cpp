#include "MidiCatalog.h"

namespace t3k::ui::midi {

const std::vector<MappableTarget>& mappableTargets() {
  using K = TargetKind;
  static const std::vector<MappableTarget> table = [] {
    std::vector<MappableTarget> t = {
        // Virtual actions (native resolves the ids itself): step through the
        // preset list in browser order, wrapping at the ends, for footswitches
        // programmed with CC / note buttons instead of program changes.
        {"presetPrevious", "Previous Preset", "Presets", K::trigger},
        {"presetNext", "Next Preset", "Presets", K::trigger},
        // Virtual: opens / closes the tuner screen.
        {"tuner", "Tuner", "Global", K::toggle},
        {"inputLevel", "Input Gain", "Global", K::continuous},
        {"outputLevel", "Output Level", "Global", K::continuous},
        {"outputBalance", "Output Balance", "Global", K::continuous},
        {"gateEnabled", "Gate Power", "Noise Gate", K::toggle},
        {"gateThreshold", "Gate Threshold", "Noise Gate", K::continuous},
        {"gateRelease", "Gate Release", "Noise Gate", K::continuous},
        {"gateHold", "Gate Hold", "Noise Gate", K::continuous},
        {"gateRange", "Gate Range", "Noise Gate", K::continuous},
        // The window stays out: like the oversampling factor it changes the
        // reported latency, a setting rather than a performance control.
        {"pitchEnabled", "Pitch Power", "Pitch Shift", K::toggle},
        {"pitchSemitones", "Pitch", "Pitch Shift", K::continuous},
        {"pitchStep", "Pitch Step", "Pitch Shift", K::toggle},
        {"pitchTonality", "Pitch Tonality", "Pitch Shift", K::continuous},
        {"pitchMix", "Pitch Mix", "Pitch Shift", K::continuous},
        {"bassCompOn", "Comp Power", "Bass Comp", K::toggle},
        {"bassCompInput", "Comp Input", "Bass Comp", K::continuous},
        {"bassCompOutput", "Comp Output", "Bass Comp", K::continuous},
        {"bassCompAttackUs", "Comp Attack", "Bass Comp", K::continuous},
        {"bassCompReleaseMs", "Comp Release", "Bass Comp", K::continuous},
        {"bassCompRatioIdx", "Comp Ratio", "Bass Comp", K::continuous},
        {"bassDriveOn", "Drive Power", "Bass Drive", K::toggle},
        {"bassDrive", "Drive", "Bass Drive", K::continuous},
        {"bassDriveBoost", "Drive Boost", "Bass Drive", K::continuous},
        {"bassDriveLimiter", "Drive Limiter", "Bass Drive", K::continuous},
        {"bassDriveMix", "Drive Mix", "Bass Drive", K::continuous},
        {"bassPreampOn", "Preamp Power", "Bass Preamp", K::toggle},
        {"bassPreampGain", "Preamp Gain", "Bass Preamp", K::continuous},
        {"bassPreampBass", "Preamp Bass", "Bass Preamp", K::continuous},
        {"bassPreampMid", "Preamp Mid", "Bass Preamp", K::continuous},
        {"bassPreampMidFreq", "Preamp Mid Freq", "Bass Preamp", K::continuous},
        {"bassPreampTreble", "Preamp Treble", "Bass Preamp", K::continuous},
        {"bassPreampMaster", "Preamp Master", "Bass Preamp", K::continuous},
        {"bassPreampAgs", "Preamp AGS", "Bass Preamp", K::toggle},
        {"bassOctOn", "Octaver Power", "Octaver", K::toggle},
        {"bassOctDirect", "Oct Direct", "Octaver", K::continuous},
        {"bassOct1", "Oct 1", "Octaver", K::continuous},
        {"bassOct2", "Oct Control", "Octaver", K::continuous},
        {"bassOctMode", "Oct Mode", "Octaver", K::continuous},
        {"bassEqOn", "EQ Power", "Graphic EQ", K::toggle},
        {"bassRatOn", "Rat Power", "Rat Distortion", K::toggle},
        {"bassRatDistortion", "Rat Distortion", "Rat Distortion", K::continuous},
        {"bassRatFilter", "Rat Filter", "Rat Distortion", K::continuous},
        {"bassRatVolume", "Rat Volume", "Rat Distortion", K::continuous},
        {"bassSynthOn", "Synth Power", "Bass Synth", K::toggle},
        {"bassSynthTrigger", "Synth Trigger", "Bass Synth", K::continuous},
        {"bassSynthSub", "Synth Sub", "Bass Synth", K::continuous},
        {"bassSynthGuitar", "Synth Guitar", "Bass Synth", K::continuous},
        {"bassSynthOctave", "Synth Octave", "Bass Synth", K::continuous},
        {"bassSynthSquare", "Synth Square", "Bass Synth", K::continuous},
        {"bassSynthAttack", "Synth Attack", "Bass Synth", K::continuous},
        {"bassSynthResonance", "Synth Resonance", "Bass Synth", K::continuous},
        {"bassSynthStart", "Synth Start", "Bass Synth", K::continuous},
        {"bassSynthStop", "Synth Stop", "Bass Synth", K::continuous},
        {"bassSynthRate", "Synth Rate", "Bass Synth", K::continuous},
        {"bassHeadGain", "Head Gain", "Classic Head", K::continuous},
        {"bassHeadMaster", "Head Master", "Classic Head", K::continuous},
        {"bassHeadBass", "Head Bass", "Classic Head", K::continuous},
        {"bassHeadMid", "Head Mid", "Classic Head", K::continuous},
        {"bassHeadTreble", "Head Treble", "Classic Head", K::continuous},
        {"bassHeadUltraLo", "Head Ultra Lo", "Classic Head", K::toggle},
        {"bassHeadUltraHi", "Head Ultra Hi", "Classic Head", K::toggle},
        {"bassCabOn", "Cabinet Power", "Cabinet", K::toggle},
        {"bassCabMic", "Cab Mic", "Cabinet", K::continuous},
        {"bassCabLevel", "Cab Level", "Cabinet", K::continuous},
        {"toneEqEnabled", "Tone Stack Power", "Tone Stack", K::toggle},
        {"toneBass", "Bass", "Tone Stack", K::continuous},
        {"toneMid", "Mid", "Tone Stack", K::continuous},
        {"toneTreble", "Treble", "Tone Stack", K::continuous},
        {"spreadEnabled", "Spread Power", "Spread", K::toggle},
        {"spreadOffset", "Spread Offset", "Spread", K::continuous},
        {"spreadWobble", "Spread Wobble", "Spread", K::continuous},
        {"spreadWobbleEnabled", "Spread Wobble Power", "Spread", K::toggle},
        {"spreadCrossover", "Spread Crossover", "Spread", K::continuous},
        {"spreadCrossoverEnabled", "Spread Crossover Power", "Spread", K::toggle},
        {"spreadDiffuseEnabled", "Spread Diffuse Power", "Spread", K::toggle},
        // Virtual target like block powers: stereo on/off is chain state, not
        // an APVTS parameter (the native mapper resolves the id itself).
        {"stereoEnabled", "Stereo Mode", "Stereo", K::toggle},
        {"alignEnabled", "Align Power", "Align", K::toggle},
        {"alignOffset", "Align Offset", "Align", K::continuous},
        {"alignWobble", "Align Wobble", "Align", K::continuous},
        {"alignWobbleEnabled", "Align Wobble Power", "Align", K::toggle},
        {"alignCrossover", "Align Crossover", "Align", K::continuous},
        {"alignCrossoverEnabled", "Align Crossover Power", "Align", K::toggle},
        {"alignDiffuseEnabled", "Align Diffuse Power", "Align", K::toggle},
        {"chainPanLeft", "Pan L", "Stereo", K::continuous},
        {"chainPanRight", "Pan R", "Stereo", K::continuous},
        {"chainSoloLeft", "Solo L", "Stereo", K::toggle},
        {"chainSoloRight", "Solo R", "Stereo", K::toggle},
        {"chainInvertLeft", "Invert L", "Stereo", K::toggle},
        {"chainInvertRight", "Invert R", "Stereo", K::toggle},
    };
    for (int i = 1; i <= kBlockPowerTargets; ++i)
      t.push_back({"block" + juce::String(i) + "Power", "Block " + juce::String(i) + " Power", "Chain", K::toggle});
    for (int i = 1; i <= kBlockPowerTargets; ++i)
      t.push_back({"rightBlock" + juce::String(i) + "Power", "Block " + juce::String(i) + " Power", "Chain R",
                   K::toggle});
    return t;
  }();
  return table;
}

const MappableTarget* targetById(const juce::String& id) {
  for (const auto& t : mappableTargets())
    if (t.id == id) return &t;
  return nullptr;
}

std::optional<BlockPowerTarget> blockPowerTarget(const juce::String& targetId) {
  // ^(right)?[bB]lock(\d+)Power$
  const bool right = targetId.startsWith("right");
  auto rest = right ? targetId.substring(5) : targetId;
  if (!(rest.startsWith("block") || rest.startsWith("Block")) || !rest.endsWith("Power")) return std::nullopt;
  const auto digits = rest.substring(5, rest.length() - 5);
  if (digits.isEmpty() || !digits.containsOnly("0123456789")) return std::nullopt;
  return BlockPowerTarget{digits.getIntValue() - 1, right};
}

juce::String noteName(int note) {
  static const char* const kNames[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  return juce::String(kNames[((note % 12) + 12) % 12]) + juce::String(note / 12 - 1);
}

juce::String sourceLabel(const MidiMapping& mapping) {
  return mapping.source == MidiSource::cc ? "CC " + juce::String(mapping.number)
                                          : "Note " + noteName(mapping.number);
}

juce::String behaviorLabel(const MidiMapping& mapping) {
  const auto* target = targetById(mapping.targetId);
  const auto kind = target != nullptr ? std::optional(target->kind) : std::nullopt;
  if (kind == TargetKind::trigger) return "Trigger";
  if (kind == TargetKind::toggle || mapping.source == MidiSource::note) return "Toggle";
  return "Absolute";
}

}  // namespace t3k::ui::midi
