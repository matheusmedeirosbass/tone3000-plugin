// Bass preamp deck (right-click the Preamp group): Bass/Mid/Treble EQ,
// the swept Mid Freq, Master, and the AGS toggle (adaptive gain shaping:
// Gain also drives extra boost, growl and low-end firming). Gain itself
// lives on the faceplate.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "services/Services.h"
#include "widgets/ParamControls.h"
#include "widgets/Popover.h"

namespace t3k::ui {

class BassPreampDeckPanel : public Popover {
public:
  // Six columns (5 knobs + AGS toggle): padding plus columns and gaps.
  static constexpr int kWidth = 506;
  static constexpr int kHeight = 85;
  static constexpr int kGap = 6;

  explicit BassPreampDeckPanel(Services& services);
  static void resetDeck(Backend& backend);
  void paint(juce::Graphics& g) override;
  void resized() override;

private:
  ParamKnob bass_, mid_, midFreq_, treble_, master_;
  ParamTextToggle ags_;
};

}  // namespace t3k::ui
