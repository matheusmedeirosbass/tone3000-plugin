#include "BassDriveDeckPanel.h"

#include "core/Paint.h"
#include "core/Theme.h"

namespace t3k::ui {

namespace {

float boostDefault() { return static_cast<float>(scales::driveBoostDb().fromDisplay(0)); }
float limiterDefault() { return static_cast<float>(scales::driveAmt().fromDisplay(4)); }
float mixDefault() { return static_cast<float>(scales::percent().fromDisplay(80)); }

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

BassDriveDeckPanel::BassDriveDeckPanel(Services& services)
    : boost_(services.backend, "bassDriveBoost",
            deckKnob("Boost", scales::driveBoostDb(), boostDefault(), help::Key::bassDriveBoost)),
      limiter_(services.backend, "bassDriveLimiter",
            deckKnob("Limiter", scales::driveAmt(), limiterDefault(), help::Key::bassDriveLimiter)),
      mix_(services.backend, "bassDriveMix",
            deckKnob("Mix", scales::percent(), mixDefault(), help::Key::bassDriveMix)) {
  for (auto* k : {&boost_, &limiter_, &mix_}) addAndMakeVisible(*k);
  primaryOnly = true;
  dismissOnAnchorPress = true;
  setSize(kWidth, kHeight);
}

void BassDriveDeckPanel::resetDeck(Backend& backend) {
  ParamBinding(backend, "bassDriveBoost").set(boostDefault());
  ParamBinding(backend, "bassDriveLimiter").set(limiterDefault());
  ParamBinding(backend, "bassDriveMix").set(mixDefault());
}

void BassDriveDeckPanel::paint(juce::Graphics& g) {
  const auto box = getLocalBounds().toFloat();
  paint::fill(g, box, theme::kPanelCorner, theme::kPanelBg);
  paint::border(g, box, theme::kPanelCorner, theme::kBorder);
}

void BassDriveDeckPanel::resized() {
  auto content = contentBounds();
  content.removeFromTop(kPadTop);
  content.removeFromBottom(kPadBottom);
  content.reduce(kPadSide, 0);
  const int height = Knob::heightFor(theme::kKnobSizeSecondary);
  int i = 0;
  for (auto* k : {&boost_, &limiter_, &mix_}) {
    k->setBounds(content.getX() + i * (kSectionWidth + kSectionGap),
                 content.getBottom() - height + Knob::kEditorOverflow, kSectionWidth, height);
    ++i;
  }
}

}  // namespace t3k::ui
