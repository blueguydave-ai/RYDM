#pragma once

#include "IControl.h"
#include <atomic>
#include <cstddef>

class RYDMReactor final : public iplug::igraphics::IControl
{
public:
  static constexpr unsigned kSamples = 256;

  RYDMReactor(const iplug::igraphics::IRECT& bounds,
              const std::atomic<float>* input,
              const std::atomic<float>* output,
              const std::atomic<unsigned>* writeIndex);

  void Draw(iplug::igraphics::IGraphics& g) override;
  void OnMouseOver(float x, float y, const iplug::igraphics::IMouseMod& mod) override;
  void OnMouseOut() override;

private:
  const std::atomic<float>* mInput;
  const std::atomic<float>* mOutput;
  const std::atomic<unsigned>* mWriteIndex;
  bool mRippleActive = false;
  float mRipplePhase = 0.f;
  float mRippleX = 0.f;
  float mRippleY = 0.f;
  float mIdlePhase = 0.f;
};
