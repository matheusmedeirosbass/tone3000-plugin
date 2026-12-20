#include "BassDriveGroup.h"

#include "core/Theme.h"

namespace t3k::ui {

namespace {

// The plate's knob-to-companion gap (Faceplate's kGroupGap).
constexpr int kGap = 10;
// Chrome boxes in a bottom-aligned row sit on the secondary-knob centreline.
constexpr int kChromeLift = theme::faceplateChromeLift(theme::kKnobSizeSecondary);

Knob::Options mainKnob() {
  Knob::Options o;
  o.label = "Drive";
  o.size = theme::kKnobSizeSecondary;
  o.thumb = Knob::Thumb::secondary;
  o.scale = &scales::driveAmt();
  o.defaultValue = static_cast<float>(scales::driveAmt().fromDisplay(3));
  o.help = help::Key::bassDrive;
  return o;
}

}  // namespace

BassDriveGroup::BassDriveGroup(Services& services)
    : services_(services),
      knob_(services.backend, "bassDrive", mainKnob()),
      power_(services.backend, "bassDriveOn", help::Key::bassDrivePower),
      deck_(services) {
  a11y::makeGroup(*this, "Bass Drive");
  dim_.addAndMakeVisible(knob_);
  dim_.setOff(!power_.value(), false);
  power_.onValueChange = [this](bool on) { dim_.setOff(!on); };
  addAndMakeVisible(dim_);
  addAndMakeVisible(power_);

  // Alt/Option-click resets the whole effect, deck included.
  knob_.onReset = [this] { BassDriveDeckPanel::resetDeck(services_.backend); };
  // Touch-and-hold on the knob is the right-click of the platform.
  knob_.onLongPress = [this] { toggleDeck(); };

  setSize(kWidth, height());
}

BassDriveGroup::~BassDriveGroup() { deck_.close(); }

void BassDriveGroup::visibilityChanged() {
  if (!isVisible()) deck_.close();
}

void BassDriveGroup::mouseDown(const juce::MouseEvent& e) {
  if (isSecondaryPress(e)) toggleDeck();
}

void BassDriveGroup::toggleDeck() {
  if (deck_.isOpen()) {
    deck_.close();
    return;
  }
  // Anchored to the knob: the panel's left edge tracks the knob's.
  deck_.open(knob_, Popover::Align::left, BassDriveDeckPanel::kGap, 0, Popover::Placement::above);
}

void BassDriveGroup::resized() {
  const int baseline = getHeight() - Knob::kEditorOverflow;  // the label slot's bottom edge
  dim_.setBounds(0, 0, theme::kKnobSizeSecondary, getHeight());
  knob_.setTopLeftPosition(0, 0);
  power_.setTopLeftPosition(theme::kKnobSizeSecondary + kGap,
                            baseline - theme::kIconBoxSize + kChromeLift);
}

}  // namespace t3k::ui
