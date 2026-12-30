#pragma once
#include "IControls.h"
#include "RYDMTheme.h"

namespace rydm_ui {

// A shared palette for the vector controls. Frames are deliberately disabled:
// the previous default iPlug style drew a rectangle around every control,
// creating the boxed/overlapping appearance in the first editor build.
inline iplug::igraphics::IVStyle KnobStyle()
{
  using namespace iplug::igraphics;
  IVStyle s = DEFAULT_STYLE;
  s.showValue = false;
  s.showLabel = true;
  s.drawFrame = false;
  s.drawShadows = true;
  s.emboss = false;
  s.roundness = 0.35f;
  s.widgetFrac = 0.72f;
  s.labelOrientation = EOrientation::North;
  s.labelText = IText(11.f, kText, "Roboto-Regular");
  s.valueText = IText(10.f, kMuted, "Roboto-Regular");
  s.colorSpec = IVColorSpec({
    IColor(255, 18, 19, 21),  // background / knob face
    IColor(255, 145, 148, 151), // inactive
    IColor(255, 190, 82, 43), // active
    IColor(0, 0, 0, 0),       // no rectangular frame
    IColor(255, 226, 119, 72),// hover
    IColor(170, 0, 0, 0),     // contact shadow
    IColor(255, 50, 52, 55),
    IColor(255, 88, 89, 91),
    IColor(255, 190, 82, 43)
  });
  return s;
}

inline iplug::igraphics::IVStyle TabStyle()
{
  using namespace iplug::igraphics;
  IVStyle s = DEFAULT_STYLE;
  s.showValue = false;
  s.showLabel = false;
  s.drawFrame = false;
  s.drawShadows = false;
  s.emboss = false;
  s.roundness = 0.45f;
  s.colorSpec = IVColorSpec({
    IColor(255, 20, 21, 23),
    IColor(255, 132, 135, 139),
    IColor(255, 190, 82, 43),
    IColor(0, 0, 0, 0),
    IColor(255, 220, 112, 70),
    IColor(0, 0, 0, 0),
    IColor(255, 40, 41, 43),
    IColor(255, 58, 59, 61),
    IColor(255, 190, 82, 43)
  });
  return s;
}

} // namespace rydm_ui
