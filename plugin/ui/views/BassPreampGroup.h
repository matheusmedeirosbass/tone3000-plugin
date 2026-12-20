// The faceplate's Bass Preamp group (bass pre-stage): main knob + power switch,
// advanced deck on right-click / touch-and-hold, like Gate/Pitch.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "BassPreampDeckPanel.h"
#include "services/Services.h"
#include "widgets/DimGroup.h"
#include "widgets/ParamControls.h"
#include "widgets/SecondaryPress.h"
#include "widgets/AccessibleGroup.h"

namespace t3k::ui {

class BassPreampGroup : public juce::Component, public SecondaryPressTarget {
public:
  std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override { return a11y::groupHandler(*this); }
  // Knob + the plate's knob-to-companion gap + the power box.
  static constexpr int kWidth = theme::kKnobSizeSecondary + 10 + theme::kIconBoxSize;
  // As tall as a secondary knob column (the plate bottom-aligns it).
  static int height() { return Knob::heightFor(theme::kKnobSizeSecondary); }

  explicit BassPreampGroup(Services& services);
  ~BassPreampGroup() override;

  void resized() override;
  // The plate hides the group (Show Bass Preamp view setting): its deck goes too.
  void visibilityChanged() override;
  // Right-click on the group's own space toggles the deck; the knob and the
  // power button forward theirs here.
  void mouseDown(const juce::MouseEvent& e) override;
  void secondaryPress(const juce::MouseEvent&) override { toggleDeck(); }
  void keyboardContextMenu() override { toggleDeck(); }

private:
  void toggleDeck();

  Services& services_;
  DimGroup dim_;
  ParamKnob knob_;
  ParamPowerButton power_;
  BassPreampDeckPanel deck_;
};

}  // namespace t3k::ui
