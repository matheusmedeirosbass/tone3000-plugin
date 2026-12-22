// Worship Station pedalboard face (phase 2): the main screen drawn as a
// physical bass pedalboard -- wood frame, carpet/rails, stompboxes with
// knobs/sliders, footswitches and LEDs, patch cables, IN -> tuner ->
// five rearrangeable pedals -> amp -> cabinet -> OUT.
//
// The pedals evoke the classic references Matheus chose (compact brown
// octaver, wide slider synth, black preamp, 3-knob vintage drive, tube
// head, fridge cabinet) under alternative names of our own; no
// trademarks or logos. They drive the same APVTS parameters as before;
// right-click a pedal opens its advanced deck where one exists.
//
// Drag a pedal by its body to reorder: the order is the bassBoardOrder
// parameter (BassBoardOrder.h), so DSP order, DAW state and presets all
// follow. Tuner stays at the input; amp then cabinet stay at the end.
//
// Amp section: source switch between the TONE3000 capture chain (the
// existing chain UI, embedded, login/browsing/presets untouched) and
// the built-in classic head (offline). Cabinet block after either.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>
#include <vector>

#include "BassBoardOrder.h"
#include "BassCompDeckPanel.h"
#include "BassDriveDeckPanel.h"
#include "BassPreampDeckPanel.h"
#include "ChainScreen.h"
#include "services/ParamBinding.h"
#include "services/Services.h"
#include "widgets/ParamControls.h"
#include "widgets/Popover.h"

namespace t3k::ui {

class PedalboardView : public juce::Component {
public:
  explicit PedalboardView(Services& services);
  ~PedalboardView() override;

  ChainScreen& chainScreen() { return chain_; }
  std::function<void()> onOpenTuner;

  void paint(juce::Graphics& g) override;
  void paintOverChildren(juce::Graphics& g) override;
  void resized() override;
  void mouseDown(const juce::MouseEvent& e) override;

public:
  struct KnobSpec {
    const char* paramId;
    const char* label;
    const KnobScale* scale;
    float defaultNorm;
    help::Key help;
    bool bipolar = false;
  };

private:
  // Pedal knob drawn like hardware: big black knob, small uppercase
  // label that always fits its cell, value shown in place of the label
  // while dragging (phase 5: parameter labels were cut/overlapping).
  class PedalKnob : public juce::Component, public juce::TooltipClient {
  public:
    PedalKnob(Backend& backend, const KnobSpec& spec, juce::Colour ink);
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override;
    juce::String getTooltip() override { return tooltip_; }
    // Phase 6: drawn over the pedal artwork at the mapped position --
    // knob only (the art carries the label), value pill while dragging.
    void setOverlay(bool overlay) { overlay_ = overlay; repaint(); }
  private:
    bool overlay_ = false;
    ParamBinding binding_;
    juce::String label_;
    const KnobScale* scale_;
    float defaultNorm_;
    bool bipolar_ = false;
    juce::Colour ink_;
    float dragStartValue_ = 0.0f;
    int dragStartY_ = 0;
    bool dragging_ = false;
    juce::String tooltip_;
  };

  // Vertical slider bound to a normalised parameter (synth pedal).
  class ParamSlider : public juce::Component {
  public:
    ParamSlider(Backend& backend, const char* paramId, juce::String label, juce::Colour ink,
                bool bipolar = false);
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void setOverlay(bool overlay, juce::Colour cap) { overlay_ = overlay; cap_ = cap; repaint(); }

  private:
    bool overlay_ = false;
    juce::Colour cap_ = juce::Colours::white;
    void setFromY(int y);
    ParamBinding binding_;
    juce::String label_;
    juce::Colour ink_;
    bool bipolar_ = false;
  };

  // One rearrangeable stompbox.
  // Visual style per pedal: maximum evocation of the reference hardware
  // (colour, enclosure shape, control layout, materials), alternative
  // names only -- no logos or trademarks (phase 4 design pass).
  enum class PedalStyle { bossCompact, mxrComp, ehxSynth, bassX, toneHammer, graphicEq, ratBlack };

  class Pedal : public juce::Component, private juce::Timer {
  public:
    Pedal(Services& services, int pedalId, juce::String title, juce::String subtitle,
          juce::Colour body, juce::Colour ink, const char* powerParamId,
          std::vector<KnobSpec> knobs, std::unique_ptr<Popover> deck,
          const char* secondSwitchParamId = nullptr, juce::String secondSwitchLabel = {},
          PedalStyle style = PedalStyle::bossCompact);
    // Synth variant: sliders instead of knobs.
    Pedal(Services& services, int pedalId, juce::String title, juce::String subtitle,
          juce::Colour body, juce::Colour ink, const char* powerParamId,
          std::vector<std::pair<const char*, const char*>> sliders,
          PedalStyle style = PedalStyle::ehxSynth, bool bipolarSliders = false);
    ~Pedal() override;

