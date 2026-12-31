#include "RYDM.h"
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
  g.AttachControl(new ITextControl(IRECT(58, 25, 1218, 84), "by waytoojayy",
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

  // Individual mode: six controls across the row; TENSION sits beside Saturation.
  const int individualParams[6]={kSauce,kBounce,kTail,kThreshold,kSaturation,kTension};
  const char* individualNames[6]={"SAUCE","BOUNCE","TAIL","THRESHOLD","SATURATION","TENSION"};
  for(int i=0;i<6;++i) {
    const float x=40.f+i*200.f;
    addKnob(individualParams[i],individualNames[i],IRECT(x,420,x+100.f,530),individualControls);
  }
  addShape(kSauceShape, IRECT(40, 544, 140, 577), individualControls);
  addShape(kBounceShape, IRECT(240, 544, 340, 577), individualControls);
  addShape(kTailShape, IRECT(440, 544, 540, 577), individualControls);

  auto* freq = new IVTabSwitchControl(IRECT(330, 625, 890, 661), 7,
                                      {"LOW", "MID", "HIGH", "ALL"},
                                      "", TabStyle());
  g.AttachControl(freq);
  individualControls.push_back(freq);
  auto* individualLabel = new ITextControl(IRECT(62, 628, 300, 656),
                                           "INDIVIDUAL TRACK", IText(10.f, kMuted));
  g.AttachControl(individualLabel);
  individualControls.push_back(individualLabel);

  // Full Track: five independent controls in each frequency band.
  const int starts[3]={kLowSauce,kMidSauce,kHighSauce};
  const int thresholdParams[3]={kLowThreshold,kMidThreshold,kHighThreshold};
  const int tensionParams[3]={kLowTension,kMidTension,kHighTension};
  const char* names[3]={"LOW","MID","HIGH"};
  const char* knobNames[5]={"SAUCE","BOUNCE","TAIL","THRESHOLD","TENSION"};
  for(int band=0;band<3;++band) {
    const float x=70.f+band*390.f;
    auto* title=new ITextControl(IRECT(x,410,x+345.f,444),names[band],IText(15.f,kText,"Roboto-Regular"));
    g.AttachControl(title); fullTrackControls.push_back(title);
    const int params[5]={starts[band],starts[band]+2,starts[band]+4,thresholdParams[band],tensionParams[band]};
    for(int k=0;k<5;++k) {
      const float left=x+k*69.f;
      addKnob(params[k],knobNames[k],IRECT(left,455,left+65.f,520),fullTrackControls);
    }
    addShape(starts[band]+1,IRECT(x,535,x+65.f,566),fullTrackControls);
    addShape(starts[band]+3,IRECT(x+69.f,535,x+134.f,566),fullTrackControls);
    addShape(starts[band]+5,IRECT(x+138.f,535,x+203.f,566),fullTrackControls);
  }

  addKnob(kSaturation,"SATURATION",IRECT(570,625,680,735),fullTrackControls);
  addKnob(kTension,"GLOBAL TENSION",IRECT(720,625,830,735),fullTrackControls);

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
