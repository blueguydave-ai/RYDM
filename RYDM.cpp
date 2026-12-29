#include "RYDM.h"
#include "RYDMDSP.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"
#include "resources/resource.h"
#include <algorithm>
#include <cmath>

namespace
{
inline double Clamp(double x, double lo, double hi)
{
  return std::max(lo, std::min(hi, x));
}

inline double DbToGain(double db)
{
  return std::pow(10.0, db / 20.0);
}

inline double SmoothStep(double current, double target, double coeff)
{
  return current + coeff * (target - current);
}

// A bitmap knob with an explicitly bounded hit/draw rectangle. The original
// 2048px artwork is retained, but the control bounds are always the UI-sized
// rectangle supplied by the layout (never the source bitmap's pixel size).
class RYDMBitmapKnob final : public IKnobControlBase, public IBitmapBase
{
public:
  RYDMBitmapKnob(const IRECT& bounds, const IBitmap& bitmap, int paramIdx,
                 bool frequencySelector = false)
  : IKnobControlBase(bounds, paramIdx)
  , IBitmapBase(bitmap)
  , mFrequencySelector(frequencySelector)
  {
    AttachIControl(this);
  }

  void Draw(IGraphics& g) override
  {
    double angle = -135.0 + GetValue() * 270.0;
    if (mFrequencySelector)
    {
      static constexpr double angles[4] = {-130.0, -43.0, 43.0, 0.0};
      const int index = static_cast<int>(Clamp(std::round(GetValue() * 3.0), 0.0, 3.0));
      angle = angles[index];
    }

    IBlend blend = GetBlend();
    // DrawRotatedBitmap uses the source bitmap's native pixel dimensions.
    // Transform a destination-sized rectangle instead so the 2048px artwork
    // is fitted to this knob's exact 58px bounds before rotation.
    g.PathTransformSave();
    g.PathTransformTranslate(mRECT.MW(), mRECT.MH());
    g.PathTransformRotate(static_cast<float>(angle));
    const IRECT fitted(-mRECT.W() * 0.5f, -mRECT.H() * 0.5f,
                        mRECT.W() * 0.5f, mRECT.H() * 0.5f);
    g.DrawBitmap(mBitmap, fitted, 0, 0, &blend);
    g.PathTransformRestore();
  }

  void OnRescale() override
  {
    mBitmap = GetUI()->GetScaledBitmap(mBitmap);
  }

private:
  bool mFrequencySelector = false;
};
}

RYDM::RYDM(const InstanceInfo& info)
: Plugin(info, MakeConfig(kNumParams, 1))
{
  // Five visible controls, with three compact enum sub-options.
  GetParam(kSauce)->InitDouble("Sauce", 0.0, -12.0, 12.0, 0.1, "dB");
  GetParam(kSauceShape)->InitEnum("Sauce Shape", 1, {"Sharp", "Medium", "Slow"});
  GetParam(kBounce)->InitDouble("Bounce", 0.0, -100.0, 100.0, 0.1, "%");
  GetParam(kBounceShape)->InitEnum("Bounce Shape", 1, {"Sharp", "Medium", "Slow"});
  GetParam(kTail)->InitDouble("Tail", 0.0, -100.0, 100.0, 0.1, "%");
  GetParam(kSaturation)->InitPercentage("Saturation", 0.0, 0.0, 100.0);
  GetParam(kFrequency)->InitEnum("Frequency", 3, {"Low", "Mid", "High", "All"});

  mSmooth[kSauce] = 0.0;
  mSmooth[kSauceShape] = 1.0;
  mSmooth[kBounce] = 0.0;
  mSmooth[kBounceShape] = 1.0;
  mSmooth[kTail] = 0.0;
  mSmooth[kSaturation] = 0.0;
  mSmooth[kFrequency] = 3.0;

#if IPLUG_EDITOR
  mMakeGraphicsFunc = [&]() {
    return MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS,
                        GetScaleForScreen(PLUG_WIDTH, PLUG_HEIGHT));
  };

  mLayoutFunc = [&](IGraphics* g) {
    g->AttachCornerResizer(EUIResizerMode::Scale, false);
    g->EnableTooltips(true);
    g->EnableMouseOver(true);

    // AttachBackground is a dedicated background layer: it cannot cover or
    // intercept any knob's mouse events.
    const IBitmap background = g->LoadBitmap(RYDM_BACKGROUND);
    const IBitmap knob = g->LoadBitmap(RYDM_KNOB);
    if (background.IsValid())
      g->AttachControl(new IBitmapControl(g->GetBounds(), background));
    else
      g->AttachPanelBackground(IColor(255, 8, 10, 15));

    if (!knob.IsValid())
      return;

    const IColor labelColor(242, 232, 237, 242);
    const IText labelStyle(12.f, labelColor, "Arial", EAlign::Center, EVAlign::Middle);

    struct KnobSlot
    {
      float cx;
      int param;
      const char* title;
      bool frequency;
      const char* tooltip;
    };

    // Five compact, independent controls across one balanced row.
    // 58px is 9.1% of the 640px canvas width (previously 14.5%).
    const KnobSlot slots[] = {
      { 72.f,  kSauce,      "SAUCE",      false, "Transient level / attack" },
      { 196.f, kBounce,     "BOUNCE",     false, "Tail length / release" },
      { 320.f, kTail,       "TAIL",       false, "Release curve tension: negative = upward, zero = linear, positive = downward" },
      { 444.f, kSaturation, "SATURATION", false, "Harmonic saturation" },
      { 568.f, kFrequency,  "FREQUENCY",  true,  "LOW / MID / HIGH / ALL" }
    };

    constexpr float knobSize = 58.f;
    constexpr float knobCenterY = 624.f;

    for (const auto& slot : slots)
    {
      const IRECT bounds(slot.cx - knobSize * 0.5f,
                         knobCenterY - knobSize * 0.5f,
                         slot.cx + knobSize * 0.5f,
                         knobCenterY + knobSize * 0.5f);

      auto* control = new RYDMBitmapKnob(bounds, knob, slot.param, slot.frequency);
      control->SetTooltip(slot.tooltip);
      g->AttachControl(control);

      g->AttachControl(new ITextControl(
        IRECT(slot.cx - 58.f, bounds.B + 5.f, slot.cx + 58.f, bounds.B + 28.f),
        slot.title, labelStyle));
    }

    const IVStyle optionStyle = DEFAULT_STYLE
      .WithColor(kFG, IColor(245, 236, 240, 245))
      .WithColor(kBG, IColor(190, 18, 23, 31))
      .WithColor(kFR, IColor(170, 205, 145, 91))
      .WithDrawFrame(false)
      .WithValueText(IText(9.f, IColor(245, 236, 240, 245), "Arial", EAlign::Center, EVAlign::Middle));

    // Compact segmented selectors remain directly on the faceplate; no
    // parameter-browser interaction is required for these sub-options.
    g->AttachControl(new IVTabSwitchControl(
      IRECT(16.f, 697.f, 128.f, 724.f), kSauceShape,
      {"SHARP", "MED", "SLOW"}, "", optionStyle,
      EVShape::EndsRounded, EDirection::Horizontal));

    g->AttachControl(new IVTabSwitchControl(
      IRECT(140.f, 697.f, 252.f, 724.f), kBounceShape,
      {"SHARP", "MED", "SLOW"}, "", optionStyle,
      EVShape::EndsRounded, EDirection::Horizontal));

  };
