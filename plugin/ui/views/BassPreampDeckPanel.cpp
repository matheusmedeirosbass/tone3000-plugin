#include "BassPreampDeckPanel.h"

#include "core/Paint.h"
#include "core/Theme.h"

namespace t3k::ui {

namespace {

float bassDefault() { return static_cast<float>(scales::preampEqDb().fromDisplay(0)); }
float midDefault() { return static_cast<float>(scales::preampMidDb().fromDisplay(0)); }
float midFreqDefault() { return static_cast<float>(scales::preampMidFreqHz().fromDisplay(400)); }
float trebleDefault() { return static_cast<float>(scales::preampEqDb().fromDisplay(0)); }
float masterDefault() { return static_cast<float>(scales::driveAmt().fromDisplay(5)); }

constexpr int kPadTop = 14, kPadSide = 16, kPadBottom = 8;
constexpr int kSectionWidth = 64;
constexpr int kSectionGap = 18;

Knob::Options deckKnob(const char* label, const KnobScale& scale, float def, help::Key help,
                       bool bipolar = true) {
  Knob::Options o;
  o.label = label;
  o.size = theme::kKnobSizeSecondary;
  o.thumb = Knob::Thumb::secondary;
  o.scale = &scale;
  o.defaultValue = def;
  o.help = help;
  if (bipolar) o.variant = Knob::Variant::bipolar;
  return o;
}

}  // namespace

BassPreampDeckPanel::BassPreampDeckPanel(Services& services)
    : bass_(services.backend, "bassPreampBass",
            deckKnob("Bass", scales::preampEqDb(), bassDefault(), help::Key::bassPreampBass)),
      mid_(services.backend, "bassPreampMid",
           deckKnob("Mid", scales::preampMidDb(), midDefault(), help::Key::bassPreampMid)),
      midFreq_(services.backend, "bassPreampMidFreq",
               deckKnob("Mid Freq", scales::preampMidFreqHz(), midFreqDefault(),
                        help::Key::bassPreampMidFreq, false)),
      treble_(services.backend, "bassPreampTreble",
              deckKnob("Treble", scales::preampEqDb(), trebleDefault(),
                       help::Key::bassPreampTreble)),
      master_(services.backend, "bassPreampMaster",
              deckKnob("Master", scales::driveAmt(), masterDefault(),
                       help::Key::bassPreampMaster)),
      ags_(services.backend, "bassPreampAgs", "AGS", help::Key::bassPreampAgs) {
  for (auto* k : {&bass_, &mid_, &midFreq_, &treble_, &master_}) addAndMakeVisible(*k);
  addAndMakeVisible(ags_);
  primaryOnly = true;
  dismissOnAnchorPress = true;
  setSize(kWidth, kHeight);
}

void BassPreampDeckPanel::resetDeck(Backend& backend) {
  ParamBinding(backend, "bassPreampBass").set(bassDefault());
  ParamBinding(backend, "bassPreampMid").set(midDefault());
  ParamBinding(backend, "bassPreampMidFreq").set(midFreqDefault());
  ParamBinding(backend, "bassPreampTreble").set(trebleDefault());
  ParamBinding(backend, "bassPreampMaster").set(masterDefault());
  ParamBinding(backend, "bassPreampAgs").set(false);
}

void BassPreampDeckPanel::paint(juce::Graphics& g) {
  const auto box = getLocalBounds().toFloat();
  paint::fill(g, box, theme::kPanelCorner, theme::kPanelBg);
  paint::border(g, box, theme::kPanelCorner, theme::kBorder);
}

void BassPreampDeckPanel::resized() {
  auto content = contentBounds();
  content.removeFromTop(kPadTop);
  content.removeFromBottom(kPadBottom);
  content.reduce(kPadSide, 0);
  const int height = Knob::heightFor(theme::kKnobSizeSecondary);
  int i = 0;
  for (auto* k : {&bass_, &mid_, &midFreq_, &treble_, &master_}) {
    k->setBounds(content.getX() + i * (kSectionWidth + kSectionGap),
                 content.getBottom() - height + Knob::kEditorOverflow, kSectionWidth, height);
    ++i;
  }
  const int agsX = content.getX() + i * (kSectionWidth + kSectionGap);
  ags_.setTopLeftPosition(agsX + (kSectionWidth - ags_.getWidth()) / 2,
                          getLocalBounds().getCentreY() - ags_.getHeight() / 2);
}

}  // namespace t3k::ui
