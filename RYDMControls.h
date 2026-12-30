#pragma once
#include "IControls.h"
#include "RYDMTheme.h"
namespace rydm_ui {
inline iplug::igraphics::IVStyle KnobStyle() {
  auto s=iplug::igraphics::DEFAULT_STYLE;
  s.showValue=false; s.showLabel=true; s.drawShadows=true; s.emboss=true;
  return s;
}
}
