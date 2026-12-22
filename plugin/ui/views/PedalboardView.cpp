#include "PedalboardView.h"

#include "UiBinaryData.h"
#include "core/Fonts.h"
#include "model/ChainState.h"
#include "core/Paint.h"
#include "core/Theme.h"
#include "widgets/SecondaryPress.h"

namespace t3k::ui {

namespace {

juce::Colour col(uint32_t rgb) { return juce::Colour(rgb); }

// ---------------------------------------------------------------- artwork
// Phase 6: approved realistic artwork (assets/pedals, embedded via
// UiBinaryData). Each asset was cropped to the enclosure with a
// feathered alpha edge (process_assets.py); control positions below
// are fractions of the ORIGINAL generated image (assets-pedais README
// map) and are mapped through the crop fractions used there.
struct ArtSpec {
  const char* data;
  int dataSize;
  float cropL, cropT, cropR, cropB;  // fractions of the source image
};
juce::Image loadArt(const ArtSpec& spec) {
  return juce::ImageCache::getFromMemory(spec.data, spec.dataSize);
}
// Fit the artwork into bounds keeping its aspect, bottom-aligned.
juce::Rectangle<int> artFit(juce::Rectangle<int> bounds, const juce::Image& img) {
  if (!img.isValid() || bounds.isEmpty()) return bounds;
  const float scale = juce::jmin((float)bounds.getWidth() / img.getWidth(),
                                 (float)bounds.getHeight() / img.getHeight());
  const int w = juce::roundToInt(img.getWidth() * scale);
  const int h = juce::roundToInt(img.getHeight() * scale);
  return {bounds.getCentreX() - w / 2, bounds.getBottom() - h, w, h};
}
// Map a point given in source-image fractions into the fitted art rect.
juce::Point<int> artPoint(juce::Rectangle<int> fit, const ArtSpec& s, float fx, float fy) {
  const float u = (fx - s.cropL) / (s.cropR - s.cropL);
  const float v = (fy - s.cropT) / (s.cropB - s.cropT);
  return {fit.getX() + juce::roundToInt(u * fit.getWidth()),
          fit.getY() + juce::roundToInt(v * fit.getHeight())};
}
void drawArt(juce::Graphics& g, juce::Rectangle<int> bounds, const juce::Image& img,
             bool dimmed = false) {
  const auto fit = artFit(bounds, img);
  g.setColour(juce::Colours::black.withAlpha(0.5f));
  g.fillEllipse(fit.getX() + 4.0f, fit.getBottom() - 6.0f, fit.getWidth() - 8.0f, 10.0f);
  g.setOpacity(dimmed ? 0.55f : 1.0f);
  g.drawImage(img, fit.toFloat());
  g.setOpacity(1.0f);
}
void drawLedOverlay(juce::Graphics& g, juce::Point<int> c, bool on, juce::Colour led,
                    float r = 4.5f) {
  if (on) {
    g.setColour(led.withAlpha(0.4f));
    g.fillEllipse(juce::Rectangle<float>(r * 3.4f, r * 3.4f).withCentre(c.toFloat()));
  }
  g.setColour(on ? led : juce::Colours::black.withAlpha(0.72f));
  g.fillEllipse(juce::Rectangle<float>(r * 2, r * 2).withCentre(c.toFloat()));
  if (on) {
    g.setColour(juce::Colours::white.withAlpha(0.85f));
    g.fillEllipse(juce::Rectangle<float>(r * 0.7f, r * 0.7f)
                      .withCentre({c.x - r * 0.3f, c.y - r * 0.3f}));
  }
}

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
  const float v = binding_.normalised();
  if (overlay_) {
    // Cap drawn over the artwork track (art carries track + labels).
    const int cx = area.getCentreX();
    const int top = area.getY() + 5;
    const int bottom = area.getBottom() - 5;
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillRoundedRectangle(cx - 1.5f, (float)top, 3.0f, (float)(bottom - top), 1.5f);
    if (bipolar_) {
      g.setColour(col(0xff37d67a).withAlpha(0.9f));
      g.fillEllipse(cx - 2.0f, (top + bottom) * 0.5f - 2.0f, 4.0f, 4.0f);
    }
    const float y = bottom - v * (bottom - top);
    const float capW = juce::jmin(16.0f, (float)area.getWidth() - 2.0f);
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillRoundedRectangle(cx - capW / 2, y - 4.0f, capW, 10.0f, 2.0f);
    g.setColour(cap_);
    g.fillRoundedRectangle(cx - capW / 2, y - 5.0f, capW, 10.0f, 2.0f);
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillRect(cx - capW / 2, y - 0.75f, capW, 1.5f);
    return;
  }
  auto labelArea = area.removeFromBottom(22);
  const int cx = area.getCentreX();
  const int top = area.getY() + 4;
  const int bottom = area.getBottom() - 4;
  g.setColour(ink_.withAlpha(0.3f));
  g.fillRoundedRectangle(static_cast<float>(cx - 2), static_cast<float>(top), 4.0f,
                         static_cast<float>(bottom - top), 2.0f);
  g.setColour(ink_.withAlpha(0.45f));
  for (int i = 0; i <= 4; ++i) {
    const float y = top + (bottom - top) * i / 4.0f;
    g.fillRect(static_cast<float>(cx - 7), y, 14.0f, 1.0f);
  }
  if (bipolar_) {
    const float cy = (top + bottom) * 0.5f;
    g.setColour(col(0xff37d67a).withAlpha(0.85f));
    g.fillEllipse(cx - 2.5f, cy - 2.5f, 5.0f, 5.0f);
    g.setColour(ink_.withAlpha(0.6f));
    g.fillRect(static_cast<float>(cx - 8), cy, 16.0f, 1.0f);
  }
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
  if (!overlay_) area.removeFromBottom(22);
  const int top = area.getY() + (overlay_ ? 5 : 4);
  const int bottom = area.getBottom() - (overlay_ ? 5 : 4);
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
  if (overlay_) {
    // Knob redrawn whole over the artwork knob, pointer rotating;
    // the art carries the label, the value shows in a pill on drag.
    const float v = binding_.normalised();
    const float angle = (v - 0.5f) * 270.0f;
    const int d = juce::jmin(getWidth(), getHeight()) - 10;
    auto face = juce::Rectangle<int>(d, d).withCentre(getLocalBounds().getCentre());
    g.setColour(juce::Colours::black.withAlpha(0.45f));
    g.fillEllipse(face.toFloat().translated(0, 2).expanded(1.5f));
    juce::ColourGradient grad(col(0xff4a4d54), (float)face.getX(), (float)face.getY(),
                              col(0xff101114), (float)face.getX(), (float)face.getBottom(), false);
    g.setGradientFill(grad);
    g.fillEllipse(face.toFloat());
    g.setColour(juce::Colours::white.withAlpha(0.35f));
    juce::Path shine;
    const auto shineBox = face.toFloat().reduced(1.5f);
    shine.addArc(shineBox.getX(), shineBox.getY(), shineBox.getWidth(), shineBox.getHeight(),
                 juce::degreesToRadians(-150.0f), juce::degreesToRadians(-40.0f), true);
    g.strokePath(shine, juce::PathStrokeType(1.6f));
    g.setColour(col(0xff2a2c31));
    g.fillEllipse(face.toFloat().reduced(d * 0.17f));
    const float a = juce::degreesToRadians(angle);
    const auto c = face.getCentre().toFloat();
    g.setColour(col(0xfff5f2ea));
    g.drawLine(c.x + std::sin(a) * d * 0.16f, c.y - std::cos(a) * d * 0.16f,
               c.x + std::sin(a) * d * 0.45f, c.y - std::cos(a) * d * 0.45f, 2.6f);
    if (dragging_ && scale_ != nullptr) {
      const juce::String text = scale_->format(v);
      g.setFont(Fonts::sans(10, true));
      const int tw = juce::roundToInt(juce::GlyphArrangement::getStringWidth(g.getCurrentFont(), text)) + 14;
      auto pill = juce::Rectangle<int>(tw, 17).withCentre({getWidth() / 2, 9});
      g.setColour(col(0xff101114).withAlpha(0.92f));
      g.fillRoundedRectangle(pill.toFloat(), 8.0f);
      g.setColour(col(0xfff5f2ea));
      g.drawText(text, pill, juce::Justification::centred, false);
    }
    return;
  }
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

// Artwork + control map per pedal (source-image fractions; see the
// assets-pedais README for how these were measured).
struct PedalboardView::Pedal::ArtMap {
  ArtSpec art;
  std::vector<std::pair<float, float>> knobs;    // centres, knob order
  std::vector<float> sliderX;                    // slider centres (x)
  float sliderTop = 0, sliderBottom = 0;         // track ends (y)
  juce::Colour sliderCap = juce::Colours::white;
  std::pair<float, float> foot{0.5f, 0.7f};
  std::pair<float, float> led{0.5f, 0.6f};
  uint32_t ledColour = 0xff37d67a;
  std::pair<float, float> foot2{0, 0};
  std::pair<float, float> led2{0, 0};
};
const PedalboardView::Pedal::ArtMap& PedalboardView::Pedal::artMap() const {
  using namespace UiBinaryData;
  static const ArtMap comp{{compressor_png, compressor_pngSize, .240f, .135f, .775f, .850f},
                           {{.333f, .352f}, {.500f, .351f}, {.667f, .350f}, {.417f, .476f}, {.587f, .475f}},
                           {}, 0, 0, juce::Colours::white, {.504f, .695f}, {.344f, .610f}, 0xff3a8fd9, {}, {}};
  static const ArtMap oct{{suboitava_png, suboitava_pngSize, .245f, .115f, .805f, .825f},
                          {{.333f, .294f}, {.445f, .289f}, {.555f, .284f}, {.666f, .279f}},
                          {}, 0, 0, juce::Colours::white, {.545f, .618f}, {.666f, .405f}, 0xffd93a2a, {}, {}};
  static const ArtMap synth{{basssynth_png, basssynth_pngSize, .050f, .140f, .950f, .860f},
                            {},
                            {.135f, .217f, .297f, .378f, .458f, .540f, .621f, .702f, .783f, .864f},
                            .28f, .56f, juce::Colours::white, {.504f, .729f}, {.879f, .182f}, 0xffd93a2a, {}, {}};
  static const ArtMap drive{{empurrao_png, empurrao_pngSize, .110f, .060f, .890f, .975f},
                            {{.30f, .28f}, {.50f, .27f}, {.71f, .26f}},
                            {}, 0, 0, juce::Colours::white, {.52f, .65f}, {.73f, .42f}, 0xffd93a2a, {}, {}};
  static const ArtMap pre{{tomforte_png, tomforte_pngSize, .070f, .095f, .945f, .830f},
                          {{.40f, .24f}, {.50f, .24f}, {.60f, .24f}, {.40f, .44f}, {.50f, .44f}, {.60f, .44f}},
                          {}, 0, 0, juce::Colours::white, {.21f, .68f}, {.26f, .61f}, 0xff3a8fd9,
                          {.76f, .68f}, {.72f, .61f}};
  static const ArtMap eq{{equalizador_png, equalizador_pngSize, .185f, .115f, .815f, .935f},
                         {},
                         {.262f, .331f, .399f, .467f, .535f, .602f, .669f, .737f},
                         .295f, .515f, col(0xffd93a2a), {.501f, .718f}, {.684f, .717f}, 0xff37d67a, {}, {}};
  static const ArtMap rat{{roedor_png, roedor_pngSize, .160f, .140f, .855f, .915f},
                          {{.290f, .352f}, {.501f, .352f}, {.710f, .351f}},
                          {}, 0, 0, juce::Colours::white, {.501f, .692f}, {.501f, .566f}, 0xffd93a2a, {}, {}};
  switch (style_) {
    case PedalStyle::mxrComp: return comp;
    case PedalStyle::bossCompact: return oct;
    case PedalStyle::ehxSynth: return synth;
    case PedalStyle::bassX: return drive;
    case PedalStyle::toneHammer: return pre;
    case PedalStyle::graphicEq: return eq;
    case PedalStyle::ratBlack: return rat;
  }
  return comp;
}
juce::Rectangle<int> PedalboardView::Pedal::artBounds() const {
  return artFit(getLocalBounds(), loadArt(artMap().art));
}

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
  // Phase 6: sizes follow the artwork aspect (each enclosure's real
  // shape): tall compacts, wide synth/preamp rectangles, square RAT.
  switch (style_) {
    case PedalStyle::ehxSynth: return 280;
    case PedalStyle::toneHammer: return 298;
    case PedalStyle::ratBlack: return 135;
    case PedalStyle::graphicEq: return 130;
    case PedalStyle::bassX: return 143;
    case PedalStyle::mxrComp: return 135;
    case PedalStyle::bossCompact: return 143;
  }
  return 140;
}
int PedalboardView::Pedal::naturalHeight() const {
  switch (style_) {
    case PedalStyle::mxrComp:
    case PedalStyle::bossCompact: return 226;
    case PedalStyle::graphicEq: return 212;
    case PedalStyle::bassX: return 208;
    case PedalStyle::ehxSynth: return 96;
    case PedalStyle::toneHammer: return 120;
    case PedalStyle::ratBlack: return 188;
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
  // Phase 6: the approved artwork is the pedal body; live controls
  // (knobs/sliders as child components, LEDs/footswitch here) sit on
  // top at the mapped positions. Shelf shows the same art miniature.
  const auto& map = artMap();
  const auto img = loadArt(map.art);
  const auto fit = artFit(getLocalBounds(), img);
  drawArt(g, getLocalBounds(), img, !inShelf && !power_.boolValue() &&
                                      style_ != PedalStyle::toneHammer);
  if (inShelf)
    return;
  const bool on = power_.boolValue();
  if (style_ == PedalStyle::mxrComp) {
    // 10 GR LEDs over the artwork row, lit for real.
    const float gr = services_.backend.compGainReductionDb();
    const int lit = on ? juce::jlimit(0, 10, (int)std::lround(-gr / 2.0f)) : 0;
    for (int i = 0; i < 10; ++i) {
      const float fx = 0.314f + i * 0.0411f;
      const auto c = artPoint(fit, map.art, fx, 0.280f);
      const juce::Colour led = i < 6 ? col(0xff37d67a) : i < 8 ? col(0xfff2c230) : col(0xffc93a3a);
      drawLedOverlay(g, c, i < lit, led, 3.2f);
    }
  }
  drawLedOverlay(g, artPoint(fit, map.art, map.led.first, map.led.second), on,
                 col(map.ledColour));
  if (secondSwitch_ != nullptr) {
    const bool armed = secondSwitch_->boolValue();
    drawLedOverlay(g, artPoint(fit, map.art, map.led2.first, map.led2.second), armed && on,
                   col(0xfff08a24));
    if (armed && !on)  // armed but preamp off: dim amber
      drawLedOverlay(g, artPoint(fit, map.art, map.led2.first, map.led2.second), false,
                     col(0xfff08a24));
  }
}
void PedalboardView::Pedal::resized() {
  const auto& map = artMap();
  const auto fit = artBounds();
  auto hit = [&](std::pair<float, float> pt, int size) {
    const auto c = artPoint(fit, map.art, pt.first, pt.second);
    return juce::Rectangle<int>(size, size).withCentre(c);
  };
  if (style_ == PedalStyle::bossCompact) {
    // Rubber treadle area of the artwork is the switch.
    const auto tl = artPoint(fit, map.art, 0.27f, 0.46f);
    const auto br = artPoint(fit, map.art, 0.80f, 0.76f);
    footswitch_ = {tl, br};
  } else {
    footswitch_ = hit(map.foot, 40);
  }
  secondFootswitch_ = secondSwitch_ != nullptr ? hit(map.foot2, 40) : juce::Rectangle<int>{};
  for (size_t i = 0; i < knobs_.size() && i < map.knobs.size(); ++i) {
    knobs_[i]->setOverlay(true);
    knobs_[i]->setBounds(hit(map.knobs[i], 38));
  }
  for (size_t i = 0; i < sliders_.size() && i < map.sliderX.size(); ++i) {
    sliders_[i]->setOverlay(true, map.sliderCap);
    const auto top = artPoint(fit, map.art, map.sliderX[i], map.sliderTop);
    const auto bottom = artPoint(fit, map.art, map.sliderX[i], map.sliderBottom);
    const int w = style_ == PedalStyle::graphicEq ? 16 : 26;
    sliders_[i]->setBounds(top.x - w / 2, top.y - 6, w, bottom.y - top.y + 12);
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
  // Phase 6: artwork body, live note drawn over its display.
  static const ArtSpec spec{UiBinaryData::afinador_png, UiBinaryData::afinador_pngSize,
                            .220f, .135f, .780f, .885f};
  const auto img = loadArt(spec);
  const auto fit = artFit(getLocalBounds(), img);
  drawArt(g, getLocalBounds(), img);
  // Display area of the artwork (source fractions approx. x .32-.68,
  // y .33-.48): repaint it dark and show the real reading.
  const auto tl = artPoint(fit, spec, 0.325f, 0.335f);
  const auto br = artPoint(fit, spec, 0.675f, 0.475f);
  const juce::Rectangle<int> display{tl, br};
  g.setColour(col(0xff0a0f0c));
  g.fillRoundedRectangle(display.toFloat(), 4.0f);
  const auto reading = TunerReading::parse(services_.backend.getTunerReading());
  juce::String note = "--";
  double cents = 0;
  if (reading.frequency > 20.0 && reading.confidence > 0.5) {
    static const char* names[12] = {"C", "C#", "D", "D#", "E", "F",
                                    "F#", "G", "G#", "A", "A#", "B"};
    const double midi = 69.0 + 12.0 * std::log2(reading.frequency / 440.0);
    const int nearest = juce::roundToInt(midi);
    cents = (midi - nearest) * 100.0;
    note = names[((nearest % 12) + 12) % 12];
  }
  const bool inTune = note != "--" && std::abs(cents) < 6.0;
  g.setColour(inTune ? col(0xff37d67a) : col(0xffb7e6c8));
  g.setFont(Fonts::mono(juce::jmin(30.0f, display.getHeight() * 0.72f), true));
  g.drawText(note, display, juce::Justification::centred, false);
  if (note != "--") {
    const float cx = display.getCentreX() + (float)cents / 50.0f * display.getWidth() * 0.42f;
    g.setColour(inTune ? col(0xff37d67a) : col(0xfff2c230));
    g.fillRect(cx - 1.0f, (float)display.getY() + 3.0f, 2.0f, 7.0f);
  }
  drawLedOverlay(g, artPoint(fit, spec, 0.635f, 0.578f), inTune, col(0xff37d67a));
}
void PedalboardView::TunerPedal::mouseDown(const juce::MouseEvent&) {
  if (onClick)
    onClick();
}

// ---------------------------------------------------------------- amp block
PedalboardView::AmpBlock::AmpBlock(Services& services, ChainScreen& chain)
    : services_(services), chain_(chain), source_(services.backend, "bassAmpSource"),
      ultraLo_(services.backend, "bassHeadUltraLo"),
      ultraHi_(services.backend, "bassHeadUltraHi"), pad_(services.backend, "bassHeadPad") {
  auto knob = [&](const char* id, const char* label, const KnobScale& scale, float def,
                  bool bipolar = false) {
    KnobSpec spec{id, label, &scale, def, help::Key::bassHead, bipolar};
    auto k = std::make_unique<PedalKnob>(services.backend, spec, kInkDark);
    k->setOverlay(true);
    return k;
  };
  gain_ = knob("bassHeadGain", "Gain", scales::driveAmt(), 0.5f);
  master_ = knob("bassHeadMaster", "Master", scales::driveAmt(), 0.5f);
  bass_ = knob("bassHeadBass", "Bass", scales::headBassDb(), 0.5f, true);
  mid_ = knob("bassHeadMid", "Mid", scales::headMidDb(), 20.0f / 30.0f, true);
  freq_ = knob("bassHeadMidFreq", "Freq", scales::headMidFreqSteps(), 0.5f);
  treble_ = knob("bassHeadTreble", "Treble", scales::headTrebleDb(), 20.0f / 35.0f, true);
  for (auto* k : {gain_.get(), bass_.get(), mid_.get(), freq_.get(), treble_.get(), master_.get()})
    addChildComponent(*k);
  addChildComponent(chain_);
  source_.onChange = [this] { syncSource(); };
  ultraLo_.onChange = [this] { repaint(); };
  ultraHi_.onChange = [this] { repaint(); };
  pad_.onChange = [this] { repaint(); };
  syncSource();
}
void PedalboardView::AmpBlock::syncSource() {
  const bool classic = source_.normalised() > 0.5f;
  // Phase 4: the capture chain UI no longer lives squeezed inside this
  // block. Compact capture face; "Abrir captura" expands the full
  // chain over the board (opaque overlay, phase 5).
  chain_.setVisible(false);
  for (auto* k : {gain_.get(), bass_.get(), mid_.get(), freq_.get(), treble_.get(), master_.get()})
    k->setVisible(classic);
  repaint();
}
namespace {
const ArtSpec kHeadArt{UiBinaryData::head300_png, UiBinaryData::head300_pngSize,
                       .030f, .200f, .935f, .855f};
}  // namespace
juce::Rectangle<int> PedalboardView::AmpBlock::artRect() const {
  // Head artwork under the source-switch row, left-aligned.
  auto area = getLocalBounds().reduced(8, 0).withTop(42).withTrimmedBottom(6);
  const auto img = loadArt(kHeadArt);
  if (!img.isValid()) return area;
  const float scale = juce::jmin((float)area.getWidth() / img.getWidth(),
                                 (float)area.getHeight() / img.getHeight());
  const int w = juce::roundToInt(img.getWidth() * scale);
  const int h = juce::roundToInt(img.getHeight() * scale);
  return {area.getX(), area.getBottom() - h, w, h};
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
  const bool classic = source_.normalised() > 0.5f;
  g.setColour(kInkLight);
  g.setFont(Fonts::sans(16, true));
  g.drawText(classic ? "Head 300" : "Amplificador", juce::Rectangle<int>{14, 8, 220, 22},
             juce::Justification::centredLeft, false);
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
    // Compact capture face: name + big button into the full chain.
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
    return;
  }
  // Phase 6: Head 300 front artwork (silver panel), live controls
  // overlaid at the mapped panel positions.
  const auto fit = artRect();
  const auto img = loadArt(kHeadArt);
  g.setColour(juce::Colours::black.withAlpha(0.5f));
  g.fillEllipse(fit.getX() + 6.0f, fit.getBottom() - 5.0f, fit.getWidth() - 12.0f, 9.0f);
  g.drawImage(img, fit.toFloat());
  auto toggleDot = [&](juce::Rectangle<int> hit, bool on) {
    drawLedOverlay(g, hit.getCentre(), on, col(0xff37d67a), 3.0f);
  };
  toggleDot(ultraHiHit_, ultraHi_.boolValue());
  toggleDot(ultraLoHit_, ultraLo_.boolValue());
  toggleDot(padHit_, pad_.boolValue());
  drawLedOverlay(g, artPoint(fit, kHeadArt, 0.745f, 0.370f), true, col(0xff37d67a), 3.0f);
}
void PedalboardView::AmpBlock::resized() {
  captureButton_ = {getWidth() - 196, 10, 88, 26};
  headButton_ = {getWidth() - 100, 10, 88, 26};
  openCapture_ = {getWidth() / 2 - 90, getHeight() - 48, 180, 32};
  const auto fit = artRect();
  auto place = [&](PedalKnob& k, float fx, float fy) {
    const auto c = artPoint(fit, kHeadArt, fx, fy);
    k.setBounds(juce::Rectangle<int>(30, 30).withCentre(c));
  };
  place(*gain_, 0.278f, 0.322f);
  place(*bass_, 0.373f, 0.322f);
  place(*mid_, 0.420f, 0.322f);
  place(*freq_, 0.467f, 0.322f);
  place(*treble_, 0.514f, 0.322f);
  place(*master_, 0.561f, 0.322f);
  auto hit = [&](float fx, float fy, int w, int h) {
    const auto c = artPoint(fit, kHeadArt, fx, fy);
    return juce::Rectangle<int>(w, h).withCentre(c);
  };
  ultraHiHit_ = hit(0.326f, 0.320f, 26, 16);
  ultraLoHit_ = hit(0.326f, 0.355f, 26, 16);
  padHit_ = hit(0.223f, 0.355f, 30, 30);   // -15dB input jack = pad
  powerHit_ = hit(0.828f, 0.335f, 34, 40);
}
void PedalboardView::AmpBlock::mouseDown(const juce::MouseEvent& e) {
  const auto pos = e.getPosition();
  if (captureButton_.contains(pos)) { source_.set(0.0f); return; }
  if (headButton_.contains(pos)) { source_.set(1.0f); return; }
  if (source_.normalised() <= 0.5f) {
    if (openCapture_.contains(pos) && onOpenCapture) onOpenCapture();
    return;
  }
  if (ultraHiHit_.contains(pos)) ultraHi_.set(!ultraHi_.boolValue());
  else if (ultraLoHit_.contains(pos)) ultraLo_.set(!ultraLo_.boolValue());
  else if (padHit_.contains(pos)) pad_.set(!pad_.boolValue());
  repaint();
}

// ---------------------------------------------------------------- cab block
PedalboardView::CabBlock::CabBlock(Services& services)
    : services_(services), power_(services.backend, "bassCabOn"),
      voice_(services.backend, "bassCabVoice"), micParam_(services.backend, "bassCabMic") {
  KnobSpec micSpec{"bassCabMic", "Mic", &scales::percent(), 0.4f, help::Key::bassCab};
  KnobSpec levelSpec{"bassCabLevel", "Level", &scales::percent(), 0.8f, help::Key::bassCab};
  mic_ = std::make_unique<PedalKnob>(services.backend, micSpec, kInkLight);
  level_ = std::make_unique<PedalKnob>(services.backend, levelSpec, kInkLight);
  addAndMakeVisible(*mic_);
  addAndMakeVisible(*level_);
  power_.onChange = [this] { repaint(); };
  voice_.onChange = [this] { repaint(); };
  micParam_.onChange = [this] { repaint(); };  // mic drawing follows the knob
}
void PedalboardView::CabBlock::paint(juce::Graphics& g) {
  // Approved preview (previa-caixas.png): each cabinet drawn at its
  // own format and relative size, base-aligned on a stage at the
  // left of the block, microphone in front following the Mic knob;
  // voice selector + Mic/Level/IR/power in a column at the right,
  // never covering the cabinet. No brands/logos: generic badge.
  auto box = getLocalBounds().toFloat();
  g.setColour(juce::Colours::black.withAlpha(0.55f));
  g.fillRoundedRectangle(box.translated(0, 5).expanded(2), 10.0f);
  g.setColour(col(0xff1d1f24));
  g.fillRoundedRectangle(box, 9.0f);
  g.setColour(kInkLight.withAlpha(0.18f));
  g.drawRoundedRectangle(box.reduced(0.5f), 9.0f, 1.2f);

  static const char* labels[6] = {"Geladeira 8x10", "DB 4x10", "Italiana 4x10",
                                  "1x15",          "DI",     "IR"};
  static const int voiceIdx[6] = {0, 1, 5, 2, 3, 4};
  const int selVoice = juce::roundToInt(voice_.normalised() * 5.0f);
  const char* voiceName = "Caixa";
  for (int i = 0; i < 6; ++i)
    if (voiceIdx[i] == selVoice) voiceName = labels[i];

  // ---- stage (left) ----
  const int ctrlX = getWidth() - 168;
  const auto stage = juce::Rectangle<int>{8, 8, ctrlX - 18, getHeight() - 16};
  const float floorY = (float)stage.getBottom() - 4.0f;
  g.setColour(kInkLight.withAlpha(0.14f));
  g.fillRect((float)stage.getX(), floorY, (float)stage.getWidth(), 1.2f);

  // Real relative sizes (cm) from the approved preview.
  struct CabSpec { float wCm, hCm; uint32_t grille; int cols, rows; bool piping, tweeter; };
  const CabSpec spec = selVoice == 0 ? CabSpec{66, 122, 0xff5d7183, 2, 4, false, false}
                       : selVoice == 1 ? CabSpec{61, 61, 0xff17181a, 2, 2, true, true}
                       : selVoice == 5 ? CabSpec{58, 58, 0xffa79b85, 2, 2, false, false}
                       : selVoice == 2 ? CabSpec{61, 46, 0xff1b1c1f, 1, 1, false, false}
                       : selVoice == 4 ? CabSpec{58, 58, 0xff3a3d44, 2, 2, false, false}
                                       : CabSpec{48, 32, 0xff26282e, 0, 0, false, false};  // DI
  const float pxPerCm = juce::jmin((floorY - stage.getY()) / 122.0f,
                                   (stage.getWidth() - 14) / 66.0f);
  const float cabW = spec.wCm * pxPerCm;
  const float cabH = spec.hCm * pxPerCm;
  const float cabX = stage.getCentreX() - cabW * 0.5f;
  const float cabY = floorY - cabH;
  const auto cab = juce::Rectangle<float>{cabX, cabY, cabW, cabH};

  // Floor shadow + depth (top/right side faces).
  g.setColour(juce::Colours::black.withAlpha(0.5f));
  g.fillEllipse(cabX - 6, floorY - 4, cabW + 16, 9.0f);
  juce::Path side;
  side.startNewSubPath(cab.getRight(), cab.getY());
  side.lineTo(cab.getRight() + 7, cab.getY() - 6);
  side.lineTo(cab.getRight() + 7, cab.getBottom() - 6);
  side.lineTo(cab.getRight(), cab.getBottom());
  side.closeSubPath();
  g.setColour(col(0xff0e0f11));
  g.fillPath(side);
  juce::Path top;
  top.startNewSubPath(cab.getX(), cab.getY());
  top.lineTo(cab.getX() + 7, cab.getY() - 6);
  top.lineTo(cab.getRight() + 7, cab.getY() - 6);
  top.lineTo(cab.getRight(), cab.getY());
  top.closeSubPath();
  g.setColour(col(0xff26282d));
  g.fillPath(top);

  // Tolex cabinet body.
  g.setColour(col(0xff141518));
  g.fillRoundedRectangle(cab, 3.0f);
  drawMetalTexture(g, cab.toNearestInt().reduced(1), kInkLight);

  if (selVoice == 3) {  // DI: panel with XLR socket, no grille/mic
    const auto c = cab.getCentre();
    g.setColour(col(0xff2c2f36));
    g.fillRoundedRectangle(cab.reduced(3), 5.0f);
    g.setColour(kInkLight.withAlpha(0.4f));
    g.drawRoundedRectangle(cab.reduced(3.5f), 5.0f, 1.2f);
    g.setColour(col(0xff0c0d10));
    g.fillEllipse(juce::Rectangle<float>(34, 34).withCentre({c.x - 16, c.y - 4}));
    g.setColour(col(0xffc9c9cf));
    g.drawEllipse(juce::Rectangle<float>(34, 34).withCentre({c.x - 16, c.y - 4}), 1.6f);
    for (int i = 0; i < 3; ++i) {
      const float a = juce::degreesToRadians(90.0f + i * 120.0f);
      g.fillEllipse(c.x - 16 + std::cos(a) * 8 - 2.2f, c.y - 4 + std::sin(a) * 8 - 2.2f, 4.4f,
                    4.4f);
    }
    g.setColour(kInkLight);
    g.setFont(Fonts::sans(16, true));
    g.drawText("DI", juce::Rectangle<int>{(int)c.x + 8, (int)c.y - 16, 36, 24},
               juce::Justification::centred, false);
  } else {
    const auto grille = cab.reduced(5.0f);
    // Speakers behind the cloth.
    g.setColour(col(0xff0b0b0d));
    g.fillRect(grille);
    const float cellW = grille.getWidth() / (float)spec.cols;
    const float cellH = grille.getHeight() / (float)spec.rows;
    const float r = juce::jmin(cellW, cellH) * 0.46f;
    for (int row = 0; row < spec.rows; ++row)
      for (int colI = 0; colI < spec.cols; ++colI) {
        const juce::Point<float> c{grille.getX() + cellW * (colI + 0.5f),
                                   grille.getY() + cellH * (row + 0.5f)};
        g.setColour(col(0xff2a2b30));
        g.fillEllipse(juce::Rectangle<float>(r * 2, r * 2).withCentre(c));
        juce::ColourGradient cone(col(0xff4a4c54), c.x - r * 0.3f, c.y - r * 0.3f,
                                  col(0xff0a0a0c), c.x + r, c.y + r, true);
        g.setGradientFill(cone);
        g.fillEllipse(juce::Rectangle<float>(r * 1.78f, r * 1.78f).withCentre(c));
        juce::ColourGradient cap(col(0xff676a72), c.x - r * 0.15f, c.y - r * 0.15f,
                                 col(0xff17181a), c.x + r * 0.4f, c.y + r * 0.4f, true);
        g.setGradientFill(cap);
        g.fillEllipse(juce::Rectangle<float>(r * 0.66f, r * 0.66f).withCentre(c));
      }
    if (spec.tweeter) {
      const auto c = grille.getCentre();
      g.setColour(col(0xff3c3e45));
      g.fillEllipse(juce::Rectangle<float>(13, 13).withCentre(c));
      g.setColour(col(0xff101114));
      g.fillEllipse(juce::Rectangle<float>(7, 7).withCentre(c));
    }
    // Woven grille cloth over the speakers (voice colour, translucent
    // so the cones stay visible, plus the weave).
    g.setColour(col(spec.grille).withAlpha(0.62f));
    g.fillRect(grille);
    g.setColour(kInkLight.withAlpha(0.07f));
    for (float x = grille.getX() + 2; x < grille.getRight() - 2; x += 3.5f)
      g.fillRect(x, grille.getY() + 1, 1.1f, grille.getHeight() - 2);
    g.setColour(juce::Colours::black.withAlpha(0.16f));
    for (float y = grille.getY() + 2; y < grille.getBottom() - 2; y += 3.5f)
      g.fillRect(grille.getX() + 1, y, grille.getWidth() - 2, 1.0f);
    if (spec.piping) {
      g.setColour(col(0xffe8e4da).withAlpha(0.9f));
      g.drawRect(grille.reduced(2.5f), 1.6f);
    }
    g.setColour(kInkLight.withAlpha(0.3f));
    g.drawRect(grille, 1.0f);
    // Generic badge, top-left (no brand).
    const auto badge = juce::Rectangle<float>{grille.getX() + 6, grille.getY() + 6, 17, 17};
    g.setColour(col(0xfff2efe8));
    g.fillRoundedRectangle(badge, 2.0f);
    g.setColour(col(0xff141518));
    for (float d : {12.0f, 8.0f, 4.0f})
      g.drawEllipse(juce::Rectangle<float>(d, d).withCentre(badge.getCentre()), 1.4f);
    if (selVoice == 4) {  // IR: file name plate on the grille
      const juce::String irName = services_.backend.cabIrName();
      auto plate = juce::Rectangle<float>{grille.getX() + 6, grille.getBottom() - 24,
                                          grille.getWidth() - 12, 18};
      g.setColour(col(0xff0c0d10).withAlpha(0.88f));
      g.fillRoundedRectangle(plate, 4.0f);
      g.setColour(kInkLight);
      g.setFont(Fonts::mono(9));
      g.drawText(irName.isEmpty() ? "sem IR" : irName, plate.toNearestInt().reduced(5, 0),
                 juce::Justification::centred, true);
    }
    // Microphone in front; horizontal position follows the Mic knob.
    const float micX = cab.getCentreX() + (micParam_.normalised() - 0.5f) * cabW * 0.72f;
    const float micY = cab.getBottom() - cabH * 0.42f;
    juce::Path cablePath;
    cablePath.startNewSubPath(micX, micY + 26);
    cablePath.cubicTo(micX + 3, micY + 44, micX - 12, floorY - 16, micX - 18, floorY - 1);
    g.setColour(juce::Colours::black.withAlpha(0.85f));
    g.strokePath(cablePath, juce::PathStrokeType(2.2f, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
    g.setColour(col(0xffb8ab94));  // condenser body
    g.fillRoundedRectangle(micX - 5.5f, micY - 4, 11.0f, 30.0f, 5.0f);
    g.setColour(col(0xff8d8271));  // capsule grille
    g.fillRoundedRectangle(micX - 5.5f, micY - 18, 11.0f, 17.0f, 5.0f);
    g.setColour(juce::Colours::black.withAlpha(0.25f));
    for (int i = 0; i < 4; ++i)
      g.fillRect(micX - 4.5f, micY - 15 + i * 3.6f, 9.0f, 1.0f);
    g.setColour(col(0xff2c2c30));  // shock-mount band
    g.fillRect(micX - 6.5f, micY + 8, 13.0f, 4.5f);
    g.setColour(juce::Colours::white.withAlpha(0.35f));
    g.fillRect(micX - 3.5f, micY - 16, 2.0f, 40.0f);
  }
  // Metal corner protectors.
  g.setColour(col(0xffc9c9cf).withAlpha(0.85f));
  for (auto corner : {cab.getTopLeft(), cab.getTopRight(), cab.getBottomLeft(),
                      cab.getBottomRight()}) {
    const float sx = corner.x == cab.getX() ? 1.0f : -1.0f;
    const float sy = corner.y == cab.getY() ? 1.0f : -1.0f;
    g.fillRect(corner.x + (sx > 0 ? 0.0f : -9.0f), corner.y + (sy > 0 ? 0.0f : -2.0f), 9.0f,
               2.0f);
    g.fillRect(corner.x + (sx > 0 ? 0.0f : -2.0f), corner.y + (sy > 0 ? 0.0f : -9.0f), 2.0f,
               9.0f);
  }
  if (!power_.boolValue()) {  // bypassed: cabinet dimmed
    g.setColour(col(0xff1d1f24).withAlpha(0.55f));
    g.fillRoundedRectangle(cab.expanded(0, 2), 3.0f);
  }
  if (irError_.isNotEmpty()) {
    g.setColour(col(0xffe06c5a));
    g.setFont(Fonts::mono(9));
    g.drawText(irError_, juce::Rectangle<int>{stage.getX(), stage.getY(), stage.getWidth(), 26},
               juce::Justification::centredTop, true);
  }

  // ---- controls column (right) ----
  g.setColour(col(0xfff5e8d5));
  g.setFont(Fonts::sans(14, true));
  g.drawText(juce::String("Caixa \u00b7 ") + voiceName,
             juce::Rectangle<int>{ctrlX, 6, getWidth() - ctrlX - 8, 20},
             juce::Justification::centredLeft, false);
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
  drawFootswitch(g, footswitch_, power_.boolValue(), col(0xff37d67a));
}
void PedalboardView::CabBlock::resized() {
  const int ctrlX = getWidth() - 168;
  const int bw = 78;
  for (int i = 0; i < 6; ++i)
    voiceButtons_[static_cast<size_t>(i)] = {ctrlX + (i % 2) * (bw + 6), 30 + (i / 2) * 23, bw,
                                             20};
  mic_->setBounds(ctrlX + 8, 100, 54, 56);
  level_->setBounds(ctrlX + 72, 100, 54, 56);
  loadIrButton_ = {ctrlX, getHeight() - 26, 104, 20};
  footswitch_ = {getWidth() - 42, getHeight() - 32, 28, 28};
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
    : services_(services), chain_(services), amp_(services, chain_), cab_(services), tuner_(services),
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
  // Shelf miniatures keep each artwork's aspect (wide synth/preamp
  // stay wide and short, compacts narrow and tall).
  std::vector<int> shelfWidths;
  int shelfTotal = gap * juce::jmax(0, (int)shelf.size() - 1);
  for (int pedalId : shelf) {
    auto& pedal = pedals_[static_cast<size_t>(pedalId)];
    const float aspect = (float)pedal->naturalWidth() / (float)pedal->naturalHeight();
    const int w = juce::jlimit(44, 150, juce::roundToInt(shelfArea_.getHeight() * aspect));
    shelfWidths.push_back(w);
    shelfTotal += w;
  }
  int sx = shelfArea_.getCentreX() - shelfTotal / 2;
  for (size_t i = 0; i < shelf.size(); ++i) {
    auto& pedal = pedals_[static_cast<size_t>(shelf[i])];
    pedal->setShelfMode(true);
    pedal->setVisible(true);
    pedal->setBounds(sx, shelfArea_.getY(), shelfWidths[i], shelfArea_.getHeight());
    sx += shelfWidths[i] + gap;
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
  auto top = inner.removeFromTop(200);
  cab_.setBounds(top.removeFromRight(380));
  top.removeFromRight(14);
  amp_.setBounds(top);
  inner.removeFromTop(12);
  shelfArea_ = inner.removeFromBottom(76);
  inner.removeFromBottom(24);  // shelf label strip
  auto chain = inner;
  tuner_.setBounds(chain.removeFromLeft(128));
  chain.removeFromLeft(12);
  for (int slot = 0; slot < bassboard::kCount; ++slot)
    slots_[static_cast<size_t>(slot)] = chain;
  layoutPedals(false);
}

}  // namespace t3k::ui
