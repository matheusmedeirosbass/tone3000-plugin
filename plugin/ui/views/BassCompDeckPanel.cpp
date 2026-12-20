#include "BassCompDeckPanel.h"

#include "core/Paint.h"
#include "core/Theme.h"

namespace t3k::ui {

namespace {

float ratioDefault() { return static_cast<float>(scales::compRatio().fromDisplay(3)); }
float attackDefault() { return static_cast<float>(scales::compAttackMs().fromDisplay(20)); }
float releaseDefault() { return static_cast<float>(scales::compReleaseMs().fromDisplay(180)); }
float makeupDefault() { return static_cast<float>(scales::compMakeupDb().fromDisplay(2)); }
float mixDefault() { return static_cast<float>(scales::percent().fromDisplay(85)); }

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
    : ratio_(services.backend, "bassCompRatio",
            deckKnob("Ratio", scales::compRatio(), ratioDefault(), help::Key::bassCompRatio)),
      attack_(services.backend, "bassCompAttack",
            deckKnob("Attack", scales::compAttackMs(), attackDefault(), help::Key::bassCompAttack)),
      release_(services.backend, "bassCompRelease",
            deckKnob("Release", scales::compReleaseMs(), releaseDefault(), help::Key::bassCompRelease)),
      makeup_(services.backend, "bassCompMakeup",
            deckKnob("Makeup", scales::compMakeupDb(), makeupDefault(), help::Key::bassCompMakeup)),
      mix_(services.backend, "bassCompMix",
            deckKnob("Mix", scales::percent(), mixDefault(), help::Key::bassCompMix)) {
  for (auto* k : {&ratio_, &attack_, &release_, &makeup_, &mix_}) addAndMakeVisible(*k);
  primaryOnly = true;
  dismissOnAnchorPress = true;
  setSize(kWidth, kHeight);
}

void BassCompDeckPanel::resetDeck(Backend& backend) {
  ParamBinding(backend, "bassCompRatio").set(ratioDefault());
  ParamBinding(backend, "bassCompAttack").set(attackDefault());
  ParamBinding(backend, "bassCompRelease").set(releaseDefault());
  ParamBinding(backend, "bassCompMakeup").set(makeupDefault());
  ParamBinding(backend, "bassCompMix").set(mixDefault());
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
