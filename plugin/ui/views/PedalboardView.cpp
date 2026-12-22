#include "PedalboardView.h"

#include "core/Fonts.h"
#include "core/Paint.h"
#include "core/Theme.h"
#include "widgets/SecondaryPress.h"

namespace t3k::ui {

namespace {

juce::Colour col(uint32_t rgb) { return juce::Colour(rgb); }

// Pedal palette: evoke the references, own names (see FASE2.md).
const juce::Colour kCompBody = col(0xff7d8fa3);     // blue-grey metal (M87-like)
const juce::Colour kOctBody = col(0xff5a2d1c);      // Boss-compact brown
const juce::Colour kSynthBody = col(0xff1d1f24);    // black wide box
const juce::Colour kDriveBody = col(0xffe8b71c);    // golden yellow (BASS-X-like)
const juce::Colour kPreampBody = col(0xff17181c);   // black preamp
const juce::Colour kEqBody = col(0xff4a4d52);       // graphite graphic-EQ pedal
const juce::Colour kRatBody = col(0xff101012);      // wide black box (RAT-like)
const juce::Colour kInkLight = col(0xfff5f2ea);
const juce::Colour kInkDark = col(0xff1c1a14);

void drawPedalBody(juce::Graphics& g, juce::Rectangle<int> bounds, juce::Colour body,
                   juce::Colour ink, const juce::String& title, const juce::String& subtitle) {
  auto box = bounds.toFloat();
  // Layered soft shadow (skeuomorphic depth, phase-4 art pass).
  for (int i = 6; i >= 1; --i) {
    g.setColour(juce::Colours::black.withAlpha(0.10f));
    g.fillRoundedRectangle(box.translated(0, (float)i * 1.6f).expanded((float)i * 0.7f), 12.0f);
  }
  juce::ColourGradient grad(body.brighter(0.12f), box.getX(), box.getY(), body.darker(0.18f),
                            box.getX(), box.getBottom(), false);
  g.setGradientFill(grad);
  g.fillRoundedRectangle(box, 10.0f);
  g.setColour(ink.withAlpha(0.25f));
  g.drawRoundedRectangle(box.reduced(0.5f), 10.0f, 1.0f);
  // Bevel: light top edge, dark bottom edge; worn paint specks on edges.
  g.setColour(juce::Colours::white.withAlpha(0.22f));
  g.drawLine(box.getX() + 8, box.getY() + 1.5f, box.getRight() - 8, box.getY() + 1.5f, 2.0f);
  g.setColour(juce::Colours::black.withAlpha(0.35f));
  g.drawLine(box.getX() + 8, box.getBottom() - 1.5f, box.getRight() - 8, box.getBottom() - 1.5f,
             2.5f);
  {
    juce::Random wear(777);
    g.setColour(juce::Colours::white.withAlpha(0.13f));
    for (int i = 0; i < 42; ++i) {
      const float x = box.getX() + wear.nextFloat() * box.getWidth();
      const float y = wear.nextBool() ? box.getY() + wear.nextFloat() * 5.0f
                                     : box.getBottom() - wear.nextFloat() * 5.0f;
      g.fillRect(x, y, 1.0f + wear.nextFloat() * 3.0f, 1.2f);
    }
  }
  // Corner screws with slots and a metal gradient.
  for (auto p : {box.getTopLeft(), box.getTopRight(), box.getBottomLeft(), box.getBottomRight()}) {
    const float cx = p.x + (p.x == box.getX() ? 9.0f : -9.0f);
    const float cy = p.y + (p.y == box.getY() ? 9.0f : -9.0f);
    juce::ColourGradient screw(col(0xffe8e8ec), cx - 3, cy - 3, col(0xff7a7a82), cx + 3, cy + 3,
                               false);
    g.setGradientFill(screw);
    g.fillEllipse(cx - 3.5f, cy - 3.5f, 7.0f, 7.0f);
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.drawLine(cx - 2.4f, cy, cx + 2.4f, cy, 1.2f);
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

// Painted-metal texture: fine speckle + edge wear, generic (no artwork).
void drawMetalTexture(juce::Graphics& g, juce::Rectangle<int> bounds, juce::Colour ink) {
  juce::Random rng(12345);
  g.setColour(ink.withAlpha(0.05f));
  for (int i = 0; i < 260; ++i)
    g.fillRect(bounds.getX() + rng.nextFloat() * bounds.getWidth(),
               bounds.getY() + rng.nextFloat() * bounds.getHeight(), 1.4f, 1.4f);
  g.setColour(juce::Colours::white.withAlpha(0.10f));
  g.drawLine((float)bounds.getX() + 6, (float)bounds.getY() + 2,
             (float)bounds.getRight() - 6, (float)bounds.getY() + 2, 1.5f);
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
                                         juce::Colour ink, bool bipolar)
    : binding_(backend, paramId), label_(std::move(label)), ink_(ink), bipolar_(bipolar) {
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
  if (bipolar_) {  // centre detent line + LED dot at centre (graphic EQ)
    const float cy = (top + bottom) * 0.5f;
    g.setColour(col(0xff37d67a).withAlpha(0.85f));
    g.fillEllipse(cx - 2.5f, cy - 2.5f, 5.0f, 5.0f);
    g.setColour(ink_.withAlpha(0.6f));
    g.fillRect(static_cast<float>(cx - 8), cy, 16.0f, 1.0f);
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
                             juce::String secondSwitchLabel, PedalStyle style)
    : services_(services), pedalId_(pedalId), title_(std::move(title)),
      subtitle_(std::move(subtitle)), body_(body), ink_(ink),
      power_(services.backend, powerParamId), secondSwitchLabel_(std::move(secondSwitchLabel)),
      deck_(std::move(deck)), style_(style) {
  if (style_ == PedalStyle::mxrComp)
    startTimerHz(24);  // GR LED row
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
                             std::vector<std::pair<const char*, const char*>> sliders,
                             PedalStyle style, bool bipolarSliders)
    : services_(services), pedalId_(pedalId), title_(std::move(title)),
      subtitle_(std::move(subtitle)), body_(body), ink_(ink),
      power_(services.backend, powerParamId), style_(style) {
  for (const auto& [paramId, label] : sliders) {
    sliders_.push_back(
        std::make_unique<ParamSlider>(services.backend, paramId, label, ink_, bipolarSliders));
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
  drawMetalTexture(g, getLocalBounds().reduced(3), ink_);
  if (style_ == PedalStyle::bossCompact) {
    // Big rubber treadle plate over the lower half, like the compact
    // reference: dark rubber pad with grip ribs and a thumb screw.
    auto treadle = getLocalBounds().reduced(10, 0);
    treadle = treadle.withTop(getHeight() - 118).withTrimmedBottom(46);
    g.setColour(col(0xff241a14));
    g.fillRoundedRectangle(treadle.toFloat(), 6.0f);
    g.setColour(col(0xff3a2a20));
    for (int y = treadle.getY() + 6; y < treadle.getBottom() - 4; y += 7)
      g.fillRect(treadle.getX() + 8.0f, (float)y, treadle.getWidth() - 16.0f, 2.5f);
    g.setColour(col(0xffc8c8ce));
    g.fillEllipse(juce::Rectangle<float>(12, 12).withCentre(
        {(float)treadle.getCentreX(), (float)treadle.getY() + 10}));
  }
  if (style_ == PedalStyle::mxrComp) {
    // 10-LED gain-reduction row, live from the DSP.
    const float gr = services_.backend.compGainReductionDb();  // <= 0
    const int lit = power_.boolValue()
                        ? juce::jlimit(0, 10, (int)std::lround(-gr / 2.0f))
                        : 0;
    const int y = 64;
    const int totalW = getWidth() - 24;
    for (int i = 0; i < 10; ++i) {
      const int x = 12 + totalW * i / 10;
      const juce::Colour led = i < 6 ? col(0xff37d67a) : i < 8 ? col(0xfff2c230) : col(0xffc93a3a);
      if (i < lit) {
        g.setColour(led.withAlpha(0.35f));
        g.fillEllipse(x - 2.0f, y - 2.0f, 11.0f, 11.0f);
      }
      g.setColour(i < lit ? led : led.darker(0.8f).withAlpha(0.45f));
      g.fillEllipse((float)x, (float)y, 7.0f, 7.0f);
    }
    g.setColour(ink_.withAlpha(0.8f));
    g.setFont(Fonts::mono(8));
    g.drawText("GAIN REDUCTION", juce::Rectangle<int>{0, y + 10, getWidth(), 10},
               juce::Justification::centred, false);
  }
  if (style_ == PedalStyle::bassX) {
    // Black racing stripe like the golden reference drive.
    g.setColour(col(0xff141414).withAlpha(0.85f));
    g.fillRect(0, getHeight() - 52, getWidth(), 5);
  }
  if (!sliders_.empty() && style_ == PedalStyle::ehxSynth) {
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
    const juce::Colour led = style_ == PedalStyle::bossCompact   ? col(0xffd93a2a)   // red
                             : style_ == PedalStyle::mxrComp     ? col(0xff3a8fd9)   // blue
                             : style_ == PedalStyle::graphicEq || style_ == PedalStyle::ratBlack ? col(0xffd93a2a)
                                                                 : col(0xff37d67a);
    drawFootswitch(g, footswitch_, power_.boolValue(), led);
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
  if (style_ == PedalStyle::mxrComp)
    area.removeFromTop(30);  // GR LED row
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
  if (inShelf) {
    if (onShelfClick)
      onShelfClick(*this);
    return;
  }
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
  // Phase 4: the capture chain UI no longer lives squeezed inside this
  // block (it was cut off and unclickable). The block shows a compact
  // capture face; "Abrir captura" expands the full chain over the board.
  chain_.setVisible(false);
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
  drawMetalTexture(g, getLocalBounds().reduced(3), kInkLight);  // tolex speckle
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
  if (!classic) {
    // Compact capture face: big button into the full chain screen.
    g.setColour(col(0xff0c0d10));
    auto face = getLocalBounds().reduced(16, 0).withTop(56).withTrimmedBottom(64);
    g.fillRoundedRectangle(face.toFloat(), 8.0f);
    g.setColour(kInkLight.withAlpha(0.14f));
    for (int x = face.getX() + 4; x < face.getRight(); x += 7)
      g.fillRect((float)x, (float)face.getY() + 3, 2.0f, (float)face.getHeight() - 6);
    g.setColour(kInkLight);
    g.setFont(Fonts::sans(15, true));
    g.drawText("Captura de amplificador", face.withTrimmedBottom(44),
               juce::Justification::centred, false);
    g.setFont(Fonts::mono(10));
    g.setColour(kInkLight.withAlpha(0.7f));
    g.drawText("BUSCAR / TROCAR CAPTURA, EQ E CADEIA COMPLETA",
               face.withTrimmedTop(face.getHeight() / 2 - 6).withHeight(16),
               juce::Justification::centred, false);
    g.setColour(col(0xffc93a3a));
    g.fillRoundedRectangle(openCapture_.toFloat(), 6.0f);
    g.setColour(kInkLight);
    g.setFont(Fonts::sans(13, true));
    g.drawText("Abrir captura", openCapture_, juce::Justification::centred, false);
  }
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
  openCapture_ = {getWidth() / 2 - 90, getHeight() - 58, 180, 32};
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
  if (source_.normalised() <= 0.5f && openCapture_.contains(e.getPosition())) {
    if (onOpenCapture)
      onOpenCapture();
  } else if (captureButton_.contains(e.getPosition()))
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
  grille.removeFromBottom(148);
  g.setColour(col(0xff17181a));
  g.fillRoundedRectangle(grille.toFloat(), 6.0f);
  // Speaker cones behind the cloth: radial shading + dust cap.
  const int r = juce::jmin(grille.getWidth(), grille.getHeight()) / 4;
  for (int side = -1; side <= 1; side += 2) {
    const juce::Point<float> c{(float)(grille.getCentreX() + side * (r + 6)),
                               (float)grille.getCentreY()};
    juce::ColourGradient cone(col(0xff3d3f45), c.x - r * 0.3f, c.y - r * 0.3f, col(0xff0a0a0c),
                              c.x + r, c.y + r, true);
    g.setGradientFill(cone);
    g.fillEllipse(juce::Rectangle<float>(r * 2.0f, r * 2.0f).withCentre(c));
    g.setColour(juce::Colours::black.withAlpha(0.5f));
    g.drawEllipse(juce::Rectangle<float>(r * 2.0f, r * 2.0f).withCentre(c), 3.0f);
    juce::ColourGradient cap(col(0xff55575e), c.x - r * 0.15f, c.y - r * 0.15f, col(0xff17181a),
                             c.x + r * 0.4f, c.y + r * 0.4f, true);
    g.setGradientFill(cap);
    g.fillEllipse(juce::Rectangle<float>(r * 0.72f, r * 0.72f).withCentre(c));
  }
  // Woven grille cloth over the speakers.
  g.setColour(kInkLight.withAlpha(0.07f));
  for (int x = grille.getX() + 2; x < grille.getRight(); x += 4)
    g.fillRect(static_cast<float>(x), static_cast<float>(grille.getY() + 2), 1.4f,
               static_cast<float>(grille.getHeight() - 4));
  g.setColour(juce::Colours::black.withAlpha(0.16f));
  for (int y = grille.getY() + 2; y < grille.getBottom(); y += 4)
    g.fillRect(static_cast<float>(grille.getX() + 2), static_cast<float>(y),
               static_cast<float>(grille.getWidth() - 4), 1.2f);
  g.setColour(kInkLight);
  g.setFont(Fonts::sans(15, true));
  g.drawText("Caixa", getLocalBounds().removeFromBottom(44).withTrimmedBottom(20),
             juce::Justification::centred, false);
  // Display order vs parameter indices (Italiana appended as index 5 for
  // session compatibility): Geladeira, DB, Italiana, 1x15, DI, IR.
  static const char* labels[6] = {"Geladeira 8x10", "DB 4x10", "Italiana 4x10",
                                  "1x15",          "DI",     "IR"};
  static const int voiceIdx[6] = {0, 1, 5, 2, 3, 4};
  const int selVoice = juce::roundToInt(voice_.normalised() * 5.0f);
  g.setFont(Fonts::sans(10, true));
  for (int i = 0; i < 6; ++i) {
    auto rct = voiceButtons_[static_cast<size_t>(i)];
    g.setColour(voiceIdx[i] == selVoice ? col(0xffc93a3a) : col(0xff33363e));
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
  const int y = getHeight() - 148;
  const int bw = (getWidth() - 28) / 3;
  for (int i = 0; i < 6; ++i)
    voiceButtons_[static_cast<size_t>(i)] = {10 + (i % 3) * (bw + 4), y + (i / 3) * 28, bw, 24};
  mic_->setBounds(18, y + 62, 44, Knob::heightFor(36));
  level_->setBounds(74, y + 62, 44, Knob::heightFor(36));
  loadIrButton_ = {128, y + 70, 76, 24};
  footswitch_ = {getWidth() - 46, y + 68, 30, 30};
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
  static const int voiceIdx[6] = {0, 1, 5, 2, 3, 4};
  for (int i = 0; i < 6; ++i) {
    if (!voiceButtons_[static_cast<size_t>(i)].contains(e.getPosition()))
      continue;
    const int idx = voiceIdx[i];
    if (idx == 4 && services_.backend.cabIrName().isEmpty()) {
      openIrChooser();
      return;
    }
    irError_.clear();
    voice_.set(static_cast<float>(idx) / 5.0f);
  }
}

// -------------------------------------------------------------------- board
PedalboardView::PedalboardView(Services& services)
    : services_(services), chain_(services), amp_(services, chain_), cab_(services),
      boardOrder_(services.backend, "bassBoardOrder"),
      boardActive_(services.backend, "bassBoardActive") {
  using namespace bassboard;
  auto makeKnobs = [](std::initializer_list<KnobSpec> specs) {
    return std::vector<KnobSpec>(specs);
  };
  pedals_[kComp] = std::make_unique<Pedal>(
      services, kComp, "Compressor", "estudio", kCompBody, kInkDark, "bassCompOn",
      makeKnobs({{"bassCompInput", "Input", &scales::compInOutDb(), 0.5f, help::Key::bassComp,
                  true},
                 {"bassCompOutput", "Output", &scales::compInOutDb(), 0.5f,
                  help::Key::bassCompMakeup, true},
                 {"bassCompAttackUs", "Attack", &scales::compAttackUs(),
                  static_cast<float>(scales::compAttackUs().fromDisplay(200)),
                  help::Key::bassCompAttack},
                 {"bassCompReleaseMs", "Release", &scales::compReleaseMs4(),
                  static_cast<float>(scales::compReleaseMs4().fromDisplay(200)),
                  help::Key::bassCompRelease},
                 {"bassCompRatioIdx", "Ratio", &scales::compRatioSteps(), 0.0f,
                  help::Key::bassCompRatio}}),
      nullptr, nullptr, juce::String(), PedalStyle::mxrComp);
  pedals_[kOctaver] = std::make_unique<Pedal>(
      services, kOctaver, "Sub Oitava", "oitavador", kOctBody, kInkLight, "bassOctOn",
      makeKnobs({{"bassOctDirect", "Direct", &scales::percent(), 0.75f, help::Key::bassOct},
                 {"bassOct1", "Oct 1", &scales::percent(), 0.6f, help::Key::bassOct},
                 {"bassOct2", "Control", &scales::percent(), 0.25f, help::Key::bassOct},
                 {"bassOctMode", "Mode", &scales::octModeSteps(), 0.5f, help::Key::bassOct}}),
      nullptr, nullptr, juce::String(), PedalStyle::bossCompact);
  pedals_[kSynth] = std::make_unique<Pedal>(
      services, kSynth, "Bass Synth", "sintetizador", kSynthBody, kInkLight, "bassSynthOn",
      std::vector<std::pair<const char*, const char*>>{
          {"bassSynthTrigger", "Trig"}, {"bassSynthSub", "Sub"}, {"bassSynthGuitar", "Gtr"},
          {"bassSynthOctave", "Oct"},   {"bassSynthSquare", "Sq"}, {"bassSynthAttack", "Atk"},
          {"bassSynthResonance", "Res"}, {"bassSynthStart", "Start"}, {"bassSynthStop", "Stop"},
          {"bassSynthRate", "Rate"}},
      PedalStyle::ehxSynth);
  pedals_[kDrive] = std::make_unique<Pedal>(
      services, kDrive, "Empurrao", "drive vintage", kDriveBody, kInkDark, "bassDriveOn",
      makeKnobs({{"bassDrive", "Gain", &scales::driveAmt(), 0.3f, help::Key::bassDrive},
                 {"bassDriveBoost", "Boost", &scales::driveBoostDb(), 0.0f,
                  help::Key::bassDriveBoost},
                 {"bassDriveLimiter", "Limiter", &scales::driveAmt(), 0.4f,
                  help::Key::bassDriveLimiter}}),
      std::make_unique<BassDriveDeckPanel>(services), nullptr, juce::String(), PedalStyle::bassX);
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
      std::make_unique<BassPreampDeckPanel>(services), "bassPreampAgs", "AGS",
      PedalStyle::toneHammer);
  pedals_[kEq] = std::make_unique<Pedal>(
      services, kEq, "Equalizador", "grafico 8 bandas", kEqBody, kInkLight, "bassEqOn",
      std::vector<std::pair<const char*, const char*>>{
          {"bassEqBand1", "50"},   {"bassEqBand2", "100"},  {"bassEqBand3", "200"},
          {"bassEqBand4", "400"},  {"bassEqBand5", "800"},  {"bassEqBand6", "1.6k"},
          {"bassEqBand7", "3.2k"}, {"bassEqBand8", "6.4k"}},
      PedalStyle::graphicEq, true);

  pedals_[kRat] = std::make_unique<Pedal>(
      services, kRat, "Roedor", "distorcao", kRatBody, kInkLight, "bassRatOn",
      makeKnobs({{"bassRatDistortion", "Distortion", &scales::percent(), 0.4f,
                  help::Key::bassDrive},
                 {"bassRatFilter", "Filter", &scales::percent(), 0.5f, help::Key::bassDrive},
                 {"bassRatVolume", "Volume", &scales::percent(), 0.6f, help::Key::bassDrive}}),
      nullptr, nullptr, juce::String(), PedalStyle::ratBlack);
  amp_.onOpenCapture = [this] { openCaptureOverlay(); };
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
  boardActive_.onChange = [this] {
    resized();
    repaint();
  };
  for (auto& pedal : pedals_)
    pedal->onShelfClick = [this](Pedal& p) { setPedalActive(p.pedalId(), true); };
}
PedalboardView::~PedalboardView() = default;

std::array<int, bassboard::kCount> PedalboardView::currentOrder() const {
  return bassboard::decode(juce::roundToInt(boardOrder_.normalised() * (bassboard::kPermutations - 1)));
}

int PedalboardView::activeMask() const {
  return juce::jlimit(0, 127, juce::roundToInt(boardActive_.normalised() * 127.0f));
}
void PedalboardView::setPedalActive(int pedalId, bool active) {
  int mask = activeMask();
  mask = active ? (mask | (1 << pedalId)) : (mask & ~(1 << pedalId));
  boardActive_.set(static_cast<float>(mask) / 127.0f);
  resized();
  repaint();
}

void PedalboardView::layoutPedals(bool) {
  // Chain row: only active pedals, in board order, centred with room to
  // breathe. Shelf row (bottom): inactive pedals, smaller, click to add.
  const auto order = currentOrder();
  const int mask = activeMask();
  std::vector<int> active, shelf;
  for (int pedal : order)
    (mask & (1 << pedal) ? active : shelf).push_back(pedal);
  auto chainArea = slots_[0].getUnion(slots_[bassboard::kCount - 1]);
  const int gap = 14;
  const int n = juce::jmax(1, (int)active.size());
  const int slotW = juce::jmin(168, (chainArea.getWidth() - gap * (n - 1)) / n);
  const int totalW = slotW * (int)active.size() + gap * juce::jmax(0, (int)active.size() - 1);
  int x = chainArea.getCentreX() - totalW / 2;
  for (int i = 0; i < bassboard::kCount; ++i)
    slots_[static_cast<size_t>(i)] = {};
  for (size_t i = 0; i < active.size(); ++i) {
    auto& pedal = pedals_[static_cast<size_t>(active[i])];
    pedal->inShelf = false;
    pedal->setVisible(true);
    juce::Rectangle<int> r{x, chainArea.getY(), slotW, chainArea.getHeight()};
    slots_[static_cast<size_t>(i)] = r;
    pedal->setBounds(r);
    x += slotW + gap;
  }
  // Shelf: compact pedals along the bottom strip.
  const int shelfH = shelfArea_.getHeight();
  const int shelfW = shelf.empty() ? 0 : juce::jmin(150, shelfArea_.getWidth() / (int)shelf.size());
  int sx = shelfArea_.getCentreX() - shelfW * (int)shelf.size() / 2;
  for (int pedalId : shelf) {
    auto& pedal = pedals_[static_cast<size_t>(pedalId)];
    pedal->inShelf = true;
    pedal->setVisible(true);
    pedal->setBounds(sx, shelfArea_.getY(), shelfW - 8, shelfH);
    sx += shelfW;
  }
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
  // Dragged down into the shelf strip: remove from the chain.
  if (pedal.getBounds().getCentreY() > shelfArea_.getY() - 10) {
    dragSlotHighlight_ = -1;
    setPedalActive(pedal.pedalId(), false);
    return;
  }
  auto order = currentOrder();
  int from = 0;
  for (int slot = 0; slot < bassboard::kCount; ++slot)
    if (order[static_cast<size_t>(slot)] == pedal.pedalId())
      from = slot;
  // dragSlotHighlight_ is a position among ACTIVE pedals; translate to
  // the full permutation (shelf pedals keep their relative places).
  const int mask = activeMask();
  std::vector<int> activeList;
  for (int p : order)
    if (mask & (1 << p)) activeList.push_back(p);
  int fromActive = 0;
  for (size_t i = 0; i < activeList.size(); ++i)
    if (activeList[i] == pedal.pedalId()) fromActive = (int)i;
  const int toActive = dragSlotHighlight_ >= 0 ? dragSlotHighlight_ : fromActive;
  dragSlotHighlight_ = -1;
  if (toActive != fromActive) {
    activeList.erase(activeList.begin() + fromActive);
    activeList.insert(activeList.begin() + juce::jmin(toActive, (int)activeList.size()),
                      pedal.pedalId());
    std::vector<int> list;
    size_t ai = 0;
    for (int p : order)
      list.push_back((mask & (1 << p)) ? activeList[ai++] : p);
    std::array<int, bassboard::kCount> next{};
    std::copy(list.begin(), list.end(), next.begin());
    boardOrder_.set(static_cast<float>(bassboard::encode(next)) /
                    static_cast<float>(bassboard::kPermutations - 1));
  }
  layoutPedals(false);
  repaint();
}

void PedalboardView::openCaptureOverlay() {
  captureOverlayOpen_ = true;
  addAndMakeVisible(chain_);
  chain_.toFront(false);
  resized();
  repaint();
}
void PedalboardView::closeCaptureOverlay() {
  captureOverlayOpen_ = false;
  chain_.setVisible(false);
  resized();
  repaint();
}
void PedalboardView::paintOverChildren(juce::Graphics& g) {
  if (!captureOverlayOpen_)
    return;
  g.setColour(col(0xffc93a3a));
  g.fillRoundedRectangle(overlayClose_.toFloat(), 6.0f);
  g.setColour(kInkLight);
  g.setFont(Fonts::sans(12, true));
  g.drawText("Voltar a board", overlayClose_, juce::Justification::centred, false);
}
void PedalboardView::mouseDown(const juce::MouseEvent& e) {
  if (captureOverlayOpen_ && overlayClose_.contains(e.getPosition()))
    closeCaptureOverlay();
}

void PedalboardView::paint(juce::Graphics& g) {
  // Wooden pedalboard: vertical planks with procedural grain (phase-4
  // skeuomorphic pass, evoking the reference's realism, own artwork).
  {
    const int plankW = 118;
    juce::Random grain(4242);
    for (int x = 0; x < getWidth(); x += plankW) {
      const float tone = 0.92f + grain.nextFloat() * 0.16f;
      juce::ColourGradient plank(col(0xff8a5a33).brighter(tone - 1.0f), (float)x, 0,
                                 col(0xff6e4525).brighter(tone - 1.0f), (float)x,
                                 (float)getHeight(), false);
      g.setGradientFill(plank);
      g.fillRect(x, 0, plankW, getHeight());
      // Grain streaks.
      for (int i = 0; i < 26; ++i) {
        const float gx = x + 4 + grain.nextFloat() * (plankW - 8);
        g.setColour(col(0xff54351c).withAlpha(0.10f + grain.nextFloat() * 0.14f));
        juce::Path streak;
        streak.startNewSubPath(gx, 0);
        streak.cubicTo(gx + grain.nextFloat() * 6 - 3, getHeight() * 0.33f,
                       gx + grain.nextFloat() * 6 - 3, getHeight() * 0.66f, gx,
                       (float)getHeight());
        g.strokePath(streak, juce::PathStrokeType(0.8f + grain.nextFloat() * 1.4f));
      }
      // Plank seam + knot.
      g.setColour(juce::Colours::black.withAlpha(0.55f));
      g.fillRect((float)x, 0.0f, 2.0f, (float)getHeight());
      g.setColour(juce::Colours::white.withAlpha(0.08f));
      g.fillRect((float)x + 2, 0.0f, 1.0f, (float)getHeight());
      const float kx = x + 20 + grain.nextFloat() * (plankW - 40);
      const float ky = grain.nextFloat() * getHeight();
      for (int r = 7; r > 0; r -= 2) {
        g.setColour(col(0xff54351c).withAlpha(0.16f));
        g.drawEllipse(kx - r, ky - r * 0.7f, r * 2.0f, r * 1.4f, 1.0f);
      }
    }
    // Vignette.
    juce::ColourGradient vig(juce::Colours::transparentBlack, getWidth() / 2.0f,
                             getHeight() / 2.0f, juce::Colours::black.withAlpha(0.28f), 0, 0,
                             true);
    g.setGradientFill(vig);
    g.fillRect(getLocalBounds());
  }
  // Dark rails over the wood.
  auto inner = getLocalBounds().reduced(14);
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
  // Shelf strip label + divider.
  g.setColour(col(0xfff5e8d5).withAlpha(0.85f));
  g.setFont(Fonts::mono(10, true));
  g.drawText("PRATELEIRA - CLIQUE PARA ADICIONAR A CADEIA  |  ARRASTE PARA BAIXO PARA REMOVER",
             juce::Rectangle<int>{0, shelfArea_.getY() - 16, getWidth(), 14},
             juce::Justification::centred, false);
  const auto order = currentOrder();
  const int mask = activeMask();
  juce::Point<int> prev{tuner_.getRight() - 4, tuner_.getY() + 40};
  for (int pedalId : order) {
    if ((mask & (1 << pedalId)) == 0)
      continue;
    auto bounds = pedals_[static_cast<size_t>(pedalId)]->getBounds();
    cable(prev, {bounds.getX() + 4, bounds.getY() + 40});
    prev = {bounds.getRight() - 4, bounds.getY() + 40};
  }
  cable(prev, {amp_.getX() + 30, amp_.getBottom() - 6});
  cable({amp_.getRight() - 6, amp_.getY() + 60}, {cab_.getX() + 6, cab_.getY() + 60});

  if (dragSlotHighlight_ >= 0 && !slots_[static_cast<size_t>(dragSlotHighlight_)].isEmpty()) {
    g.setColour(col(0xff37d67a).withAlpha(0.8f));
    g.drawRoundedRectangle(slots_[static_cast<size_t>(dragSlotHighlight_)].toFloat().expanded(3),
                           12.0f, 2.5f);
  }
}

void PedalboardView::resized() {
  auto inner = getLocalBounds().reduced(22, 20);
  if (captureOverlayOpen_) {
    overlayClose_ = {getWidth() - 170, 24, 140, 30};
    chain_.setBounds(inner.withTrimmedTop(38));
    return;
  }
  // Top row: amp (wide) + cabinet.
  auto top = inner.removeFromTop(252);
  cab_.setBounds(top.removeFromRight(300));
  top.removeFromRight(14);
  amp_.setBounds(top);
  inner.removeFromTop(14);
  // Shelf strip at the very bottom; chain row above it with the tuner
  // fixed at the input. Only active pedals occupy the chain row.
  shelfArea_ = inner.removeFromBottom(118);
  inner.removeFromBottom(20);
  auto bottom = inner;
  tuner_.setBounds(bottom.removeFromLeft(104));
  bottom.removeFromLeft(12);
  for (int slot = 0; slot < bassboard::kCount; ++slot)
    slots_[static_cast<size_t>(slot)] = bottom;
  layoutPedals(false);
}

}  // namespace t3k::ui
