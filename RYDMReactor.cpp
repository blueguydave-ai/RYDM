#include "RYDMReactor.h"
#include "IGraphics.h"
#include <algorithm>
#include <cmath>

using namespace iplug::igraphics;

namespace {
constexpr float kPi = 3.14159265358979323846f;
inline float Clamp(float v, float lo, float hi)
{
  return std::max(lo, std::min(hi, v));
}
}

RYDMReactor::RYDMReactor(const IRECT& bounds,
                         const std::atomic<float>* input,
                         const std::atomic<float>* output,
                         const std::atomic<unsigned>* writeIndex)
: IControl(bounds)
, mInput(input)
, mOutput(output)
, mWriteIndex(writeIndex)
{
}

void RYDMReactor::OnMouseOver(float x, float y, const IMouseMod& mod)
{
  IControl::OnMouseOver(x, y, mod);
  mPointerNear = true;
  mRippleActive = true;
  mRipplePhase = 0.f;
  SetDirty(false);
}

void RYDMReactor::OnMouseOut()
{
  IControl::OnMouseOut();
  mPointerNear = false;
  SetDirty(false);
}

void RYDMReactor::Draw(IGraphics& g)
{
  const IRECT r = mRECT;
  const float midY = (r.T + r.B) * 0.5f;
  const float halfH = std::max(1.f, r.H() * 0.43f);
  const unsigned write = mWriteIndex ? mWriteIndex->load(std::memory_order_relaxed) : 0u;
  float signalPeak = 0.f;

  // Frameless waveform: the source and processed signals share one time axis.
  for (unsigned i = 1; i < kSamples; ++i)
  {
    const unsigned a = (write + i - 1u) % kSamples;
    const unsigned b = (write + i) % kSamples;
    const float x1 = r.L + (r.W() * float(i - 1u) / float(kSamples - 1u));
    const float x2 = r.L + (r.W() * float(i) / float(kSamples - 1u));

    const float in1 = mInput ? Clamp(mInput[a].load(std::memory_order_relaxed), -1.f, 1.f) : 0.f;
    const float in2 = mInput ? Clamp(mInput[b].load(std::memory_order_relaxed), -1.f, 1.f) : 0.f;
    const float out1 = mOutput ? Clamp(mOutput[a].load(std::memory_order_relaxed), -1.f, 1.f) : 0.f;
    const float out2 = mOutput ? Clamp(mOutput[b].load(std::memory_order_relaxed), -1.f, 1.f) : 0.f;
    signalPeak = std::max(signalPeak, std::max(std::max(std::abs(in1), std::abs(in2)), std::max(std::abs(out1), std::abs(out2))));

    const float inAlpha = 105.f + 45.f * std::min(1.f, std::max(std::abs(in1), std::abs(in2)));
    const float outAlpha = 145.f + 80.f * std::min(1.f, std::max(std::abs(out1), std::abs(out2)));
    g.DrawLine(IColor((int)inAlpha, 137, 141, 146), x1, midY - in1 * halfH, x2, midY - in2 * halfH, nullptr, 1.15f);
    g.DrawLine(IColor((int)outAlpha, 190, 82, 43), x1, midY - out1 * halfH, x2, midY - out2 * halfH, nullptr, 1.7f);
  }

  // Silence gets a restrained breathing baseline, never a fabricated waveform.
  if (signalPeak < 0.0025f)
  {
    mIdlePhase += 0.035f;
    const float breath = 0.5f + 0.5f * std::sin(mIdlePhase);
    const int alpha = 12 + (int)(12.f * breath);
    g.DrawLine(IColor(alpha, 125, 92, 76), r.L, midY, r.R, midY, nullptr, 1.2f);
  }

  // A cursor-triggered ripple expands and fades after the pointer leaves.
  if (mRippleActive)
  {
    const float radius = 18.f + mRipplePhase * 92.f;
    const int alpha = (int) Clamp(70.f * (1.f - mRipplePhase), 0.f, 70.f);
    g.DrawCircle(IColor(alpha, 190, 82, 43), (r.L + r.R) * 0.5f, midY, radius, nullptr, 1.f);
    mRipplePhase = std::min(1.f, mRipplePhase + 0.035f);
    if (mRipplePhase >= 1.f) mRippleActive = false;
  }
}
