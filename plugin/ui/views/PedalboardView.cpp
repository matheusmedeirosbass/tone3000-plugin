#include "PedalboardView.h"

#include "core/Fonts.h"
#include "core/Paint.h"
#include "core/Theme.h"
#include "widgets/SecondaryPress.h"

namespace t3k::ui {

namespace {

juce::Colour col(uint32_t rgb) { return juce::Colour(rgb); }

// Pedal palette: evoke the references, own names (see FASE2.md).
const juce::Colour kCompBody = col(0xff1f6f8b);     // teal compact
const juce::Colour kOctBody = col(0xff6b3a2a);      // brown compact
const juce::Colour kSynthBody = col(0xff22252b);    // black wide box
const juce::Colour kDriveBody = col(0xfff2c230);    // yellow drive
const juce::Colour kPreampBody = col(0xff17181c);   // black preamp
const juce::Colour kInkLight = col(0xfff5f2ea);
const juce::Colour kInkDark = col(0xff1c1a14);

void drawPedalBody(juce::Graphics& g, juce::Rectangle<int> bounds, juce::Colour body,
                   juce::Colour ink, const juce::String& title, const juce::String& subtitle) {
  auto box = bounds.toFloat();
  // Drop shadow + body + top highlight.
  g.setColour(juce::Colours::black.withAlpha(0.45f));
  g.fillRoundedRectangle(box.translated(0, 4), 10.0f);
  juce::ColourGradient grad(body.brighter(0.12f), box.getX(), box.getY(), body.darker(0.18f),
                            box.getX(), box.getBottom(), false);
  g.setGradientFill(grad);
  g.fillRoundedRectangle(box, 10.0f);
  g.setColour(ink.withAlpha(0.25f));
  g.drawRoundedRectangle(box.reduced(0.5f), 10.0f, 1.0f);
  // Corner screws.
  g.setColour(ink.withAlpha(0.35f));
  for (auto p : {box.getTopLeft(), box.getTopRight(), box.getBottomLeft(), box.getBottomRight()}) {
    const float cx = p.x + (p.x == box.getX() ? 9.0f : -9.0f);
    const float cy = p.y + (p.y == box.getY() ? 9.0f : -9.0f);
    g.fillEllipse(cx - 2.5f, cy - 2.5f, 5.0f, 5.0f);
  }
  // Title block at the bottom, like a stompbox label.
  g.setColour(ink);
  g.setFont(Fonts::sans(15, true));
  g.drawText(title, bounds.removeFromBottom(44).withTrimmedBottom(20), juce::Justification::centred,
             false);
  g.setColour(ink.withAlpha(0.75f));
  g.setFont(Fonts::mono(9));
  g.drawText(subtitle.toUpperCase(), bounds.removeFromBottom(20), juce::Justification::centred,
             false);
}

void drawFootswitch(juce::Graphics& g, juce::Rectangle<int> area, bool on, juce::Colour led) {
  // LED above the switch.
  const auto ledBox = juce::Rectangle<float>(8, 8).withCentre(
      {static_cast<float>(area.getCentreX()), static_cast<float>(area.getY() - 8)});
  if (on) {
    g.setColour(led.withAlpha(0.35f));
    g.fillEllipse(ledBox.expanded(5));
  }
  g.setColour(on ? led : led.darker(0.75f).withAlpha(0.6f));
  g.fillEllipse(ledBox);
  // Metal footswitch.
  auto sw = area.toFloat();
  juce::ColourGradient grad(col(0xffd8d8dc), sw.getX(), sw.getY(), col(0xff8a8a90), sw.getX(),
                            sw.getBottom(), false);
  g.setGradientFill(grad);
  g.fillEllipse(sw);
  g.setColour(juce::Colours::black.withAlpha(0.35f));
  g.drawEllipse(sw.reduced(0.5f), 1.0f);
  g.setColour(col(0xffb9b9bf));
  g.fillEllipse(sw.reduced(6));
}

Knob::Options pedalKnob(const PedalboardView::KnobSpec& spec, int size) {
  Knob::Options o;
  o.label = spec.label;
  o.size = size;
  o.thumb = Knob::Thumb::secondary;
  o.scale = spec.scale;
  o.defaultValue = spec.defaultNorm;
  o.help = spec.help;
  o.labelBright = true;
  if (spec.bipolar)
    o.variant = Knob::Variant::bipolar;
  return o;
}

}  // namespace

// ---------------------------------------------------------------- slider
PedalboardView::ParamSlider::ParamSlider(Backend& backend, const char* paramId, juce::String label,
                                         juce::Colour ink)
    : binding_(backend, paramId), label_(std::move(label)), ink_(ink) {
  binding_.onChange = [this] { repaint(); };
  setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
}
void PedalboardView::ParamSlider::paint(juce::Graphics& g) {
  auto area = getLocalBounds();
  auto labelArea = area.removeFromBottom(22);
  const int cx = area.getCentreX();
  const int top = area.getY() + 4;
  const int bottom = area.getBottom() - 4;
  g.setColour(ink_.withAlpha(0.3f));
  g.fillRoundedRectangle(static_cast<float>(cx - 2), static_cast<float>(top), 4.0f,
                         static_cast<float>(bottom - top), 2.0f);
  // Tick marks.
  g.setColour(ink_.withAlpha(0.45f));
  for (int i = 0; i <= 4; ++i) {
    const float y = top + (bottom - top) * i / 4.0f;
    g.fillRect(static_cast<float>(cx - 7), y, 14.0f, 1.0f);
  }
  const float v = binding_.normalised();
  const float y = bottom - v * (bottom - top);
  g.setColour(col(0xfff5f2ea));
  g.fillRoundedRectangle(static_cast<float>(cx - 9), y - 5, 18.0f, 10.0f, 2.0f);
  g.setColour(col(0xffc93a3a));
  g.fillRect(static_cast<float>(cx - 9), y - 0.5f, 18.0f, 1.5f);
  g.setColour(ink_.withAlpha(0.9f));
  g.setFont(Fonts::mono(8));
  g.drawText(label_.toUpperCase(), labelArea, juce::Justification::centredTop, false);
}
void PedalboardView::ParamSlider::setFromY(int y) {
  auto area = getLocalBounds();
  area.removeFromBottom(22);
  const int top = area.getY() + 4;
  const int bottom = area.getBottom() - 4;
  const float v = 1.0f - static_cast<float>(y - top) / static_cast<float>(juce::jmax(1, bottom - top));
  binding_.dragTo(juce::jlimit(0.0f, 1.0f, v));
  repaint();
}
void PedalboardView::ParamSlider::mouseDown(const juce::MouseEvent& e) {
  binding_.beginGesture();
  setFromY(e.y);
}
void PedalboardView::ParamSlider::mouseDrag(const juce::MouseEvent& e) { setFromY(e.y); }
void PedalboardView::ParamSlider::mouseUp(const juce::MouseEvent&) { binding_.endGesture(); }

// ----------------------------------------------------------------- pedal
PedalboardView::Pedal::Pedal(Services& services, int pedalId, juce::String title,
                             juce::String subtitle, juce::Colour body, juce::Colour ink,
                             const char* powerParamId, std::vector<KnobSpec> knobs,
                             std::unique_ptr<Popover> deck, const char* secondSwitchParamId,
                             juce::String secondSwitchLabel)
    : services_(services), pedalId_(pedalId), title_(std::move(title)),
      subtitle_(std::move(subtitle)), body_(body), ink_(ink),
      power_(services.backend, powerParamId), secondSwitchLabel_(std::move(secondSwitchLabel)),
      deck_(std::move(deck)) {
  const int knobSize = knobs.size() > 4 ? 30 : 36;
  for (const auto& spec : knobs) {
    knobs_.push_back(
        std::make_unique<ParamKnob>(services.backend, spec.paramId, pedalKnob(spec, knobSize)));
    addAndMakeVisible(*knobs_.back());
  }
  power_.onChange = [this] { repaint(); };
  if (secondSwitchParamId != nullptr) {
    secondSwitch_ = std::make_unique<ParamBinding>(services.backend, secondSwitchParamId);
    secondSwitch_->onChange = [this] { repaint(); };
  }
}
PedalboardView::Pedal::Pedal(Services& services, int pedalId, juce::String title,
                             juce::String subtitle, juce::Colour body, juce::Colour ink,
                             const char* powerParamId,
                             std::vector<std::pair<const char*, const char*>> sliders)
    : services_(services), pedalId_(pedalId), title_(std::move(title)),
      subtitle_(std::move(subtitle)), body_(body), ink_(ink),
      power_(services.backend, powerParamId) {
  for (const auto& [paramId, label] : sliders) {
    sliders_.push_back(std::make_unique<ParamSlider>(services.backend, paramId, label, ink_));
    addAndMakeVisible(*sliders_.back());
  }
  power_.onChange = [this] { repaint(); };
}
PedalboardView::Pedal::~Pedal() {
  if (deck_)
    deck_->close();
}
void PedalboardView::Pedal::paint(juce::Graphics& g) {
  drawPedalBody(g, getLocalBounds(), body_, ink_, title_, subtitle_);
  if (!sliders_.empty()) {
    // Two slider sections like the reference: voices | filter sweep.
    g.setColour(ink_.withAlpha(0.5f));
    g.setFont(Fonts::mono(8));
    g.drawText("VOZES", juce::Rectangle<int>{4, 6, getWidth() / 2, 12}, juce::Justification::centred, false);
    g.drawText("FILTRO", juce::Rectangle<int>{getWidth() / 2, 6, getWidth() / 2 - 4, 12}, juce::Justification::centred,
               false);
  }
  if (secondSwitch_ != nullptr) {
    // Engage (blue LED) + AGS (orange LED), like the reference preamp.
    // The AGS switch can stay armed with the preamp off; it only sounds
    // once Engage is on (the DSP already gates it that way), so its LED
    // dims while the preamp is bypassed.
    const bool engaged = power_.boolValue();
    drawFootswitch(g, footswitch_, engaged, col(0xff3a8fd9));
    drawFootswitch(g, secondFootswitch_, secondSwitch_->boolValue() && engaged,
                   col(0xfff08a24));
    if (secondSwitch_->boolValue() && !engaged) {
      // Armed but bypassed: faint orange dot so the state still reads.
      const auto dot = juce::Rectangle<float>(6, 6).withCentre(
          {static_cast<float>(secondFootswitch_.getCentreX()),
           static_cast<float>(secondFootswitch_.getY() - 8)});
      g.setColour(col(0xfff08a24).withAlpha(0.45f));
      g.fillEllipse(dot);
    }
    g.setColour(ink_.withAlpha(0.85f));
    g.setFont(Fonts::mono(8, true));
    g.drawText("ENGAGE",
               juce::Rectangle<int>{footswitch_.getCentreX() - 30, footswitch_.getBottom() + 1, 60,
                                    10},
               juce::Justification::centred, false);
    g.drawText(secondSwitchLabel_.toUpperCase(),
               juce::Rectangle<int>{secondFootswitch_.getCentreX() - 30,
                                    secondFootswitch_.getBottom() + 1, 60, 10},
               juce::Justification::centred, false);
  } else {
    drawFootswitch(g, footswitch_, power_.boolValue(), col(0xff37d67a));
  }
}
void PedalboardView::Pedal::resized() {
  auto area = getLocalBounds().reduced(8, 10);
  area.removeFromBottom(46);  // title block
  if (secondSwitch_ != nullptr) {
    // Two footswitches side by side, centred as a pair.
    footswitch_ = {getWidth() / 2 - 49, getHeight() - 84, 30, 30};
    secondFootswitch_ = {getWidth() / 2 + 19, getHeight() - 84, 30, 30};
  } else {
    footswitch_ = {getWidth() / 2 - 15, getHeight() - 84, 30, 30};
    secondFootswitch_ = {};
  }
  area.removeFromBottom(40);  // footswitch + LED
  if (!sliders_.empty()) {
    const int n = static_cast<int>(sliders_.size());
    const int w = area.getWidth() / n;
    for (int i = 0; i < n; ++i)
      sliders_[static_cast<size_t>(i)]->setBounds(area.getX() + i * w, area.getY() + 8, w,
                                                  area.getHeight() - 8);
    return;
  }
  const int n = static_cast<int>(knobs_.size());
  const int cols = n > 3 ? 3 : n;
  const int rows = (n + cols - 1) / cols;
  const int cellW = area.getWidth() / cols;
  const int cellH = area.getHeight() / rows;
  for (int i = 0; i < n; ++i) {
    auto& knob = *knobs_[static_cast<size_t>(i)];
    const int x = area.getX() + (i % cols) * cellW + (cellW - knob.knobSize()) / 2;
    const int y = area.getY() + (i / cols) * cellH;
    knob.setBounds(x, y, knob.knobSize(), Knob::heightFor(knob.knobSize()));
  }
}
void PedalboardView::Pedal::toggleDeck() {
  if (!deck_)
    return;
  if (deck_->isOpen()) {
    deck_->close();
    return;
  }
  deck_->open(*this, Popover::Align::left, 6, 0, Popover::Placement::above);
}
void PedalboardView::Pedal::mouseDown(const juce::MouseEvent& e) {
  if (isSecondaryPress(e)) {
    toggleDeck();
    return;
  }
  if (footswitch_.contains(e.getPosition())) {
    power_.set(!power_.boolValue());
    repaint();
    return;
  }
  if (secondSwitch_ != nullptr && secondFootswitch_.contains(e.getPosition())) {
    secondSwitch_->set(!secondSwitch_->boolValue());
    repaint();
    return;
  }
  dragging_ = true;
  dragOffset_ = e.getPosition();
  toFront(false);
}
void PedalboardView::Pedal::mouseDrag(const juce::MouseEvent& e) {
  if (!dragging_)
    return;
  auto* parent = getParentComponent();
  if (parent == nullptr)
    return;
  const auto inParent = e.getEventRelativeTo(parent).getPosition();
  setTopLeftPosition(inParent - dragOffset_);
  if (onDragMove)
    onDragMove(*this, getBounds().getCentre());
}
void PedalboardView::Pedal::mouseUp(const juce::MouseEvent&) {
  if (!dragging_)
    return;
  dragging_ = false;
  if (onDragEnd)
    onDragEnd(*this);
}

// ------------------------------------------------------------- tuner pedal
void PedalboardView::TunerPedal::paint(juce::Graphics& g) {
  drawPedalBody(g, getLocalBounds(), col(0xfff2f0ea), kInkDark, "Afinador", "toque p/ abrir");
  auto display = getLocalBounds().reduced(16, 18);
  display.removeFromBottom(90);
  g.setColour(col(0xff101216));
  g.fillRoundedRectangle(display.toFloat(), 6.0f);
  g.setColour(col(0xff37d67a));
  g.setFont(Fonts::mono(28, true));
  g.drawText("E", display, juce::Justification::centred, false);
  g.setColour(col(0xff37d67a).withAlpha(0.7f));
  for (int i = -4; i <= 4; ++i) {
    const float x = display.getCentreX() + i * 9.0f;
    g.fillRect(x - 1, static_cast<float>(display.getY() + 8), 2.0f, i == 0 ? 12.0f : 7.0f);
  }
  drawFootswitch(g, {getWidth() / 2 - 15, getHeight() - 84, 30, 30}, false, col(0xff37d67a));
}
void PedalboardView::TunerPedal::mouseDown(const juce::MouseEvent&) {
  if (onClick)
    onClick();
}

// ---------------------------------------------------------------- amp block
PedalboardView::AmpBlock::AmpBlock(Services& services, ChainScreen& chain)
    : services_(services), chain_(chain), source_(services.backend, "bassAmpSource"),
      midFreq_(services.backend, "bassHeadMidFreq") {
  auto knob = [&](const char* id, const char* label, const KnobScale& scale, float def,
                  bool bipolar = false) {
    KnobSpec spec{id, label, &scale, def, help::Key::bassHead, bipolar};
    return std::make_unique<ParamKnob>(services.backend, id, pedalKnob(spec, 40));
  };
  gain_ = knob("bassHeadGain", "Gain", scales::driveAmt(), 0.5f);
  master_ = knob("bassHeadMaster", "Master", scales::driveAmt(), 0.5f);
  bass_ = knob("bassHeadBass", "Bass", scales::headBassDb(), 0.5f, true);
  mid_ = knob("bassHeadMid", "Mid", scales::headMidDb(), 20.0f / 30.0f, true);
  treble_ = knob("bassHeadTreble", "Treble", scales::headTrebleDb(), 20.0f / 35.0f, true);
  ultraLo_ = std::make_unique<ParamTextToggle>(services.backend, "bassHeadUltraLo", "Ultra Lo",
                                               help::Key::bassHead);
  ultraHi_ = std::make_unique<ParamTextToggle>(services.backend, "bassHeadUltraHi", "Ultra Hi",
                                               help::Key::bassHead);
  pad_ = std::make_unique<ParamTextToggle>(services.backend, "bassHeadPad", "-15 dB",
                                           help::Key::bassHead);
  for (auto* k : {gain_.get(), master_.get(), bass_.get(), mid_.get(), treble_.get()})
    addChildComponent(*k);
  for (auto* t : {ultraLo_.get(), ultraHi_.get(), pad_.get()})
    addChildComponent(*t);
  addChildComponent(chain_);
  source_.onChange = [this] { syncSource(); };
  midFreq_.onChange = [this] { repaint(); };
  syncSource();
}
void PedalboardView::AmpBlock::syncSource() {
  const bool classic = source_.normalised() > 0.5f;
  chain_.setVisible(!classic);
  for (auto* k : {gain_.get(), master_.get(), bass_.get(), mid_.get(), treble_.get()})
    k->setVisible(classic);
  for (auto* t : {ultraLo_.get(), ultraHi_.get(), pad_.get()})
    t->setVisible(classic);
  repaint();
}
void PedalboardView::AmpBlock::paint(juce::Graphics& g) {
  auto box = getLocalBounds().toFloat();
  g.setColour(juce::Colours::black.withAlpha(0.45f));
  g.fillRoundedRectangle(box.translated(0, 4), 10.0f);
  juce::ColourGradient grad(col(0xff26282e), box.getX(), box.getY(), col(0xff141519), box.getX(),
                            box.getBottom(), false);
  g.setGradientFill(grad);
  g.fillRoundedRectangle(box, 10.0f);
  g.setColour(kInkLight.withAlpha(0.25f));
  g.drawRoundedRectangle(box.reduced(0.5f), 10.0f, 1.0f);
  // Grille cloth strip along the bottom of the head.
  auto grille = getLocalBounds().removeFromBottom(26).reduced(10, 6);
  g.setColour(col(0xff0c0d10));
  g.fillRoundedRectangle(grille.toFloat(), 4.0f);
  g.setColour(kInkLight.withAlpha(0.14f));
  for (int x = grille.getX() + 4; x < grille.getRight(); x += 7)
    g.fillRect(static_cast<float>(x), static_cast<float>(grille.getY() + 2), 2.0f,
               static_cast<float>(grille.getHeight() - 4));
  const bool classic = source_.normalised() > 0.5f;
  g.setColour(kInkLight);
  g.setFont(Fonts::sans(16, true));
  g.drawText(classic ? "Head 300" : "Amplificador", juce::Rectangle<int>{14, 8, 220, 22},
             juce::Justification::centredLeft, false);
  g.setColour(kInkLight.withAlpha(0.65f));
  g.setFont(Fonts::mono(9));
  g.drawText(classic ? "CABECOTE CLASSICO - OFFLINE" : "CAPTURA TONE3000",
             juce::Rectangle<int>{14, 30, 260, 14}, juce::Justification::centredLeft, false);
  // Source switch buttons (top right).
  auto drawButton = [&](juce::Rectangle<int> r, const juce::String& label, bool active) {
    g.setColour(active ? col(0xffc93a3a) : col(0xff33363e));
    g.fillRoundedRectangle(r.toFloat(), 5.0f);
    g.setColour(kInkLight);
    g.setFont(Fonts::sans(11, true));
    g.drawText(label, r, juce::Justification::centred, false);
  };
  drawButton(captureButton_, "Captura", !classic);
  drawButton(headButton_, "Head 300", classic);
  if (classic) {
    // Mid frequency selector labels.
    static const char* labels[5] = {"220", "450", "800", "1.6k", "3k"};
    const int sel = juce::roundToInt(midFreq_.normalised() * 4.0f);
    g.setFont(Fonts::mono(9));
    for (int i = 0; i < 5; ++i) {
      auto r = midFreqButtons_[static_cast<size_t>(i)];
      g.setColour(i == sel ? col(0xff37d67a) : kInkLight.withAlpha(0.35f));
      g.fillEllipse(r.withSizeKeepingCentre(7, 7).toFloat());
      g.setColour(kInkLight.withAlpha(0.8f));
      g.drawText(labels[i], r.translated(0, 10), juce::Justification::centred, false);
    }
    g.setColour(kInkLight.withAlpha(0.65f));
    g.drawText("MID FREQ", juce::Rectangle<int>{midFreqButtons_[0].getX() - 6, midFreqButtons_[0].getY() - 16, 90, 12},
               juce::Justification::centredLeft, false);
  }
}
void PedalboardView::AmpBlock::resized() {
  captureButton_ = {getWidth() - 196, 12, 88, 26};
  headButton_ = {getWidth() - 100, 12, 88, 26};
  chain_.setBounds(getLocalBounds().reduced(6, 4).withTrimmedTop(44).withTrimmedBottom(28));
  // Head controls row.
  const int y = 74;
  int x = 26;
  for (auto* k : {gain_.get(), bass_.get(), mid_.get(), treble_.get(), master_.get()}) {
    k->setBounds(x, y, 52, Knob::heightFor(40));
    x += 74;
  }
  ultraLo_->setBounds(26, y + 96, 84, 26);
  ultraHi_->setBounds(118, y + 96, 84, 26);
  pad_->setBounds(210, y + 96, 84, 26);
  for (int i = 0; i < 5; ++i)
    midFreqButtons_[static_cast<size_t>(i)] = {330 + i * 34, y + 96, 30, 18};
}
void PedalboardView::AmpBlock::mouseDown(const juce::MouseEvent& e) {
  if (captureButton_.contains(e.getPosition()))
    source_.set(0.0f);
  else if (headButton_.contains(e.getPosition()))
    source_.set(1.0f);
  else if (source_.normalised() > 0.5f) {
    for (int i = 0; i < 5; ++i)
      if (midFreqButtons_[static_cast<size_t>(i)].expanded(2, 8).contains(e.getPosition()))
        midFreq_.set(static_cast<float>(i) / 4.0f);
  }
}

// ---------------------------------------------------------------- cab block
PedalboardView::CabBlock::CabBlock(Services& services)
    : services_(services), power_(services.backend, "bassCabOn"),
      voice_(services.backend, "bassCabVoice") {
  KnobSpec micSpec{"bassCabMic", "Mic", &scales::percent(), 0.4f, help::Key::bassCab};
  KnobSpec levelSpec{"bassCabLevel", "Level", &scales::percent(), 0.8f, help::Key::bassCab};
  mic_ = std::make_unique<ParamKnob>(services.backend, "bassCabMic", pedalKnob(micSpec, 36));
  level_ = std::make_unique<ParamKnob>(services.backend, "bassCabLevel", pedalKnob(levelSpec, 36));
  addAndMakeVisible(*mic_);
  addAndMakeVisible(*level_);
  power_.onChange = [this] { repaint(); };
  voice_.onChange = [this] { repaint(); };
}
void PedalboardView::CabBlock::paint(juce::Graphics& g) {
  auto box = getLocalBounds().toFloat();
  g.setColour(juce::Colours::black.withAlpha(0.45f));
  g.fillRoundedRectangle(box.translated(0, 4), 10.0f);
  g.setColour(col(0xff1b1c20));
  g.fillRoundedRectangle(box, 10.0f);
  // Speaker grille: dark cloth with two speaker circles hinted.
  auto grille = getLocalBounds().reduced(14, 14);
  grille.removeFromBottom(118);
  g.setColour(col(0xff0c0d10));
  g.fillRoundedRectangle(grille.toFloat(), 6.0f);
  g.setColour(kInkLight.withAlpha(0.10f));
  for (int x = grille.getX() + 4; x < grille.getRight(); x += 7)
    g.fillRect(static_cast<float>(x), static_cast<float>(grille.getY() + 3), 2.0f,
               static_cast<float>(grille.getHeight() - 6));
  g.setColour(kInkLight.withAlpha(0.16f));
  const int r = juce::jmin(grille.getWidth(), grille.getHeight()) / 4;
  g.drawEllipse(juce::Rectangle<int>(r * 2, r * 2)
                    .withCentre({grille.getCentreX() - r - 6, grille.getCentreY()})
                    .toFloat(),
                2.0f);
  g.drawEllipse(juce::Rectangle<int>(r * 2, r * 2)
                    .withCentre({grille.getCentreX() + r + 6, grille.getCentreY()})
                    .toFloat(),
                2.0f);
  g.setColour(kInkLight);
  g.setFont(Fonts::sans(15, true));
  g.drawText("Caixa", getLocalBounds().removeFromBottom(44).withTrimmedBottom(20),
             juce::Justification::centred, false);
  static const char* labels[5] = {"8x10", "4x10", "1x15", "DI", "IR"};
  const int sel = juce::roundToInt(voice_.normalised() * 4.0f);
  g.setFont(Fonts::sans(11, true));
  for (int i = 0; i < 5; ++i) {
    auto rct = voiceButtons_[static_cast<size_t>(i)];
    g.setColour(i == sel ? col(0xffc93a3a) : col(0xff33363e));
    g.fillRoundedRectangle(rct.toFloat(), 5.0f);
    g.setColour(kInkLight);
    g.drawText(labels[i], rct, juce::Justification::centred, false);
  }
  // Load-IR button + loaded file name (or the rejection message).
  g.setColour(col(0xff33363e));
  g.fillRoundedRectangle(loadIrButton_.toFloat(), 5.0f);
  g.setColour(kInkLight);
  g.setFont(Fonts::sans(10, true));
  g.drawText("Carregar IR", loadIrButton_, juce::Justification::centred, false);
  const juce::String irName = services_.backend.cabIrName();
  g.setFont(Fonts::mono(9));
  if (irError_.isNotEmpty()) {
    g.setColour(col(0xffe06c5a));
    g.drawText(irError_, juce::Rectangle<int>{8, getHeight() - 60, getWidth() - 16, 14},
               juce::Justification::centred, true);
  } else if (irName.isNotEmpty()) {
    g.setColour(kInkLight.withAlpha(0.75f));
    g.drawText("IR: " + irName, juce::Rectangle<int>{8, getHeight() - 60, getWidth() - 16, 14},
               juce::Justification::centred, true);
  }
  drawFootswitch(g, footswitch_, power_.boolValue(), col(0xff37d67a));
}
void PedalboardView::CabBlock::resized() {
  const int y = getHeight() - 118;
  for (int i = 0; i < 5; ++i)
    voiceButtons_[static_cast<size_t>(i)] = {10 + i * 50, y, 46, 24};
  mic_->setBounds(24, y + 34, 44, Knob::heightFor(36));
  level_->setBounds(84, y + 34, 44, Knob::heightFor(36));
  loadIrButton_ = {140, y + 40, 72, 24};
  footswitch_ = {getWidth() - 48, y + 40, 30, 30};
}
void PedalboardView::CabBlock::openIrChooser() {
  irChooser_ = std::make_unique<juce::FileChooser>("Carregar IR da caixa (.wav)", juce::File{},
                                                   "*.wav;*.aif;*.aiff;*.flac");
  juce::Component::SafePointer<CabBlock> self(this);
  irChooser_->launchAsync(juce::FileBrowserComponent::openMode |
                              juce::FileBrowserComponent::canSelectFiles,
                          [self](const juce::FileChooser& chooser) {
                            if (self == nullptr)
                              return;
                            const auto file = chooser.getResult();
                            if (file == juce::File{})
                              return;
                            const juce::var result = self->services_.backend.loadCabIr(file);
                            self->irError_ = result.getProperty("error", "").toString();
                            self->repaint();
                          });
}
void PedalboardView::CabBlock::mouseDown(const juce::MouseEvent& e) {
  if (footswitch_.contains(e.getPosition())) {
    power_.set(!power_.boolValue());
    repaint();
    return;
  }
  if (loadIrButton_.contains(e.getPosition())) {
    openIrChooser();
    return;
  }
  for (int i = 0; i < 5; ++i) {
    if (!voiceButtons_[static_cast<size_t>(i)].contains(e.getPosition()))
      continue;
    // IR voice with nothing loaded yet: go straight to the chooser.
    if (i == 4 && services_.backend.cabIrName().isEmpty()) {
      openIrChooser();
      return;
    }
    irError_.clear();
    voice_.set(static_cast<float>(i) / 4.0f);
  }
}

// -------------------------------------------------------------------- board
PedalboardView::PedalboardView(Services& services)
    : services_(services), chain_(services), amp_(services, chain_), cab_(services),
      boardOrder_(services.backend, "bassBoardOrder") {
  using namespace bassboard;
  auto makeKnobs = [](std::initializer_list<KnobSpec> specs) {
    return std::vector<KnobSpec>(specs);
  };
  pedals_[kComp] = std::make_unique<Pedal>(
      services, kComp, "Compressor", "nivelador", kCompBody, kInkLight, "bassCompOn",
      makeKnobs({{"bassCompThreshold", "Thresh", &scales::compThresholdDb(),
                  static_cast<float>(scales::compThresholdDb().fromDisplay(-18)),
                  help::Key::bassComp},
                 {"bassCompRatio", "Ratio", &scales::compRatio(),
                  static_cast<float>(scales::compRatio().fromDisplay(3)),
                  help::Key::bassCompRatio},
                 {"bassCompMix", "Mix", &scales::percent(), 0.85f, help::Key::bassCompMix}}),
      std::make_unique<BassCompDeckPanel>(services));
  pedals_[kOctaver] = std::make_unique<Pedal>(
      services, kOctaver, "Sub Oitava", "oitavador analogico", kOctBody, kInkLight, "bassOctOn",
      makeKnobs({{"bassOctDirect", "Direct", &scales::percent(), 0.75f, help::Key::bassOct},
                 {"bassOct1", "Oct 1", &scales::percent(), 0.6f, help::Key::bassOct},
                 {"bassOct2", "Oct 2", &scales::percent(), 0.25f, help::Key::bassOct}}),
      nullptr);
  pedals_[kSynth] = std::make_unique<Pedal>(
      services, kSynth, "Bass Synth", "sintetizador", kSynthBody, kInkLight, "bassSynthOn",
      std::vector<std::pair<const char*, const char*>>{
          {"bassSynthTrigger", "Trig"}, {"bassSynthSub", "Sub"}, {"bassSynthGuitar", "Gtr"},
          {"bassSynthOctave", "Oct"},   {"bassSynthSquare", "Sq"}, {"bassSynthAttack", "Atk"},
          {"bassSynthResonance", "Res"}, {"bassSynthStart", "Start"}, {"bassSynthStop", "Stop"},
          {"bassSynthRate", "Rate"}});
  pedals_[kDrive] = std::make_unique<Pedal>(
      services, kDrive, "Empurrao", "drive vintage", kDriveBody, kInkDark, "bassDriveOn",
      makeKnobs({{"bassDrive", "Gain", &scales::driveAmt(), 0.3f, help::Key::bassDrive},
                 {"bassDriveBoost", "Boost", &scales::driveBoostDb(), 0.0f,
                  help::Key::bassDriveBoost},
                 {"bassDriveLimiter", "Limiter", &scales::driveAmt(), 0.4f,
                  help::Key::bassDriveLimiter}}),
      std::make_unique<BassDriveDeckPanel>(services));
  pedals_[kPreamp] = std::make_unique<Pedal>(
      services, kPreamp, "Tom Forte", "preamp", kPreampBody, kInkLight, "bassPreampOn",
      makeKnobs({{"bassPreampGain", "Gain", &scales::driveAmt(), 0.5f, help::Key::bassPreamp},
                 {"bassPreampBass", "Bass", &scales::preampEqDb(), 0.5f,
                  help::Key::bassPreampBass, true},
                 {"bassPreampMidFreq", "Mid Freq", &scales::preampMidFreqHz(),
                  static_cast<float>(scales::preampMidFreqHz().fromDisplay(400)),
                  help::Key::bassPreampMidFreq},
                 {"bassPreampMid", "Mid", &scales::preampMidDb(), 0.5f, help::Key::bassPreampMid,
                  true},
                 {"bassPreampTreble", "Treble", &scales::preampEqDb(), 0.5f,
                  help::Key::bassPreampTreble, true},
                 {"bassPreampMaster", "Master", &scales::driveAmt(), 0.5f,
                  help::Key::bassPreampMaster}}),
      std::make_unique<BassPreampDeckPanel>(services), "bassPreampAgs", "AGS");

  addAndMakeVisible(amp_);
  addAndMakeVisible(cab_);
  addAndMakeVisible(tuner_);
  tuner_.onClick = [this] {
    if (onOpenTuner)
      onOpenTuner();
  };
  for (auto& pedal : pedals_) {
    addAndMakeVisible(*pedal);
    pedal->onDragMove = [this](Pedal& p, juce::Point<int> centre) { pedalDragged(p, centre); };
    pedal->onDragEnd = [this](Pedal& p) { pedalDropped(p); };
  }
  boardOrder_.onChange = [this] {
    layoutPedals(false);
    repaint();
  };
}
PedalboardView::~PedalboardView() = default;

std::array<int, bassboard::kCount> PedalboardView::currentOrder() const {
  return bassboard::decode(juce::roundToInt(boardOrder_.normalised() * (bassboard::kPermutations - 1)));
}

void PedalboardView::layoutPedals(bool) {
  const auto order = currentOrder();
  for (int slot = 0; slot < bassboard::kCount; ++slot)
    pedals_[static_cast<size_t>(order[static_cast<size_t>(slot)])]->setBounds(
        slots_[static_cast<size_t>(slot)]);
}

void PedalboardView::pedalDragged(Pedal&, juce::Point<int> centre) {
  int best = -1;
  int bestDist = 1 << 30;
  for (int slot = 0; slot < bassboard::kCount; ++slot) {
    const int d = centre.getDistanceSquaredFrom(slots_[static_cast<size_t>(slot)].getCentre());
    if (d < bestDist) {
      bestDist = d;
      best = slot;
    }
  }
  if (best != dragSlotHighlight_) {
    dragSlotHighlight_ = best;
    repaint();
  }
}

void PedalboardView::pedalDropped(Pedal& pedal) {
  auto order = currentOrder();
  int from = 0;
  for (int slot = 0; slot < bassboard::kCount; ++slot)
    if (order[static_cast<size_t>(slot)] == pedal.pedalId())
      from = slot;
  const int to = dragSlotHighlight_ >= 0 ? dragSlotHighlight_ : from;
  dragSlotHighlight_ = -1;
  if (to != from) {
    std::vector<int> list(order.begin(), order.end());
    list.erase(list.begin() + from);
    list.insert(list.begin() + to, pedal.pedalId());
    std::array<int, bassboard::kCount> next{};
    std::copy(list.begin(), list.end(), next.begin());
    boardOrder_.set(static_cast<float>(bassboard::encode(next)) /
                    static_cast<float>(bassboard::kPermutations - 1));
  }
  layoutPedals(false);
  repaint();
}

void PedalboardView::paint(juce::Graphics& g) {
  // Wood frame.
  juce::ColourGradient wood(col(0xffa9743f), 0, 0, col(0xff7d5228), 0,
                            static_cast<float>(getHeight()), false);
  g.setGradientFill(wood);
  g.fillRect(getLocalBounds());
  g.setColour(col(0xff5d3d1e).withAlpha(0.5f));
  for (int i = 0; i < 26; ++i) {
    const float y = (i * 37 % juce::jmax(1, getHeight())) + 4.0f;
    g.fillRect(0.0f, y, static_cast<float>(getWidth()), 1.0f);
  }
  // Carpet + rails.
  auto inner = getLocalBounds().reduced(14);
  g.setColour(col(0xff232428));
  g.fillRoundedRectangle(inner.toFloat(), 8.0f);
  for (int row = 0; row < 4; ++row) {
    auto rail = inner.reduced(10, 0);
    rail = rail.withY(inner.getY() + 18 + row * 128).withHeight(34);
    g.setColour(col(0xff3a3c42));
    g.fillRoundedRectangle(rail.toFloat(), 8.0f);
    g.setColour(col(0xff17181c));
    for (int x = rail.getX() + 26; x < rail.getRight() - 20; x += 74)
      g.fillRoundedRectangle(
          juce::Rectangle<float>(46, 12).withCentre({static_cast<float>(x),
                                                     static_cast<float>(rail.getCentreY())}),
          6.0f);
  }
  // Brand on the frame.
  g.setColour(col(0xfff5e8d5));
  g.setFont(Fonts::sans(13, true));
  g.drawText("WORSHIP STATION", juce::Rectangle<int>{0, getHeight() - 14, getWidth(), 13},
             juce::Justification::centred, false);
  // IN / OUT.
  g.setFont(Fonts::mono(11, true));
  g.drawText("IN", juce::Rectangle<int>{2, slots_[0].getCentreY() - 8, 30, 16}, juce::Justification::centred, false);
  g.drawText("OUT", juce::Rectangle<int>{getWidth() - 34, 60, 32, 16}, juce::Justification::centred, false);

  // Patch cables: tuner -> slots in order -> amp -> cab.
  auto cable = [&](juce::Point<int> a, juce::Point<int> b) {
    juce::Path p;
    p.startNewSubPath(a.toFloat());
    const float sag = 26.0f;
    p.cubicTo(a.x + 30.0f, a.y + sag, b.x - 30.0f, b.y + sag, static_cast<float>(b.x),
              static_cast<float>(b.y));
    g.setColour(juce::Colours::black.withAlpha(0.75f));
    g.strokePath(p, juce::PathStrokeType(4.0f, juce::PathStrokeType::curved,
                                         juce::PathStrokeType::rounded));
    g.setColour(col(0xffc8c8ce));
    g.fillEllipse(juce::Rectangle<float>(9, 9).withCentre(a.toFloat()));
    g.fillEllipse(juce::Rectangle<float>(9, 9).withCentre(b.toFloat()));
  };
  const auto order = currentOrder();
  juce::Point<int> prev{tuner_.getRight() - 4, tuner_.getY() + 40};
  for (int slot = 0; slot < bassboard::kCount; ++slot) {
    auto bounds = slots_[static_cast<size_t>(slot)];
    cable(prev, {bounds.getX() + 4, bounds.getY() + 40});
    prev = {bounds.getRight() - 4, bounds.getY() + 40};
    (void)order;
  }
  cable(prev, {amp_.getX() + 30, amp_.getBottom() - 6});
  cable({amp_.getRight() - 6, amp_.getY() + 60}, {cab_.getX() + 6, cab_.getY() + 60});

  if (dragSlotHighlight_ >= 0) {
    g.setColour(col(0xff37d67a).withAlpha(0.8f));
    g.drawRoundedRectangle(slots_[static_cast<size_t>(dragSlotHighlight_)].toFloat().expanded(3),
                           12.0f, 2.5f);
  }
}

void PedalboardView::resized() {
  auto inner = getLocalBounds().reduced(22, 20);
  // Top row: amp (wide) + cabinet.
  auto top = inner.removeFromTop(252);
  cab_.setBounds(top.removeFromRight(272));
  top.removeFromRight(14);
  amp_.setBounds(top);
  inner.removeFromTop(14);
  // Bottom row: tuner fixed at input, then the five rearrangeable slots.
  auto bottom = inner;
  tuner_.setBounds(bottom.removeFromLeft(116));
  bottom.removeFromLeft(12);
  const int gap = 12;
  const int slotW = (bottom.getWidth() - gap * (bassboard::kCount - 1)) / bassboard::kCount;
  for (int slot = 0; slot < bassboard::kCount; ++slot) {
    slots_[static_cast<size_t>(slot)] = {bottom.getX() + slot * (slotW + gap), bottom.getY(),
                                         slotW, bottom.getHeight()};
  }
  layoutPedals(false);
}

}  // namespace t3k::ui
