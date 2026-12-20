#include "BassCompGroup.h"

#include "core/Theme.h"

namespace t3k::ui {

namespace {

// The plate's knob-to-companion gap (Faceplate's kGroupGap).
constexpr int kGap = 10;
// Chrome boxes in a bottom-aligned row sit on the secondary-knob centreline.
constexpr int kChromeLift = theme::faceplateChromeLift(theme::kKnobSizeSecondary);

Knob::Options mainKnob() {
  Knob::Options o;
  o.label = "Comp";
  o.size = theme::kKnobSizeSecondary;
  o.thumb = Knob::Thumb::secondary;
  o.scale = &scales::compThresholdDb();
  o.defaultValue = static_cast<float>(scales::compThresholdDb().fromDisplay(-18));
  o.help = help::Key::bassComp;
  return o;
}

}  // namespace

BassCompGroup::BassCompGroup(Services& services)
    : services_(services),
      knob_(services.backend, "bassCompThreshold", mainKnob()),
      power_(services.backend, "bassCompOn", help::Key::bassCompPower),
      deck_(services) {
  a11y::makeGroup(*this, "Bass Compressor");
  dim_.addAndMakeVisible(knob_);
  dim_.setOff(!power_.value(), false);
  power_.onValueChange = [this](bool on) { dim_.setOff(!on); };
  addAndMakeVisible(dim_);
  addAndMakeVisible(power_);

  // Alt/Option-click resets the whole effect, deck included.
  knob_.onReset = [this] { BassCompDeckPanel::resetDeck(services_.backend); };
  // Touch-and-hold on the knob is the right-click of the platform.
  knob_.onLongPress = [this] { toggleDeck(); };

  setSize(kWidth, height());
}

BassCompGroup::~BassCompGroup() { deck_.close(); }

void BassCompGroup::visibilityChanged() {
  if (!isVisible()) deck_.close();
}

void BassCompGroup::mouseDown(const juce::MouseEvent& e) {
  if (isSecondaryPress(e)) toggleDeck();
}

void BassCompGroup::toggleDeck() {
  if (deck_.isOpen()) {
    deck_.close();
    return;
  }
  // Anchored to the knob: the panel's left edge tracks the knob's.
  deck_.open(knob_, Popover::Align::left, BassCompDeckPanel::kGap, 0, Popover::Placement::above);
}

void BassCompGroup::resized() {
  const int baseline = getHeight() - Knob::kEditorOverflow;  // the label slot's bottom edge
  dim_.setBounds(0, 0, theme::kKnobSizeSecondary, getHeight());
  knob_.setTopLeftPosition(0, 0);
  power_.setTopLeftPosition(theme::kKnobSizeSecondary + kGap,
                            baseline - theme::kIconBoxSize + kChromeLift);
}

}  // namespace t3k::ui
