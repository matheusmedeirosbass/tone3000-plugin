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
                   juce::Colour ink, const juce::String& title, const juce::String&) {
  // Phase 5 (Presonus-Pedalboard climate Matheus chose): flat pedal
  // colour on a dark neutral board, upright enclosure, big name, no
  // descriptive subtitle legends anywhere.
  auto box = bounds.toFloat();
  g.setColour(juce::Colours::black.withAlpha(0.55f));
  g.fillRoundedRectangle(box.translated(0, 5).expanded(2), 10.0f);
  juce::ColourGradient grad(body.brighter(0.06f), box.getX(), box.getY(), body.darker(0.10f),
                            box.getX(), box.getBottom(), false);
  g.setGradientFill(grad);
  g.fillRoundedRectangle(box, 9.0f);
  g.setColour(ink.withAlpha(0.30f));
  g.drawRoundedRectangle(box.reduced(0.5f), 9.0f, 1.2f);
  g.setColour(juce::Colours::white.withAlpha(0.16f));
  g.drawLine(box.getX() + 8, box.getY() + 1.5f, box.getRight() - 8, box.getY() + 1.5f, 2.0f);
  // Corner screws.
  for (auto pt : {box.getTopLeft(), box.getTopRight(), box.getBottomLeft(), box.getBottomRight()}) {
    const float cx = pt.x + (pt.x == box.getX() ? 10.0f : -10.0f);
    const float cy = pt.y + (pt.y == box.getY() ? 10.0f : -10.0f);
    g.setColour(col(0xffc9c9cf));
    g.fillEllipse(cx - 3.5f, cy - 3.5f, 7.0f, 7.0f);
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.drawLine(cx - 2.4f, cy, cx + 2.4f, cy, 1.2f);
  }
  (void)title;
}

