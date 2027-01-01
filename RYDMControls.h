#pragma once
#include "IControls.h"
#include "RYDMTheme.h"

namespace rydm_ui {

// Controls use transparent bounds: the rotary hardware should read as an
// isolated object over the artwork, never as a widget sitting in a black tile.
inline iplug::igraphics::IVStyle KnobStyle()
{
  using namespace iplug::igraphics;
  IVStyle s = DEFAULT_STYLE;
  s.showValue = false;
  s.showLabel = true;
  s.drawFrame = false;
  s.drawShadows = true;
  s.emboss = false;
  s.roundness = 0.5f;
  s.widgetFrac = 0.78f;
  s.labelOrientation = EOrientation::North;
  s.labelText = IText(11.f, kText, "Roboto-Regular");
  s.valueText = IText(10.f, kMuted, "Roboto-Regular");
  s.colorSpec = IVColorSpec({
    IColor(0, 0, 0, 0),          // transparent control bounds: no black square
    IColor(255, 31, 33, 36),     // matte graphite knob face
    IColor(255, 190, 82, 43),    // burnt-orange active indicator
    IColor(110, 205, 208, 211),  // restrained metallic edge
    IColor(255, 224, 119, 76),   // brighter interaction state
    IColor(105, 0, 0, 0),        // lighter contact shadow; depth remains visible
    IColor(255, 45, 47, 50),     // outer bevel / edge shade
    IColor(255, 17, 18, 20),     // recessed inner edge
    IColor(255, 190, 82, 43)     // orange accent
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
  s.roundness = 0.5f;
  s.valueText = IText(10.f, kText, "Roboto-Regular");
  s.colorSpec = IVColorSpec({
    IColor(0, 0, 0, 0),           // transparent control bounds
    IColor(235, 35, 37, 40),      // smoked-charcoal inactive segment
    IColor(255, 190, 82, 43),    // burnt-orange selected segment
    IColor(90, 190, 193, 197),   // faint segment separation
    IColor(255, 220, 112, 70),   // hover
    IColor(0, 0, 0, 0),
    IColor(255, 45, 47, 50),
    IColor(255, 25, 27, 29),
    IColor(255, 190, 82, 43)
  });
  return s;
}

} // namespace rydm_ui
