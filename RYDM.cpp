#include "RYDM.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"
#include <cmath>
#include <algorithm>

namespace
{
constexpr double kPi = 3.14159265358979323846;
inline double Clamp(double x, double lo, double hi) { return std::max(lo, std::min(hi, x)); }
inline double SmoothStep(double current, double target, double coeff)
{
  return current + coeff * (target - current);
}
}

RYDM::RYDM(const InstanceInfo& info)
: Plugin(info, MakeConfig(kNumParams, 1))
{
  GetParam(kBounce)->InitDouble("Bounce", 0.0, -100.0, 100.0, 0.1, "%");
  GetParam(kSauce)->InitDouble("Sauce", 0.0, -100.0, 100.0, 0.1, "%");
  GetParam(kChilli)->InitDouble("Chilli", 0.0, 0.0, 100.0, 0.1, "%");
  GetParam(kGroove)->InitDouble("Groove", 50.0, 0.0, 100.0, 0.1, "%");
  GetParam(kJuice)->InitDouble("Juice", 0.0, 0.0, 100.0, 0.1, "%");
  GetParam(kLevel)->InitDouble("Level", 0.0, -18.0, 18.0, 0.01, "dB");
  GetParam(kMix)->InitDouble("Mix", 100.0, 0.0, 100.0, 0.1, "%");

#if IPLUG_EDITOR
  mMakeGraphicsFunc = [&]() {
    return MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS, GetScaleForScreen(PLUG_WIDTH, PLUG_HEIGHT));
  };
  mLayoutFunc = [&](IGraphics* g) {
    g->AttachCornerResizer(EUIResizerMode::Scale, false);
    g->AttachPanelBackground(IColor(255, 10, 12, 18));
    const IRECT b = g->GetBounds();
    g->AttachControl(new ITextControl(IRECT(34, 22, 520, 78), "RYDM", IText(42, IColor(255, 242, 245, 250), "Arial", ETextStyle::Bold)));
    g->AttachControl(new ITextControl(IRECT(38, 75, 520, 103), "by waytoojayy  /  MAKE IT HIT DIFFERENT", IText(12, IColor(255, 245, 133, 46), "Arial", ETextStyle::Bold)));
    g->AttachControl(new ITextControl(IRECT(690, 35, 860, 65), "SONIC CHARACTER", IText(11, IColor(255, 125, 143, 164), "Arial", ETextStyle::Bold)));
    g->AttachControl(new ITextControl(IRECT(38, 130, 860, 164), "Shape the feel. Find the sweet spot. Make it unforgettable.", IText(16, IColor(255, 190, 199, 211))));
    const float knob = 112.f;
    const float y = 215.f;
    const float start = 105.f;
    const float step = 137.f;
    const IColor accent(255, 245, 133, 46);
    g->AttachControl(new IVKnobControl(IRECT(start + step*0, y, start + step*0 + knob, y + knob), kBounce, "BOUNCE", accent));
    g->AttachControl(new IVKnobControl(IRECT(start + step*1, y, start + step*1 + knob, y + knob), kSauce, "SAUCE", accent));
    g->AttachControl(new IVKnobControl(IRECT(start + step*2, y, start + step*2 + knob, y + knob), kChilli, "CHILLI", accent));
    g->AttachControl(new IVKnobControl(IRECT(start + step*3, y, start + step*3 + knob, y + knob), kGroove, "GROOVE", accent));
    g->AttachControl(new IVKnobControl(IRECT(start + step*4, y, start + step*4 + knob, y + knob), kJuice, "JUICE", accent));
    g->AttachControl(new IVKnobControl(IRECT(start + step*5, y, start + step*5 + knob, y + knob), kLevel, "LEVEL", accent));
    g->AttachControl(new IVKnobControl(IRECT(375, 405, 475, 505), kMix, "MIX", IColor(255, 70, 190, 220)));
    g->AttachControl(new ITextControl(IRECT(38, 510, 860, 540), "BOUNCE / BODY / EDGE / FEEL / DENSITY", IText(10, IColor(255, 95, 111, 132), "Arial", ETextStyle::Bold)));
  };
#endif
}

#if IPLUG_DSP
void RYDM::ProcessBlock(sample** inputs, sample** outputs, int nFrames)
{
  const int nChans = NOutChansConnected();
  const double sr = GetSampleRate();
  if (sr <= 0.0) return;

  const double targets[kNumParams] = {
    GetParam(kBounce)->Value(), GetParam(kSauce)->Value(),
    GetParam(kChilli)->Value(), GetParam(kGroove)->Value(),
    GetParam(kJuice)->Value(), GetParam(kLevel)->Value(),
    GetParam(kMix)->Value()
  };
  const double smoothCoeff = 1.0 - std::exp(-1.0 / (0.012 * sr));
  for (int p = 0; p < kNumParams; ++p)
    mSmooth[p] = SmoothStep(mSmooth[p], targets[p], smoothCoeff);

  const double bounce = mSmooth[kBounce] / 100.0;
  const double sauce = mSmooth[kSauce] / 100.0;
  const double drive = 1.0 + 5.0 * (mSmooth[kChilli] / 100.0);
  const double groove = mSmooth[kGroove] / 100.0;
  const double density = mSmooth[kJuice] / 100.0;
  const double outGain = std::pow(10.0, mSmooth[kLevel] / 20.0);
  const double mix = mSmooth[kMix] / 100.0;
  const double attackMs = 0.4 + groove * 18.0;
  const double releaseMs = 35.0 + groove * 260.0;
  const double attackCoeff = 1.0 - std::exp(-1.0 / (attackMs * 0.001 * sr));
  const double releaseCoeff = 1.0 - std::exp(-1.0 / (releaseMs * 0.001 * sr));
  const double bodyAttack = 1.0 - std::exp(-1.0 / (0.035 * sr));
  const double bodyRelease = 1.0 - std::exp(-1.0 / (0.180 * sr));

  for (int s = 0; s < nFrames; ++s)
  {
    for (int c = 0; c < nChans; ++c)
    {
      const double dry = inputs[c][s];
      const double x = dry;
      const double absX = std::abs(x);
      const double prevFast = mAttackEnv[c];
      const double fastCoeff = absX > prevFast ? attackCoeff : releaseCoeff;
      mAttackEnv[c] = prevFast + fastCoeff * (absX - prevFast);
      const double bodyCoeff = absX > mSustainEnv[c] ? bodyAttack : bodyRelease;
      mSustainEnv[c] += bodyCoeff * (absX - mSustainEnv[c]);

      const double transient = std::max(0.0, absX - mSustainEnv[c] * (0.55 + 0.35 * groove));
      const double transientGain = Clamp(1.0 + bounce * 2.2, 0.05, 3.2);
      const double bodyGain = Clamp(1.0 + sauce * 1.5, 0.05, 2.5);
      double shaped = x + std::copysign(transient * (transientGain - 1.0), x);
      shaped += x * (bodyGain - 1.0) * Clamp(mSustainEnv[c] * 3.0, 0.0, 1.0);

      const double driven = std::tanh(shaped * drive) / std::tanh(drive);
      shaped += (driven - shaped) * (mSmooth[kChilli] / 100.0) * 0.8;
      const double compressed = shaped / (1.0 + density * std::abs(shaped) * 1.8);
      shaped += (compressed - shaped) * density * 0.75;

      const double wet = shaped * outGain;
      const double result = dry * (1.0 - mix) + wet * mix;
      outputs[c][s] = static_cast<sample>(Clamp(result, -1.2, 1.2));
    }
  }
}
#endif
