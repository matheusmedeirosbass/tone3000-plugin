// Bass drive deck (right-click the Drive group): clean Boost
// (0..+31 dB), optical Limiter amount and parallel Mix. Gain is on the plate.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "services/Services.h"
#include "widgets/ParamControls.h"
#include "widgets/Popover.h"

namespace t3k::ui {

class BassDriveDeckPanel : public Popover {
public:
  static constexpr int kWidth = 260;
  static constexpr int kHeight = 85;
  static constexpr int kGap = 6;

  explicit BassDriveDeckPanel(Services& services);
  static void resetDeck(Backend& backend);
  void paint(juce::Graphics& g) override;
  void resized() override;

private:
  ParamKnob boost_, limiter_, mix_;
};

}  // namespace t3k::ui
