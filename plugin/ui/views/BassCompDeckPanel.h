// Bass compressor deck (right-click the Comp group): ratio, attack,
// release, makeup and parallel mix. Threshold lives on the faceplate.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "services/Services.h"
#include "widgets/ParamControls.h"
#include "widgets/Popover.h"

namespace t3k::ui {

class BassCompDeckPanel : public Popover {
public:
  static constexpr int kWidth = 424;
  static constexpr int kHeight = 85;
  static constexpr int kGap = 6;

  explicit BassCompDeckPanel(Services& services);

  // Restores the whole deck to its defaults (Alt/Option-click on the
  // faceplate knob resets the effect, not just the main knob).
  static void resetDeck(Backend& backend);

  void paint(juce::Graphics& g) override;
  void resized() override;

private:
  ParamKnob ratio_, attack_, release_, makeup_, mix_;
};

}  // namespace t3k::ui