void drawPedalName(juce::Graphics& g, juce::Rectangle<int> bounds, juce::Colour ink,
                   const juce::String& title, float fontPx = 17.0f) {
  g.setColour(ink);
  g.setFont(Fonts::sans(fontPx, true));
  g.drawText(title, bounds, juce::Justification::centred, false);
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
  g.setFont(Fonts::mono(getWidth() >= 20 ? 8.0f : 7.0f));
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

// ------------------------------------------------------------- pedal knob
PedalboardView::PedalKnob::PedalKnob(Backend& backend, const KnobSpec& spec, juce::Colour ink)
    : binding_(backend, spec.paramId), label_(spec.label), scale_(spec.scale),
      defaultNorm_(spec.defaultNorm), bipolar_(spec.bipolar), ink_(ink) {
  binding_.onChange = [this] { repaint(); };
  setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
  tooltip_ = label_;
}
void PedalboardView::PedalKnob::paint(juce::Graphics& g) {
  auto area = getLocalBounds();
  auto labelArea = area.removeFromBottom(15);
  const int d = juce::jmin(area.getWidth() - 6, area.getHeight() - 2);
  auto face = juce::Rectangle<int>(d, d).withCentre(area.getCentre());
  // Tick arc.
  const float v = binding_.normalised();
  const float angle = (v - 0.5f) * 270.0f;  // degrees from noon
  g.setColour(ink_.withAlpha(0.55f));
  for (int i = 0; i <= 10; ++i) {
    const float a = juce::degreesToRadians(-135.0f + i * 27.0f);
    const float r1 = d * 0.56f, r2 = d * 0.62f;
    const auto c = face.getCentre().toFloat();
    g.drawLine(c.x + std::sin(a) * r1, c.y - std::cos(a) * r1, c.x + std::sin(a) * r2,
               c.y - std::cos(a) * r2, 1.4f);
  }
  // Black hardware knob with a white pointer.
  juce::ColourGradient grad(col(0xff3c3e44), (float)face.getX(), (float)face.getY(),
                            col(0xff101114), (float)face.getX(), (float)face.getBottom(), false);
  g.setGradientFill(grad);
  g.fillEllipse(face.toFloat());
  g.setColour(juce::Colours::black.withAlpha(0.6f));
  g.drawEllipse(face.toFloat().reduced(0.5f), 1.2f);
  g.setColour(col(0xff2a2c31));
  g.fillEllipse(face.toFloat().reduced(d * 0.16f));
  const float a = juce::degreesToRadians(angle);
  const auto c = face.getCentre().toFloat();
  g.setColour(col(0xfff5f2ea));
  g.drawLine(c.x + std::sin(a) * d * 0.18f, c.y - std::cos(a) * d * 0.18f,
             c.x + std::sin(a) * d * 0.44f, c.y - std::cos(a) * d * 0.44f, 3.0f);
  // Label, or the live value while dragging: always inside the cell.
  g.setColour(ink_.withAlpha(0.95f));
  g.setFont(Fonts::sans(getWidth() >= 52 ? 10.0f : 8.0f, true));
  const juce::String text = dragging_ && scale_ != nullptr
                                ? scale_->format(v)
                                : label_.toUpperCase();
  g.drawText(text, labelArea, juce::Justification::centred, false);
}
void PedalboardView::PedalKnob::mouseDown(const juce::MouseEvent& e) {
  if (e.mods.isAltDown()) {
    binding_.set(defaultNorm_);
    repaint();
    return;
  }
  dragging_ = true;
  dragStartValue_ = binding_.normalised();
  dragStartY_ = e.y;
  binding_.beginGesture();
  repaint();
}
void PedalboardView::PedalKnob::mouseDrag(const juce::MouseEvent& e) {
  if (!dragging_) return;
  const float v = dragStartValue_ + (dragStartY_ - e.y) * 0.005f;
  binding_.dragTo(juce::jlimit(0.0f, 1.0f, v));
  if (scale_ != nullptr)
    tooltip_ = label_ + ": " + scale_->format(binding_.normalised());
  repaint();
}
void PedalboardView::PedalKnob::mouseUp(const juce::MouseEvent&) {
  if (!dragging_) return;
  dragging_ = false;
  binding_.endGesture();
  repaint();
}
void PedalboardView::PedalKnob::mouseWheelMove(const juce::MouseEvent&,
                                                const juce::MouseWheelDetails& w) {
  binding_.set(juce::jlimit(0.0f, 1.0f, binding_.normalised() + w.deltaY * 0.08f));
  repaint();
}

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
  for (const auto& spec : knobs) {
    knobs_.push_back(std::make_unique<PedalKnob>(services.backend, spec, ink_));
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
int PedalboardView::Pedal::naturalWidth() const {
  // Enclosure shapes follow each reference (Matheus, phase 5): the
  // RAT is a wide square box, the synth a wide slider rectangle, the
  // compacts narrow and tall, the preamp wide for two footswitches.
  switch (style_) {
    case PedalStyle::ehxSynth: return 210;
    case PedalStyle::toneHammer: return 176;
    case PedalStyle::ratBlack: return 168;
    case PedalStyle::graphicEq: return 150;
    case PedalStyle::bassX: return 140;
    case PedalStyle::mxrComp: return 132;
    case PedalStyle::bossCompact: return 118;
  }
  return 140;
}
int PedalboardView::Pedal::naturalHeight() const {
  switch (style_) {
    case PedalStyle::mxrComp:
    case PedalStyle::bossCompact: return 226;  // tall compacts
    case PedalStyle::graphicEq: return 212;
    case PedalStyle::bassX: return 208;
    case PedalStyle::ehxSynth:
    case PedalStyle::toneHammer: return 200;
    case PedalStyle::ratBlack: return 188;  // squarer box
  }
  return 210;
}
void PedalboardView::Pedal::setShelfMode(bool shelf) {
  inShelf = shelf;
  for (auto& k : knobs_) k->setVisible(!shelf);
  for (auto& s : sliders_) s->setVisible(!shelf);
  repaint();
}
void PedalboardView::Pedal::paint(juce::Graphics& g) {
  drawPedalBody(g, getLocalBounds(), body_, ink_, title_, subtitle_);
  if (inShelf) {
    // Recognisable miniature: colour, name, hint of the controls.
    drawPedalName(g, {4, getHeight() - 30, getWidth() - 8, 20}, ink_, title_, 13.0f);
    g.setColour(ink_.withAlpha(0.75f));
    if (!sliders_.empty()) {
      const int n = (int)sliders_.size();
      for (int i = 0; i < n; ++i) {
        const int x = 12 + (getWidth() - 24) * i / juce::jmax(1, n - 1);
        g.fillRect((float)x, 12.0f, 2.0f, (float)getHeight() - 52.0f);
        g.fillRect((float)x - 4, 12.0f + (getHeight() - 52) * ((i * 37) % 10) / 12.0f, 10.0f, 4.0f);
      }
    } else {
      const int n = juce::jmin(3, (int)knobs_.size());
      for (int i = 0; i < n; ++i) {
        const int cx = getWidth() / 2 + (i - (n - 1) / 2) * 34;
        g.setColour(col(0xff17181c));
        g.fillEllipse(cx - 11.0f, 12.0f, 22.0f, 22.0f);
        g.setColour(col(0xfff5f2ea));
        g.fillRect(cx - 1.0f, 14.0f, 2.0f, 8.0f);
      }
    }
    return;
  }
  if (style_ == PedalStyle::bossCompact) {
    // Rubber treadle over the lower half, name on the treadle.
    auto treadle = getLocalBounds().reduced(9, 0);
    treadle = treadle.withTop(getHeight() - 104).withTrimmedBottom(12);
    g.setColour(col(0xff241a14));
    g.fillRoundedRectangle(treadle.toFloat(), 6.0f);
    g.setColour(col(0xff3a2a20));
    for (int y = treadle.getY() + 8; y < treadle.getBottom() - 30; y += 8)
      g.fillRect(treadle.getX() + 10.0f, (float)y, treadle.getWidth() - 20.0f, 3.0f);
    drawPedalName(g, treadle.removeFromBottom(34), kInkLight, title_, 16.0f);
  } else {
    drawPedalName(g, {4, getHeight() - 96, getWidth() - 8, 24}, ink_, title_, 17.0f);
  }
  if (style_ == PedalStyle::mxrComp) {
    const float gr = services_.backend.compGainReductionDb();
    const int lit = power_.boolValue() ? juce::jlimit(0, 10, (int)std::lround(-gr / 2.0f)) : 0;
    const int y = 12;
    const int totalW = getWidth() - 28;
    for (int i = 0; i < 10; ++i) {
      const int x = 14 + totalW * i / 10;
      const juce::Colour led = i < 6 ? col(0xff37d67a) : i < 8 ? col(0xfff2c230) : col(0xffc93a3a);
      if (i < lit) {
        g.setColour(led.withAlpha(0.35f));
        g.fillEllipse(x - 2.0f, y - 2.0f, 11.0f, 11.0f);
      }
      g.setColour(i < lit ? led : led.darker(0.8f).withAlpha(0.45f));
      g.fillEllipse((float)x, (float)y, 7.0f, 7.0f);
    }
  }
  if (style_ == PedalStyle::bassX) {
    g.setColour(col(0xff141414).withAlpha(0.85f));
    g.fillRect(0, getHeight() - 70, getWidth(), 5);
  }
  if (secondSwitch_ != nullptr) {
    const bool engaged = power_.boolValue();
    drawFootswitch(g, footswitch_, engaged, col(0xff3a8fd9));
    drawFootswitch(g, secondFootswitch_, secondSwitch_->boolValue() && engaged,
                   col(0xfff08a24));
    if (secondSwitch_->boolValue() && !engaged) {
      const auto dot = juce::Rectangle<float>(6, 6).withCentre(
          {static_cast<float>(secondFootswitch_.getCentreX()),
           static_cast<float>(secondFootswitch_.getY() - 8)});
      g.setColour(col(0xfff08a24).withAlpha(0.45f));
      g.fillEllipse(dot);
    }
    g.setColour(ink_.withAlpha(0.9f));
    g.setFont(Fonts::sans(9, true));
    g.drawText("ENGAGE",
               juce::Rectangle<int>{footswitch_.getCentreX() - 32, footswitch_.getBottom() + 1, 64, 11},
               juce::Justification::centred, false);
    g.drawText(secondSwitchLabel_.toUpperCase(),
               juce::Rectangle<int>{secondFootswitch_.getCentreX() - 32,
                                    secondFootswitch_.getBottom() + 1, 64, 11},
               juce::Justification::centred, false);
  } else if (style_ != PedalStyle::bossCompact) {
    const juce::Colour led = style_ == PedalStyle::mxrComp     ? col(0xff3a8fd9)
                             : style_ == PedalStyle::graphicEq || style_ == PedalStyle::ratBlack
                                 ? col(0xffd93a2a)
                                 : col(0xff37d67a);
    drawFootswitch(g, footswitch_, power_.boolValue(), led);
  } else {
    // Boss compact: LED at the top, treadle is the switch.
    const bool on = power_.boolValue();
    if (on) {
      g.setColour(col(0xffd93a2a).withAlpha(0.35f));
      g.fillEllipse(getWidth() / 2 - 8.0f, 4.0f, 16.0f, 16.0f);
    }
    g.setColour(on ? col(0xffd93a2a) : col(0xffd93a2a).darker(0.75f).withAlpha(0.6f));
    g.fillEllipse(getWidth() / 2 - 4.0f, 8.0f, 8.0f, 8.0f);
  }
}
void PedalboardView::Pedal::resized() {
  // Upright pedal: controls at the top, name, LED + footswitch below.
  if (secondSwitch_ != nullptr) {
    footswitch_ = {getWidth() / 2 - 52, getHeight() - 56, 34, 34};
    secondFootswitch_ = {getWidth() / 2 + 18, getHeight() - 56, 34, 34};
  } else if (style_ == PedalStyle::bossCompact) {
    footswitch_ = {9, getHeight() - 104, getWidth() - 18, 92};  // treadle
    secondFootswitch_ = {};
  } else {
    footswitch_ = {getWidth() / 2 - 17, getHeight() - 52, 34, 34};
    secondFootswitch_ = {};
  }
  auto area = getLocalBounds().reduced(7, 0);
  area.removeFromTop(style_ == PedalStyle::mxrComp ? 26 : style_ == PedalStyle::bossCompact ? 20 : 12);
  area.removeFromBottom(104);  // name + footswitch zone
  if (!sliders_.empty()) {
    const int n = static_cast<int>(sliders_.size());
    const int w = area.getWidth() / n;
    for (int i = 0; i < n; ++i)
      sliders_[static_cast<size_t>(i)]->setBounds(area.getX() + i * w, area.getY(), w,
                                                  area.getHeight());
    return;
  }
  const int n = static_cast<int>(knobs_.size());
  const int cols = n <= 3 ? n : (n == 4 ? 2 : 3);
  const int rows = (n + cols - 1) / cols;
  const int cellW = area.getWidth() / cols;
  const int cellH = area.getHeight() / rows;
  for (int i = 0; i < n; ++i) {
    const int row = i / cols;
    const int inRow = juce::jmin(cols, n - row * cols);
    const int rowX = area.getX() + (area.getWidth() - inRow * cellW) / 2;
    knobs_[static_cast<size_t>(i)]->setBounds(rowX + (i % cols) * cellW, area.getY() + row * cellH,
                                              cellW, cellH);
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
  drawPedalBody(g, getLocalBounds(), col(0xfff2f0ea), kInkDark, "Afinador", "");
  auto display = getLocalBounds().reduced(14, 0);
  display.removeFromTop(16);
  display.removeFromBottom(getHeight() - 96);
  g.setColour(col(0xff101216));
  g.fillRoundedRectangle(display.toFloat(), 6.0f);
  g.setColour(col(0xff37d67a));
  g.setFont(Fonts::mono(34, true));
  g.drawText("E", display, juce::Justification::centred, false);
  g.setColour(col(0xff37d67a).withAlpha(0.7f));
  for (int i = -4; i <= 4; ++i) {
    const float x = display.getCentreX() + i * 9.0f;
    g.fillRect(x - 1, static_cast<float>(display.getY() + 8), 2.0f, i == 0 ? 12.0f : 7.0f);
  }
  drawPedalName(g, {4, getHeight() - 96, getWidth() - 8, 24}, kInkDark, "Afinador", 16.0f);
  drawFootswitch(g, {getWidth() / 2 - 17, getHeight() - 52, 34, 34}, false, col(0xff37d67a));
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
    return std::make_unique<PedalKnob>(services.backend, spec, kInkLight);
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
  g.drawText(classic ? "CABECOTE CLASSICO" : "CAPTURA",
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
    auto face = getLocalBounds().reduced(16, 0).withTop(48).withTrimmedBottom(58);
    g.fillRoundedRectangle(face.toFloat(), 8.0f);
    g.setColour(kInkLight.withAlpha(0.14f));
    for (int x = face.getX() + 4; x < face.getRight(); x += 7)
      g.fillRect((float)x, (float)face.getY() + 3, 2.0f, (float)face.getHeight() - 6);
    g.setColour(kInkLight);
    g.setFont(Fonts::sans(15, true));
    g.drawText("Captura de amplificador", face.withTrimmedBottom(44),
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
  captureButton_ = {getWidth() - 196, 10, 88, 26};
  headButton_ = {getWidth() - 100, 10, 88, 26};
  openCapture_ = {getWidth() / 2 - 90, getHeight() - 48, 180, 32};
  const int y = 52;
  int x = 18;
  for (auto* k : {gain_.get(), bass_.get(), mid_.get(), treble_.get(), master_.get()}) {
    k->setBounds(x, y, 64, 66);
    x += 70;
  }
  ultraLo_->setBounds(18, y + 72, 84, 24);
  ultraHi_->setBounds(110, y + 72, 84, 24);
  pad_->setBounds(202, y + 72, 84, 24);
  for (int i = 0; i < 5; ++i)
    midFreqButtons_[static_cast<size_t>(i)] = {380 + i * 36, y + 74, 32, 16};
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
  mic_ = std::make_unique<PedalKnob>(services.backend, micSpec, kInkLight);
  level_ = std::make_unique<PedalKnob>(services.backend, levelSpec, kInkLight);
  addAndMakeVisible(*mic_);
  addAndMakeVisible(*level_);
  power_.onChange = [this] { repaint(); };
  voice_.onChange = [this] { repaint(); };
}
void PedalboardView::CabBlock::paint(juce::Graphics& g) {
  // A cabinet, not a panel: tolex frame, woven grille over the whole
  // front, speakers visible behind it per voice, name plate, and the
  // controls on a strip below the grille (phase 5).
  auto box = getLocalBounds().toFloat();
  g.setColour(juce::Colours::black.withAlpha(0.55f));
  g.fillRoundedRectangle(box.translated(0, 5).expanded(2), 10.0f);
  g.setColour(col(0xff17181b));  // tolex
  g.fillRoundedRectangle(box, 9.0f);
  drawMetalTexture(g, getLocalBounds().reduced(2), kInkLight);
  g.setColour(kInkLight.withAlpha(0.22f));
  g.drawRoundedRectangle(box.reduced(0.5f), 9.0f, 1.2f);

  static const char* labels[6] = {"Geladeira 8x10", "DB 4x10", "Italiana 4x10",
                                  "1x15",          "DI",     "IR"};
  static const int voiceIdx[6] = {0, 1, 5, 2, 3, 4};
  const int selVoice = juce::roundToInt(voice_.normalised() * 5.0f);
  const char* voiceName = "Caixa";
  for (int i = 0; i < 6; ++i)
    if (voiceIdx[i] == selVoice) voiceName = labels[i];

  auto grille = getLocalBounds().reduced(12, 0);
  grille.removeFromTop(12);
  grille.removeFromBottom(78);
  g.setColour(col(0xff0b0b0d));
  g.fillRoundedRectangle(grille.toFloat(), 5.0f);
  auto speaker = [&](juce::Point<float> c, float r, juce::Colour surround) {
    g.setColour(surround);
    g.fillEllipse(juce::Rectangle<float>(r * 2, r * 2).withCentre(c));
    juce::ColourGradient cone(col(0xff43454c), c.x - r * 0.3f, c.y - r * 0.3f, col(0xff0a0a0c),
                              c.x + r, c.y + r, true);
    g.setGradientFill(cone);
    g.fillEllipse(juce::Rectangle<float>(r * 1.78f, r * 1.78f).withCentre(c));
    juce::ColourGradient cap(col(0xff5c5e66), c.x - r * 0.15f, c.y - r * 0.15f, col(0xff17181a),
                             c.x + r * 0.4f, c.y + r * 0.4f, true);
    g.setGradientFill(cap);
    g.fillEllipse(juce::Rectangle<float>(r * 0.66f, r * 0.66f).withCentre(c));
  };
  if (selVoice == 3) {  // DI: panel with an XLR socket, no speakers
    const auto c = grille.getCentre().toFloat();
    g.setColour(col(0xff26282e));
    g.fillRoundedRectangle(juce::Rectangle<float>(120, 64).withCentre(c), 6.0f);
    g.setColour(col(0xff0c0d10));
    g.fillEllipse(juce::Rectangle<float>(40, 40).withCentre({c.x - 28, c.y}));
    g.setColour(col(0xffc9c9cf));
    for (int i = 0; i < 3; ++i) {
      const float a = juce::degreesToRadians(90.0f + i * 120.0f);
      g.fillEllipse(c.x - 28 + std::cos(a) * 10 - 2.5f, c.y + std::sin(a) * 10 - 2.5f, 5.0f, 5.0f);
    }
    g.setColour(kInkLight);
    g.setFont(Fonts::sans(20, true));
    g.drawText("DI", juce::Rectangle<int>{(int)c.x + 8, (int)c.y - 14, 44, 28},
               juce::Justification::centred, false);
  } else {
    const int cols = selVoice == 0 ? 4 : selVoice == 2 ? 1 : 2;
    const int rows = selVoice == 0 ? 2 : selVoice == 2 ? 1 : 2;
    const float cellW = grille.getWidth() / (float)cols;
    const float cellH = grille.getHeight() / (float)rows;
    const float r = juce::jmin(cellW, cellH) * 0.46f;
    const juce::Colour surround = selVoice == 5 ? col(0xff8a7a5c)   // Italiana: lighter
                                  : selVoice == 1 ? col(0xff2e2f34) // DB
                                                  : col(0xff1d1e22);
    for (int row = 0; row < rows; ++row)
      for (int colI = 0; colI < cols; ++colI)
        speaker({grille.getX() + cellW * (colI + 0.5f), grille.getY() + cellH * (row + 0.5f)}, r,
                surround);
    // Woven grille cloth over the speakers.
    g.setColour(kInkLight.withAlpha(0.08f));
    for (int x = grille.getX() + 2; x < grille.getRight() - 2; x += 4)
      g.fillRect((float)x, (float)grille.getY() + 2, 1.4f, (float)grille.getHeight() - 4);
    g.setColour(juce::Colours::black.withAlpha(0.18f));
    for (int y = grille.getY() + 2; y < grille.getBottom() - 2; y += 4)
      g.fillRect((float)grille.getX() + 2, (float)y, (float)grille.getWidth() - 4, 1.2f);
  }
  g.setColour(kInkLight.withAlpha(0.35f));
  g.drawRoundedRectangle(grille.toFloat().reduced(0.5f), 5.0f, 1.4f);
  // Name plate on the grille, bottom left.
  auto plate = juce::Rectangle<int>{grille.getX() + 8, grille.getBottom() - 26, 168, 20};
  g.setColour(col(0xff0c0d10).withAlpha(0.85f));
  g.fillRoundedRectangle(plate.toFloat(), 4.0f);
  g.setColour(col(0xfff5e8d5));
  g.setFont(Fonts::sans(12, true));
  g.drawText(juce::String("Caixa \u00b7 ") + voiceName, plate.reduced(8, 0),
             juce::Justification::centredLeft, false);

  // Controls strip below the grille.
  g.setFont(Fonts::sans(10, true));
  for (int i = 0; i < 6; ++i) {
    auto rct = voiceButtons_[static_cast<size_t>(i)];
    g.setColour(voiceIdx[i] == selVoice ? col(0xffc93a3a) : col(0xff33363e));
    g.fillRoundedRectangle(rct.toFloat(), 5.0f);
    g.setColour(kInkLight);
    g.drawText(labels[i], rct, juce::Justification::centred, false);
  }
  g.setColour(col(0xff33363e));
  g.fillRoundedRectangle(loadIrButton_.toFloat(), 5.0f);
  g.setColour(kInkLight);
  g.setFont(Fonts::sans(10, true));
  g.drawText("Carregar IR", loadIrButton_, juce::Justification::centred, false);
  const juce::String irName = services_.backend.cabIrName();
  g.setFont(Fonts::mono(9));
  if (irError_.isNotEmpty()) {
    g.setColour(col(0xffe06c5a));
    g.drawText(irError_, juce::Rectangle<int>{12, getHeight() - 16, getWidth() - 24, 13},
               juce::Justification::centredLeft, true);
  } else if (irName.isNotEmpty()) {
    g.setColour(kInkLight.withAlpha(0.75f));
    g.drawText("IR: " + irName, juce::Rectangle<int>{12, getHeight() - 16, getWidth() - 24, 13},
               juce::Justification::centredLeft, true);
  }
  drawFootswitch(g, footswitch_, power_.boolValue(), col(0xff37d67a));
}
void PedalboardView::CabBlock::resized() {
  const int y = getHeight() - 72;
  const int bw = 104;
  for (int i = 0; i < 6; ++i)
    voiceButtons_[static_cast<size_t>(i)] = {12 + (i % 2) * (bw + 5), y + (i / 2) * 19, bw, 17};
  mic_->setBounds(232, y - 4, 48, 58);
  level_->setBounds(284, y - 4, 48, 58);
  loadIrButton_ = {232, y + 52, 100, 18};
  footswitch_ = {getWidth() - 44, y + 8, 30, 30};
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
      services, kComp, "Compressor", "", kCompBody, kInkDark, "bassCompOn",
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
      services, kOctaver, "Sub Oitava", "", kOctBody, kInkLight, "bassOctOn",
      makeKnobs({{"bassOctDirect", "Direct", &scales::percent(), 0.75f, help::Key::bassOct},
                 {"bassOct1", "Oct 1", &scales::percent(), 0.6f, help::Key::bassOct},
                 {"bassOct2", "Control", &scales::percent(), 0.25f, help::Key::bassOct},
                 {"bassOctMode", "Mode", &scales::octModeSteps(), 0.5f, help::Key::bassOct}}),
      nullptr, nullptr, juce::String(), PedalStyle::bossCompact);
  pedals_[kSynth] = std::make_unique<Pedal>(
      services, kSynth, "Bass Synth", "", kSynthBody, kInkLight, "bassSynthOn",
      std::vector<std::pair<const char*, const char*>>{
          {"bassSynthTrigger", "Trig"}, {"bassSynthSub", "Sub"}, {"bassSynthGuitar", "Gtr"},
          {"bassSynthOctave", "Oct"},   {"bassSynthSquare", "Sq"}, {"bassSynthAttack", "Atk"},
          {"bassSynthResonance", "Res"}, {"bassSynthStart", "Ini"}, {"bassSynthStop", "Fim"},
          {"bassSynthRate", "Rate"}},
      PedalStyle::ehxSynth);
  pedals_[kDrive] = std::make_unique<Pedal>(
      services, kDrive, "Empurrao", "", kDriveBody, kInkDark, "bassDriveOn",
      makeKnobs({{"bassDrive", "Gain", &scales::driveAmt(), 0.3f, help::Key::bassDrive},
                 {"bassDriveBoost", "Boost", &scales::driveBoostDb(), 0.0f,
                  help::Key::bassDriveBoost},
                 {"bassDriveLimiter", "Limit", &scales::driveAmt(), 0.4f,
                  help::Key::bassDriveLimiter}}),
      std::make_unique<BassDriveDeckPanel>(services), nullptr, juce::String(), PedalStyle::bassX);
  pedals_[kPreamp] = std::make_unique<Pedal>(
      services, kPreamp, "Tom Forte", "", kPreampBody, kInkLight, "bassPreampOn",
      makeKnobs({{"bassPreampGain", "Gain", &scales::driveAmt(), 0.5f, help::Key::bassPreamp},
                 {"bassPreampBass", "Bass", &scales::preampEqDb(), 0.5f,
                  help::Key::bassPreampBass, true},
                 {"bassPreampMidFreq", "M.Freq", &scales::preampMidFreqHz(),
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
      services, kEq, "Equalizador", "", kEqBody, kInkLight, "bassEqOn",
      std::vector<std::pair<const char*, const char*>>{
          {"bassEqBand1", "50"},   {"bassEqBand2", "100"},  {"bassEqBand3", "200"},
          {"bassEqBand4", "400"},  {"bassEqBand5", "800"},  {"bassEqBand6", "1.6k"},
          {"bassEqBand7", "3.2k"}, {"bassEqBand8", "6.4k"}},
      PedalStyle::graphicEq, true);

  pedals_[kRat] = std::make_unique<Pedal>(
      services, kRat, "Roedor", "", kRatBody, kInkLight, "bassRatOn",
      makeKnobs({{"bassRatDistortion", "Dist", &scales::percent(), 0.4f,
                  help::Key::bassDrive},
                 {"bassRatFilter", "Filter", &scales::percent(), 0.5f, help::Key::bassDrive},
                 {"bassRatVolume", "Vol", &scales::percent(), 0.6f, help::Key::bassDrive}}),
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
  // Chain row: active pedals at upright-pedal widths, scaled down
  // together only when many are in the chain. Shelf: miniatures.
  const auto order = currentOrder();
  const int mask = activeMask();
  std::vector<int> active, shelf;
  for (int pedal : order)
    (mask & (1 << pedal) ? active : shelf).push_back(pedal);
  auto chainArea = slots_[0];
  const int gap = 12;
  int natural = 0;
  for (int id : active) natural += pedals_[static_cast<size_t>(id)]->naturalWidth();
  const int avail = chainArea.getWidth() - gap * juce::jmax(0, (int)active.size() - 1);
  const float scale = natural > avail && natural > 0 ? (float)avail / (float)natural : 1.0f;
  int totalW = 0;
  for (int id : active)
    totalW += juce::roundToInt(pedals_[static_cast<size_t>(id)]->naturalWidth() * scale);
  totalW += gap * juce::jmax(0, (int)active.size() - 1);
  int x = chainArea.getCentreX() - totalW / 2;
  for (int i = 0; i < bassboard::kCount; ++i)
    slots_[static_cast<size_t>(i)] = {};
  for (size_t i = 0; i < active.size(); ++i) {
    auto& pedal = pedals_[static_cast<size_t>(active[i])];
    pedal->setShelfMode(false);
    pedal->setVisible(true);
    const int w = juce::roundToInt(pedal->naturalWidth() * scale);
    const int h = juce::jmin(chainArea.getHeight(), pedal->naturalHeight());
    juce::Rectangle<int> r{x, chainArea.getBottom() - h, w, h};
    slots_[static_cast<size_t>(i)] = r;
    pedal->setBounds(r);
    x += w + gap;
  }
  const int shelfW = 118;
  int sx = shelfArea_.getCentreX() - (shelfW * (int)shelf.size() +
                                      gap * juce::jmax(0, (int)shelf.size() - 1)) / 2;
  for (int pedalId : shelf) {
    auto& pedal = pedals_[static_cast<size_t>(pedalId)];
    pedal->setShelfMode(true);
    pedal->setVisible(true);
    pedal->setBounds(sx, shelfArea_.getY(), shelfW, shelfArea_.getHeight());
    sx += shelfW + gap;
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

void PedalboardView::CaptureOverlay::paint(juce::Graphics& g) {
  g.fillAll(col(0xff1d1f24));  // opaque: board never shows through
  g.setColour(col(0xfff5e8d5));
  g.setFont(Fonts::sans(15, true));
  g.drawText("Captura", juce::Rectangle<int>{30, 10, 200, 30},
             juce::Justification::centredLeft, false);
  g.setColour(col(0xffc93a3a));
  g.fillRoundedRectangle(closeButton().toFloat(), 6.0f);
  g.setColour(kInkLight);
  g.setFont(Fonts::sans(12, true));
  g.drawText("Voltar a board", closeButton(), juce::Justification::centred, false);
}
void PedalboardView::CaptureOverlay::mouseDown(const juce::MouseEvent& e) {
  if (closeButton().contains(e.getPosition()) && onClose)
    onClose();
}

void PedalboardView::openCaptureOverlay() {
  captureOverlayOpen_ = true;
  // Hide the board behind the overlay entirely.
  amp_.setVisible(false);
  cab_.setVisible(false);
  tuner_.setVisible(false);
  for (auto& pedal : pedals_) pedal->setVisible(false);
  addAndMakeVisible(overlay_);
  overlay_.onClose = [this] { closeCaptureOverlay(); };
  addAndMakeVisible(chain_);
  overlay_.toFront(false);
  chain_.toFront(false);  // chain sits below the overlay's top strip
  resized();
  repaint();
}
void PedalboardView::closeCaptureOverlay() {
  captureOverlayOpen_ = false;
  chain_.setVisible(false);
  overlay_.setVisible(false);
  amp_.setVisible(true);
  cab_.setVisible(true);
  tuner_.setVisible(true);
  resized();  // layoutPedals restores pedal visibility
  repaint();
}
void PedalboardView::paintOverChildren(juce::Graphics&) {}
void PedalboardView::mouseDown(const juce::MouseEvent&) {}

void PedalboardView::paint(juce::Graphics& g) {
  // Dark neutral board (reference climate): pedals are the protagonists.
  g.fillAll(col(0xff232529));
  g.setColour(col(0xff1a1b1e));
  g.fillRect(0, shelfArea_.getY() - 22, getWidth(), getHeight() - (shelfArea_.getY() - 22));
  g.setColour(col(0xff34373d));
  g.fillRect(0, shelfArea_.getY() - 22, getWidth(), 1);
  g.setColour(col(0xfff5e8d5).withAlpha(0.75f));
  g.setFont(Fonts::sans(10, true));
  g.drawText("PRATELEIRA", juce::Rectangle<int>{28, shelfArea_.getY() - 19, 120, 14},
             juce::Justification::centredLeft, false);
  g.setFont(Fonts::sans(10));
  g.setColour(col(0xfff5e8d5).withAlpha(0.5f));
  g.drawText("clique para adicionar \u00b7 arraste o pedal para baixo para remover",
             juce::Rectangle<int>{118, shelfArea_.getY() - 19, 460, 14},
             juce::Justification::centredLeft, false);
  g.setColour(col(0xfff5e8d5).withAlpha(0.85f));
  g.setFont(Fonts::sans(11, true));
  g.drawText("WORSHIP STATION", juce::Rectangle<int>{0, getHeight() - 16, getWidth(), 14},
             juce::Justification::centred, false);

  // IN / OUT jacks inside the side gutters, nothing cut at the edges.
  auto jack = [&](int cx, int cy, const char* label) {
    g.setColour(col(0xff101114));
    g.fillEllipse(cx - 11.0f, cy - 11.0f, 22.0f, 22.0f);
    g.setColour(col(0xffc9c9cf));
    g.drawEllipse(cx - 11.0f, cy - 11.0f, 22.0f, 22.0f, 2.0f);
    g.fillEllipse(cx - 3.5f, cy - 3.5f, 7.0f, 7.0f);
    g.setColour(col(0xfff5e8d5));
    g.setFont(Fonts::sans(11, true));
    g.drawText(label, juce::Rectangle<int>{cx - 20, cy + 14, 40, 14},
               juce::Justification::centred, false);
  };
  const int chainCy = tuner_.getY() + 46;
  jack(16, chainCy, "IN");
  jack(getWidth() - 16, amp_.getY() + 46, "OUT");

  auto cable = [&](juce::Point<int> a, juce::Point<int> b) {
    juce::Path p;
    p.startNewSubPath(a.toFloat());
    p.cubicTo(a.x + 26.0f, a.y + 20.0f, b.x - 26.0f, b.y + 20.0f, (float)b.x, (float)b.y);
    g.setColour(juce::Colours::black.withAlpha(0.8f));
    g.strokePath(p, juce::PathStrokeType(4.0f, juce::PathStrokeType::curved,
                                         juce::PathStrokeType::rounded));
    g.setColour(col(0xffc8c8ce));
    g.fillEllipse(juce::Rectangle<float>(9, 9).withCentre(a.toFloat()));
    g.fillEllipse(juce::Rectangle<float>(9, 9).withCentre(b.toFloat()));
  };
  cable({26, chainCy}, {tuner_.getX() + 4, chainCy});
  const auto order = currentOrder();
  const int mask = activeMask();
  juce::Point<int> prev{tuner_.getRight() - 4, chainCy};
  for (int pedalId : order) {
    if ((mask & (1 << pedalId)) == 0) continue;
    auto bounds = pedals_[static_cast<size_t>(pedalId)]->getBounds();
    cable(prev, {bounds.getX() + 4, bounds.getY() + 46});
    prev = {bounds.getRight() - 4, bounds.getY() + 46};
  }
  cable(prev, {amp_.getX() + 36, amp_.getBottom() - 4});
  cable({amp_.getRight() - 4, amp_.getY() + 46}, {cab_.getX() + 4, cab_.getY() + 46});
  cable({cab_.getRight() - 4, amp_.getY() + 46}, {getWidth() - 26, amp_.getY() + 46});

  if (dragSlotHighlight_ >= 0 && !slots_[static_cast<size_t>(dragSlotHighlight_)].isEmpty()) {
    g.setColour(col(0xff37d67a).withAlpha(0.8f));
    g.drawRoundedRectangle(slots_[static_cast<size_t>(dragSlotHighlight_)].toFloat().expanded(3),
                           12.0f, 2.5f);
  }
}

void PedalboardView::resized() {
  // Side gutters keep IN/OUT inside the screen.
  auto inner = getLocalBounds().reduced(30, 0);
  inner.removeFromTop(10);
  inner.removeFromBottom(18);  // brand line
  if (captureOverlayOpen_) {
    overlay_.setBounds(getLocalBounds());
    chain_.setBounds(inner.withTrimmedTop(44));
    return;
  }
  auto top = inner.removeFromTop(182);
  cab_.setBounds(top.removeFromRight(380));
  top.removeFromRight(14);
  amp_.setBounds(top);
  inner.removeFromTop(12);
  shelfArea_ = inner.removeFromBottom(76);
  inner.removeFromBottom(24);  // shelf label strip
  auto chain = inner;
  tuner_.setBounds(chain.removeFromLeft(104));
  chain.removeFromLeft(12);
  for (int slot = 0; slot < bassboard::kCount; ++slot)
    slots_[static_cast<size_t>(slot)] = chain;
  layoutPedals(false);
}

}  // namespace t3k::ui
