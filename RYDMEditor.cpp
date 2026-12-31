#include "RYDMEditor.h"
#include "IControls.h"
#include "RYDMControls.h"
#include "RYDMLayout.h"
#include "RYDMTheme.h"
#include "config.h"

using namespace iplug::igraphics;

namespace rydm_ui {
void AttachEditor(IGraphics& g,
                  RYDMReactor*& reactor,
                  const std::atomic<float>* inputWave,
                  const std::atomic<float>* outputWave,
                  const std::atomic<unsigned>* waveWrite,
                  std::vector<IControl*>& individualControls,
                  std::vector<IControl*>& fullTrackControls)
{
  // Load the bundled font before attaching any text controls. The previous build
  // referenced font IDs that were never registered, so much of the UI rendered blank.
  const bool fontLoaded = g.LoadFont("Roboto-Regular", ROBOTO_FN);
  (void) fontLoaded; // IText safely falls back to the platform font if unavailable.
  const IBitmap background = g.LoadBitmap(BACKGROUND_FN, 1, false);
  // AttachBackground() blindly constructs an IBitmapControl even when the
  // resource is missing. Guard the bitmap to avoid a null-backed draw control.
  if(background.IsValid())
    g.AttachControl(new IBitmapControl(0.f, 0.f, background, iplug::kNoParameter, EBlend::Default));

  // Branding uses iPlug's guaranteed default font until the bundled font assets
  // are registered as real resources. Unregistered font IDs made these labels vanish.
  g.AttachControl(new ITextControl(IRECT(58, 25, 420, 84), "RYDM", IText(43.f, kText, "Roboto-Regular")));
  g.AttachControl(new ITextControl(IRECT(930, 38, 1218, 78), "by waytoojayy",
                                   IText(22.f, kMuted, "Roboto-Regular", EAlign::Far)));
  g.AttachControl(new ITextControl(IRECT(60, 101, 540, 126),
                                   "TRANSIENT  /  TAIL SHAPING", IText(10.f, kMuted, "Roboto-Regular")));

  auto* mode = new IVTabSwitchControl(IRECT(930, 105, 1218, 145), 0,
                                      {"INDIVIDUAL", "FULL TRACK"}, "",
                                      TabStyle());
  g.AttachControl(mode);

  reactor = new RYDMReactor(IRECT(64, 174, 1216, 346),
                            inputWave, outputWave, waveWrite);
  g.AttachControl(reactor);
  g.AttachControl(new ITextControl(IRECT(65, 351, 265, 372),
                                  "INPUT  /  MUTED GREY", IText(9.f, kMuted, "Roboto-Regular")));
  g.AttachControl(new ITextControl(IRECT(265, 351, 490, 372),
                                  "OUTPUT  /  BURNT ORANGE", IText(9.f, kOrange, "Roboto-Regular")));

  auto addKnob = [&](int param, const char* label, const IRECT& r,
                     std::vector<IControl*>& group) {
    auto* c = new IVKnobControl(r, param, label, KnobStyle(), false, false);
    g.AttachControl(c);
    group.push_back(c);
  };
  auto addShape = [&](int param, const IRECT& r, std::vector<IControl*>& group) {
    auto* c = new IVTabSwitchControl(r, param, {"SHARP", "MED", "SLOW"},
                                     "", TabStyle());
    g.AttachControl(c);
    group.push_back(c);
  };

  // Individual mode: five evenly spaced controls with response selectors below the first three.
  addKnob(1, "SAUCE", IRECT(105, 420, 215, 530), individualControls);
  addKnob(3, "BOUNCE", IRECT(330, 420, 440, 530), individualControls);
  addKnob(5, "TAIL", IRECT(555, 420, 665, 530), individualControls);
  addKnob(27, "THRESHOLD", IRECT(780, 420, 890, 530), individualControls);
  addKnob(8, "SATURATION", IRECT(1005, 420, 1115, 530), individualControls);
  addShape(2, IRECT(105, 544, 215, 577), individualControls);
  addShape(4, IRECT(330, 544, 440, 577), individualControls);
  addShape(6, IRECT(555, 544, 665, 577), individualControls);

  auto* freq = new IVTabSwitchControl(IRECT(330, 625, 890, 661), 7,
                                      {"LOW", "MID", "HIGH", "ALL"},
                                      "", TabStyle());
  g.AttachControl(freq);
  individualControls.push_back(freq);
  auto* individualLabel = new ITextControl(IRECT(62, 628, 300, 656),
                                           "INDIVIDUAL TRACK", IText(10.f, kMuted));
  g.AttachControl(individualLabel);
  individualControls.push_back(individualLabel);

  // Full Track: three equal-width bands, each with its own dynamics controls.
  const int starts[3] = {9, 15, 21};
  const int thresholdParams[3] = {28, 29, 30};
  const char* names[3] = {"LOW", "MID", "HIGH"};
  for (int band = 0; band < 3; ++band) {
    const float x = 70.f + band * 390.f;
    auto* title = new ITextControl(IRECT(x, 410, x + 345.f, 444),
                                   names[band], IText(15.f, kText, "Roboto-Regular"));
    g.AttachControl(title);
    fullTrackControls.push_back(title);

    addKnob(starts[band], "SAUCE", IRECT(x + 5.f, 455, x + 85.f, 535), fullTrackControls);
    addKnob(starts[band] + 2, "BOUNCE", IRECT(x + 90.f, 455, x + 170.f, 535), fullTrackControls);
    addKnob(starts[band] + 4, "TAIL", IRECT(x + 175.f, 455, x + 255.f, 535), fullTrackControls);
    addKnob(thresholdParams[band], "THRESHOLD", IRECT(x + 265.f, 455, x + 345.f, 535), fullTrackControls);
    addShape(starts[band] + 1, IRECT(x + 5.f, 550, x + 85.f, 581), fullTrackControls);
    addShape(starts[band] + 3, IRECT(x + 90.f, 550, x + 170.f, 581), fullTrackControls);
    addShape(starts[band] + 5, IRECT(x + 175.f, 550, x + 255.f, 581), fullTrackControls);
  }

  addKnob(8, "SATURATION", IRECT(585, 610, 695, 720), fullTrackControls);

  auto* fullLabel = new ITextControl(IRECT(70, 653, 370, 681),
                                     "FULL TRACK  /  THREE-BAND CONTROL",
                                     IText(10.f, kMuted));
  g.AttachControl(fullLabel);
  fullTrackControls.push_back(fullLabel);

  // Individual Track is the default parameter state; hide the inactive bank
  // immediately instead of waiting for the first idle callback.
  for(auto* control : fullTrackControls)
    if(control) control->Hide(true);
}
} // namespace rydm_ui
