#include "BassCompDeckPanel.h"

#include "core/Paint.h"
#include "core/Theme.h"

namespace t3k::ui {

namespace {

float ratioDefault() { return static_cast<float>(scales::compRatioSteps().fromDisplay(4)); }
float attackDefault() { return static_cast<float>(scales::compAttackUs().fromDisplay(200)); }
float releaseDefault() { return static_cast<float>(scales::compReleaseMs4().fromDisplay(200)); }
float makeupDefault() { return static_cast<float>(scales::compInOutDb().fromDisplay(0)); }
float mixDefault() { return static_cast<float>(scales::compInOutDb().fromDisplay(0)); }

constexpr int kPadTop = 14, kPadSide = 16, kPadBottom = 8;
constexpr int kSectionWidth = 64;
constexpr int kSectionGap = 18;

Knob::Options deckKnob(const char* label, const KnobScale& scale, float def, help::Key help) {
  Knob::Options o;
  o.label = label;
  o.size = theme::kKnobSizeSecondary;
  o.thumb = Knob::Thumb::secondary;
  o.scale = &scale;
  o.defaultValue = def;
  o.help = help;
  return o;
}

}  // namespace

BassCompDeckPanel::BassCompDeckPanel(Services& services)
    : ratio_(services.backend, "bassCompRatioIdx",
            deckKnob("Ratio", scales::compRatioSteps(), ratioDefault(), help::Key::bassCompRatio)),
      attack_(services.backend, "bassCompAttackUs",
            deckKnob("Attack", scales::compAttackUs(), attackDefault(), help::Key::bassCompAttack)),
      release_(services.backend, "bassCompReleaseMs",
            deckKnob("Release", scales::compReleaseMs4(), releaseDefault(), help::Key::bassCompRelease)),
      makeup_(services.backend, "bassCompOutput",
            deckKnob("Output", scales::compInOutDb(), makeupDefault(), help::Key::bassCompMakeup)),
      mix_(services.backend, "bassCompInput",
            deckKnob("Input", scales::compInOutDb(), mixDefault(), help::Key::bassCompMix)) {
  for (auto* k : {&ratio_, &attack_, &release_, &makeup_, &mix_}) addAndMakeVisible(*k);
  primaryOnly = true;
  dismissOnAnchorPress = true;
  setSize(kWidth, kHeight);
}

void BassCompDeckPanel::resetDeck(Backend& backend) {
  ParamBinding(backend, "bassCompRatioIdx").set(ratioDefault());
  ParamBinding(backend, "bassCompAttackUs").set(attackDefault());
  ParamBinding(backend, "bassCompReleaseMs").set(releaseDefault());
  ParamBinding(backend, "bassCompOutput").set(makeupDefault());
  ParamBinding(backend, "bassCompInput").set(mixDefault());
}

void BassCompDeckPanel::paint(juce::Graphics& g) {
  const auto box = getLocalBounds().toFloat();
  paint::fill(g, box, theme::kPanelCorner, theme::kPanelBg);
  paint::border(g, box, theme::kPanelCorner, theme::kBorder);
}

void BassCompDeckPanel::resized() {
  auto content = contentBounds();
  content.removeFromTop(kPadTop);
  content.removeFromBottom(kPadBottom);
  content.reduce(kPadSide, 0);
  const int height = Knob::heightFor(theme::kKnobSizeSecondary);
  int i = 0;
  for (auto* k : {&ratio_, &attack_, &release_, &makeup_, &mix_}) {
    k->setBounds(content.getX() + i * (kSectionWidth + kSectionGap),
                 content.getBottom() - height + Knob::kEditorOverflow, kSectionWidth, height);
    ++i;
  }
}

}  // namespace t3k::ui