#endif
}

#if IPLUG_DSP
void RYDM::ProcessBlock(sample** inputs, sample** outputs, int nFrames)
{
  const int nChans = std::min(NOutChansConnected(), 2);
  const double sr = GetSampleRate();
  if (sr <= 0.0 || nChans <= 0)
    return;

  const double targets[kNumParams] = {
    GetParam(kSauce)->Value(),
    GetParam(kSauceShape)->Value(),
    GetParam(kBounce)->Value(),
    GetParam(kBounceShape)->Value(),
    GetParam(kTail)->Value(),
    GetParam(kSaturation)->Value(),
    GetParam(kFrequency)->Value()
  };

  const double paramCoeff = 1.0 - std::exp(-1.0 / (0.012 * sr));
  const double fastAttack = 1.0 - std::exp(-1.0 / (0.0005 * sr));
  const double fastRelease = 1.0 - std::exp(-1.0 / (0.025 * sr));
  const double slowAttack = 1.0 - std::exp(-1.0 / (0.008 * sr));
  const double slowRelease = 1.0 - std::exp(-1.0 / (0.120 * sr));
  const double limiterRelease = 1.0 - std::exp(-1.0 / (0.080 * sr));
  const double ceiling = DbToGain(-1.0);

  double dry[2] = {0.0, 0.0};
  double shaped[2] = {0.0, 0.0};
  double delayedDry[2] = {0.0, 0.0};
  double delayedWet[2] = {0.0, 0.0};
  double limited[2] = {0.0, 0.0};

  for (int s = 0; s < nFrames; ++s)
  {
    for (int p = 0; p < kNumParams; ++p)
      mSmooth[p] = SmoothStep(mSmooth[p], targets[p], paramCoeff);

    const double sauceDb = mSmooth[kSauce];
    const double sauceGain = DbToGain(sauceDb);
    const int sauceShape = static_cast<int>(Clamp(std::round(mSmooth[kSauceShape]), 0.0, 2.0));
    const double bounce = mSmooth[kBounce];
    const int bounceShape = static_cast<int>(Clamp(std::round(mSmooth[kBounceShape]), 0.0, 2.0));
    const double tailTension = mSmooth[kTail];
    const double saturation = Clamp(mSmooth[kSaturation] / 100.0, 0.0, 1.0);
    const double saturationDrive = 1.0 + 9.0 * saturation;
    const int frequency = static_cast<int>(Clamp(std::round(mSmooth[kFrequency]), 0.0, 3.0));

    // Sauce Shape sets how quickly the transient gain envelope follows a
    // detected attack and how gently it returns to unity.
    static constexpr double attackTimes[3] = {0.00035, 0.0020, 0.0080};
    static constexpr double releaseTimes[3] = {0.018, 0.055, 0.140};
    const double sauceAttackCoeff = 1.0 - std::exp(-1.0 / (attackTimes[sauceShape] * sr));
    const double sauceReleaseCoeff = 1.0 - std::exp(-1.0 / (releaseTimes[sauceShape] * sr));

    double linkedMagnitude = 0.0;
    for (int c = 0; c < nChans; ++c)
    {
      dry[c] = static_cast<double>(inputs[c][s]);
      linkedMagnitude = std::max(linkedMagnitude, std::abs(dry[c]));
    }

    const double fastCoeff = linkedMagnitude > mFastEnv ? fastAttack : fastRelease;
    const double slowCoeff = linkedMagnitude > mSlowEnv ? slowAttack : slowRelease;
    mFastEnv += fastCoeff * (linkedMagnitude - mFastEnv);
    mSlowEnv += slowCoeff * (linkedMagnitude - mSlowEnv);

    const double relativeRise = (mFastEnv - mSlowEnv) / std::max(mSlowEnv, 1.0e-7);
    const double transientMask = Clamp((relativeRise - 0.44) / 0.90, 0.0, 1.0);
    const bool transientOn = transientMask > 0.22 && mFastEnv > 1.0e-5;
    const bool newTransient = transientOn && mTransientArmed &&
                              mSamplesSinceTransient >= 0.002 * sr;

    if (newTransient)
    {
      mPeakSinceTransient = std::max(mFastEnv, mSlowEnv);
      mTailActive = false;
      mTailAgeSamples = 0.0;
      mTailGain = 1.0;
      mTransientArmed = false;
      mSamplesSinceTransient = 0.0;
    }
    else
    {
      mSamplesSinceTransient += 1.0;
    }

    // Hysteresis prevents small oscillations in the detector mask from
    // repeatedly restarting a note's release. A fresh onset must re-arm it.
    if (!transientOn && transientMask < 0.045)
      mTransientArmed = true;

    if (mPeakSinceTransient > 1.0e-5)
    {
      mPeakSinceTransient = std::max(mPeakSinceTransient, mSlowEnv);
      if (!mTailActive && mSlowEnv < mPeakSinceTransient * 0.78)
        mTailActive = true;
    }

    double tailMask = 0.0;
    double tailGainTarget = 1.0;
    if (mTailActive && mPeakSinceTransient > 1.0e-5)
    {
      mTailAgeSamples += 1.0;
      const double tailStart = mPeakSinceTransient * 0.78;
      const double tailSpan = std::max(mPeakSinceTransient * 0.62, 1.0e-7);
      const double progress = Clamp((tailStart - mSlowEnv) / tailSpan, 0.0, 1.0);
      tailMask = progress * progress * (3.0 - 2.0 * progress);

      const double requestedGain = RYDMTailCurve::Gain(
        mTailAgeSamples, sr, bounce, bounceShape, tailTension);
      tailGainTarget = std::min(mTailGain, requestedGain);

      if (mSlowEnv < 1.0e-6)
      {
        mTailActive = false;
        mPeakSinceTransient = 0.0;
      }
    }
    mTailGain += (1.0 - std::exp(-1.0 / (0.008 * sr))) *
                 (tailGainTarget - mTailGain);

    // Smooth Sauce's attack weighting independently of the audio samples.
    const double attackCoeff = transientMask > mAttackWeight
      ? sauceAttackCoeff : sauceReleaseCoeff;
    mAttackWeight += attackCoeff * (transientMask - mAttackWeight);

    // SAUCE affects only the transient; BOUNCE and TAIL affect only release.
    const double attackGain = 1.0 + mAttackWeight * (sauceGain - 1.0);
    const double decayWeight = tailMask * (1.0 - mAttackWeight);
    const double tailGain = 1.0 + decayWeight * (mTailGain - 1.0);

    for (int c = 0; c < nChans; ++c)
    {
      const double x = dry[c];
      double low = 0.0, mid = 0.0, high = 0.0;
      mBandSplit[c].Process(x, sr, low, mid, high);

      const double lowGain = (frequency == 0 || frequency == 3) ? attackGain * tailGain : 1.0;
      const double midGain = (frequency == 1 || frequency == 3) ? attackGain * tailGain : 1.0;
      const double highGain = (frequency == 2 || frequency == 3) ? attackGain * tailGain : 1.0;
      shaped[c] = low * lowGain + mid * midGain + high * highGain;
    }

    // Oversampled saturation is only enabled when the Saturation control is
    // above zero. The aligned bypass retains identical latency when disabled.
    mOversampler.ProcessFrame(dry, shaped, nChans, saturationDrive,
                              saturation > 1.0e-5, delayedDry, delayedWet);

    mLimiter.ProcessFrame(delayedWet, nChans, ceiling, limiterRelease, limited);
    for (int c = 0; c < nChans; ++c)
      outputs[c][s] = static_cast<sample>(limited[c]);
  }
}
#endif