    int pedalId() const { return pedalId_; }
    int naturalWidth() const;   // each pedal keeps its own enclosure shape
    int naturalHeight() const;  // (wide RAT/synth, tall compacts, ...)
    void setShelfMode(bool shelf);
    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

    std::function<void(Pedal&, juce::Point<int>)> onDragMove;
    std::function<void(Pedal&)> onDragEnd;
    std::function<void(Pedal&)> onShelfClick;  // add to chain
    bool inShelf = false;

  private:
    struct ArtMap;  // artwork + control positions (PedalboardView.cpp)
    const ArtMap& artMap() const;
    juce::Rectangle<int> artBounds() const;
    void toggleDeck();
    void timerCallback() override { repaint(); }  // GR LED row
    PedalStyle style_ = PedalStyle::bossCompact;
    Services& services_;
    int pedalId_;
    juce::String title_, subtitle_;
    juce::Colour body_, ink_;
    ParamBinding power_;
    // Optional second footswitch (preamp AGS, like the reference pedal's
    // Engage + AGS pair): armed independently, only audible with power on.
    std::unique_ptr<ParamBinding> secondSwitch_;
    juce::String secondSwitchLabel_;
    std::vector<std::unique_ptr<PedalKnob>> knobs_;
    std::vector<std::unique_ptr<ParamSlider>> sliders_;
    std::unique_ptr<Popover> deck_;
    juce::Rectangle<int> footswitch_;
    juce::Rectangle<int> secondFootswitch_;
    juce::Point<int> dragOffset_;
    bool dragging_ = false;
  };

  class TunerPedal : public juce::Component, private juce::Timer {
  public:
    explicit TunerPedal(Services& services) : services_(services) { startTimerHz(12); }
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    std::function<void()> onClick;
  private:
    void timerCallback() override { repaint(); }  // live note on the display
    Services& services_;
  };

  // Amp block: source switch + classic head controls / capture chain.
  class AmpBlock : public juce::Component {
  public:
    AmpBlock(Services& services, ChainScreen& chain);
    void paint(juce::Graphics& g) override;
    void resized() override;
    std::function<void()> onOpenCapture;  // expand chain to full board
    juce::Rectangle<int> openCaptureButton() const { return openCapture_; }

  private:
    void syncSource();
    Services& services_;
    ChainScreen& chain_;
    ParamBinding source_;
    std::unique_ptr<PedalKnob> gain_, master_, bass_, mid_, treble_, freq_;
    ParamBinding ultraLo_, ultraHi_, pad_;
    juce::Rectangle<int> ultraHiHit_, ultraLoHit_, padHit_, powerHit_;
    juce::Rectangle<int> artRect() const;  // Head 300 artwork area
    juce::Rectangle<int> captureButton_, headButton_, openCapture_;
    void mouseDown(const juce::MouseEvent& e) override;
  };

  class CabBlock : public juce::Component {
  public:
    explicit CabBlock(Services& services);
    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;

  private:
    void openIrChooser();
    Services& services_;
    ParamBinding power_, voice_, micParam_;
    std::unique_ptr<PedalKnob> mic_, level_;
    std::array<juce::Rectangle<int>, 6> voiceButtons_;
    juce::Rectangle<int> footswitch_;
    juce::Rectangle<int> loadIrButton_;
    std::unique_ptr<juce::FileChooser> irChooser_;
    juce::String irError_;
  };

  // Opaque capture overlay: solid background + its own close button
  // in a top strip the chain screen never covers (phase 5 fix: the
  // chain screen paints no background, so it floated transparently
  // over the board and swallowed the "Voltar a board" click).
  class CaptureOverlay : public juce::Component {
  public:
    void paint(juce::Graphics& g) override;
    void mouseDown(const juce::MouseEvent& e) override;
    std::function<void()> onClose;
    juce::Rectangle<int> closeButton() const {
      return {getWidth() - 30 - 150, 10, 150, 30};
    }
  };

  void layoutPedals(bool animate);
  void openCaptureOverlay();
  void closeCaptureOverlay();
  bool captureOverlayOpen_ = false;
  juce::Rectangle<int> overlayClose_;
  void pedalDragged(Pedal& pedal, juce::Point<int> centreInBoard);
  void pedalDropped(Pedal& pedal);
  std::array<int, bassboard::kCount> currentOrder() const;

  Services& services_;
  ChainScreen chain_;
  CaptureOverlay overlay_;
  AmpBlock amp_;
  CabBlock cab_;
  TunerPedal tuner_;
  std::array<std::unique_ptr<Pedal>, bassboard::kCount> pedals_;  // by pedal id
  ParamBinding boardOrder_;
  ParamBinding boardActive_;
  juce::Rectangle<int> shelfArea_;
  int activeMask() const;
  void setPedalActive(int pedalId, bool active);
  std::array<juce::Rectangle<int>, bassboard::kCount> slots_;
  int dragSlotHighlight_ = -1;
};

}  // namespace t3k::ui
