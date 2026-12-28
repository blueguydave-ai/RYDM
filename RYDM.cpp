#include "RYDM.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"
#include <cmath>
#include <algorithm>

namespace
{
inline double Clamp(double x, double lo, double hi) { return std::max(lo, std::min(hi, x)); }
inline double DbToGain(double db) { return std::pow(10.0, db / 20.0); }
inline double SmoothStep(double current, double target, double coeff)
{
  return current + coeff * (target - current);
}
}

RYDM::RYDM(const InstanceInfo& info)
: Plugin(info, MakeConfig(kNumParams, 1))
{
  // BOUNCE is bipolar around 50: shorten/reduce tails below centre,
  // lengthen/enhance the audible decay above centre.
  GetParam(kBounce)->InitDouble("Bounce", 50.0, 0.0, 100.0, 0.1, "%");
  // SAUCE independently changes the detected attack component.
  GetParam(kSauce)->InitDouble("Sauce", 0.0, -12.0, 12.0, 0.1, "dB");
  // CHILLI adds harmonic saturation. Output protection is separate.
  GetParam(kChilli)->InitDouble("Chilli", 0.0, 0.0, 100.0, 0.1, "%");
  // GROOVE sets the minimum envelope rise required to recognize a transient.
  GetParam(kGroove)->InitDouble("Groove", 50.0, 0.0, 100.0, 0.1, "%");
  // JUICE independently changes the non-transient body/sustain component.
  GetParam(kJuice)->InitDouble("Juice", 0.0, -12.0, 12.0, 0.1, "dB");
  GetParam(kLevel)->InitDouble("Level", 0.0, -18.0, 18.0, 0.01, "dB");
  GetParam(kMix)->InitDouble("Mix", 100.0, 0.0, 100.0, 0.1, "%");

  mSmooth[kBounce] = 50.0;
  mSmooth[kSauce] = 0.0;
  mSmooth[kChilli] = 0.0;
  mSmooth[kGroove] = 50.0;
  mSmooth[kJuice] = 0.0;
  mSmooth[kLevel] = 0.0;
  mSmooth[kMix] = 100.0;

#if IPLUG_EDITOR
  mMakeGraphicsFunc = [&]() {
    return MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS, GetScaleForScreen(PLUG_WIDTH, PLUG_HEIGHT));
  };
  mLayoutFunc = [&](IGraphics* g) {
    g->AttachCornerResizer(EUIResizerMode::Scale, false);
    g->AttachPanelBackground(IColor(255, 7, 9, 14));

    const IColor white(255, 239, 243, 248);
    const IColor muted(255, 145, 159, 178);
    const IColor amber(255, 245, 151, 64);
    const IColor cyan(255, 92, 207, 218);
    const IColor chassis(255, 17, 22, 30);
    const IColor panel(255, 23, 30, 41);
    const IColor panelEdge(255, 57, 69, 83);
    const IColor well(255, 8, 12, 19);
    const IColor steel(255, 34, 43, 55);

    // Layered chassis: outer machined plate, inset deck and raised control bays.
    g->AttachControl(new IPanelControl(IRECT(12, 10, 888, 548), chassis, true));
    g->AttachControl(new IPanelControl(IRECT(18, 16, 882, 542), panelEdge, true));
    g->AttachControl(new IPanelControl(IRECT(22, 20, 878, 538), chassis, true));
    g->AttachControl(new IPanelControl(IRECT(28, 104, 872, 536), steel, true));
    g->AttachControl(new IPanelControl(IRECT(32, 108, 868, 532), chassis, true));

    // Brand plate.
    g->AttachControl(new IPanelControl(IRECT(30, 14, 870, 100), steel, true));
    g->AttachControl(new IPanelControl(IRECT(34, 18, 866, 96), chassis, true));
    g->AttachControl(new ITextControl(IRECT(46, 19, 330, 70), "RYDM", IText(42, white, "Arial", EAlign::Near, EVAlign::Middle)));
    g->AttachControl(new ITextControl(IRECT(49, 68, 480, 94), "by waytoojayy  /  MAKE IT HIT DIFFERENT", IText(12, amber, "Arial", EAlign::Near, EVAlign::Middle)));
    g->AttachControl(new ITextControl(IRECT(600, 30, 846, 58), "TRANSIENT  /  TAIL  /  PEAK CONTROL", IText(11, cyan, "Arial", EAlign::Far, EVAlign::Middle)));
    g->AttachControl(new ITextControl(IRECT(600, 61, 846, 84), "PRECISION AUDIO SHAPING SYSTEM", IText(9, muted, "Arial", EAlign::Far, EVAlign::Middle)));

    // Central display.
    g->AttachControl(new IPanelControl(IRECT(34, 112, 866, 190), panelEdge, true));
    g->AttachControl(new IPanelControl(IRECT(38, 116, 862, 186), well, true));
    g->AttachControl(new ITextControl(IRECT(54, 124, 846, 151), "SHAPE THE ATTACK. CONTROL THE BODY. TAME THE TAIL.", IText(15, white, "Arial", EAlign::Near, EVAlign::Middle)));
    g->AttachControl(new ITextControl(IRECT(54, 154, 448, 179), "BOUNCE = TAIL   /   SAUCE = ATTACK   /   JUICE = BODY", IText(10, amber, "Arial", EAlign::Near, EVAlign::Middle)));
    g->AttachControl(new ILambdaControl(IRECT(470, 151, 846, 181),
      [](ILambdaControl* pCaller, IGraphics& ctx, IRECT& r) {
        float wave[96];
        for (int i = 0; i < 96; ++i) {
          const float t = static_cast<float>(i) / 95.f;
          const float envelope = 0.18f + 0.82f * std::exp(-t * 3.2f);
          wave[i] = 0.5f + 0.34f * envelope * std::sin(t * 18.f * 3.14159265f);
        }
        ctx.DrawData(IColor(255, 245, 166, 83), r, wave, 96, nullptr, nullptr, 2.0f);
        for (int i = 0; i < 9; ++i) {
          const float px = r.L + 14.f + i * (r.W() - 28.f) / 8.f;
          const float py = r.MH() + std::sin(i * 0.9f) * 4.f;
          ctx.FillCircle(IColor(170, 255, 190, 115), px, py, (i % 3 == 0) ? 2.0f : 1.2f);
        }
      }, 1000, false));

    const IVStyle knobStyle {
      true, true,
      { panel, white, amber, panelEdge, cyan, IColor(100, 0, 0, 0), IColor(255, 30, 39, 51), IColor(255, 35, 50, 65), IColor(255, 65, 91, 110) },
      IText(13.f, white, "Arial", EAlign::Center, EVAlign::Middle)
    };

    const float knob = 104.f;
    const float y = 226.f;
    const float start = 42.f;
    const float step = 137.f;
    const char* labels[6] = { "BOUNCE", "SAUCE", "CHILLI", "GROOVE", "JUICE", "LEVEL" };
    const char* descriptions[6] = {
      "TAIL DECAY  /  SHORT ↔ LONG",
      "ATTACK SOFT ↔ HARD  /  ±12 dB",
      "HARMONIC SATURATION  /  0–100%",
      "TRANSIENT DETECTION SENSITIVITY",
      "BODY & SUSTAIN  /  ±12 dB",
      "OUTPUT COMPENSATION  /  ±18 dB"
    };
    const int params[6] = { kBounce, kSauce, kChilli, kGroove, kJuice, kLevel };

    for (int i = 0; i < 6; ++i)
    {
      const float x = start + step * i;
      g->AttachControl(new IPanelControl(IRECT(x - 8.f, y - 16.f, x + knob + 8.f, y + 190.f), panelEdge, true));
      g->AttachControl(new IPanelControl(IRECT(x - 4.f, y - 12.f, x + knob + 4.f, y + 186.f), panel, true));
      g->AttachControl(new IPanelControl(IRECT(x + 1.f, y - 5.f, x + knob - 1.f, y + knob + 3.f), well, true));
      g->AttachControl(new IPanelControl(IRECT(x + 7.f, y + 1.f, x + knob - 7.f, y + knob - 9.f), steel, true));
      g->AttachControl(new IVKnobControl(IRECT(x + 9.f, y + 3.f, x + knob - 9.f, y + knob - 13.f), params[i], labels[i], knobStyle, true));
      g->AttachControl(new ITextControl(IRECT(x - 3.f, y + 120.f, x + knob + 3.f, y + 151.f), descriptions[i], IText(9, muted, "Arial", EAlign::Center, EVAlign::Middle)));
    }

    g->AttachControl(new IPanelControl(IRECT(34, 440, 866, 530), panelEdge, true));
    g->AttachControl(new IPanelControl(IRECT(38, 444, 862, 526), well, true));
    g->AttachControl(new ITextControl(IRECT(52, 449, 190, 476), "MIX", IText(12, cyan, "Arial", EAlign::Near, EVAlign::Middle)));
    g->AttachControl(new IVKnobControl(IRECT(205, 445, 275, 515), kMix, "DRY / WET", knobStyle, true));
    g->AttachControl(new ITextControl(IRECT(305, 449, 842, 480), "SAUCE shapes attacks. JUICE shapes body. BOUNCE shapes the decay.", IText(11, white, "Arial", EAlign::Near, EVAlign::Middle)));
    g->AttachControl(new ITextControl(IRECT(305, 482, 842, 512), "CHILLI adds saturation. A separate linked limiter protects the output.", IText(10, muted, "Arial", EAlign::Near, EVAlign::Middle)));
  };
#endif
}

#if IPLUG_DSP
void RYDM::ProcessBlock(sample** inputs, sample** outputs, int nFrames)
{
  const int nChans = std::min(NOutChansConnected(), 2);
  const double sr = GetSampleRate();
  if (sr <= 0.0 || nChans <= 0) return;

  const double targets[kNumParams] = {
    GetParam(kBounce)->Value(), GetParam(kSauce)->Value(),
    GetParam(kChilli)->Value(), GetParam(kGroove)->Value(),
    GetParam(kJuice)->Value(), GetParam(kLevel)->Value(),
    GetParam(kMix)->Value()
  };

  // Smooth all controls per sample to prevent zipper noise.
  const double paramCoeff = 1.0 - std::exp(-1.0 / (0.012 * sr));

  // Independent peak/envelope time constants for attack and body detection.
  const double fastAttack = 1.0 - std::exp(-1.0 / (0.0005 * sr));
  const double fastRelease = 1.0 - std::exp(-1.0 / (0.025 * sr));
  const double slowAttack = 1.0 - std::exp(-1.0 / (0.008 * sr));
  const double slowRelease = 1.0 - std::exp(-1.0 / (0.120 * sr));
  const double limiterRelease = 1.0 - std::exp(-1.0 / (0.080 * sr));
  const double ceiling = DbToGain(-1.0);

  double dry[2] = { 0.0, 0.0 };
  double wet[2] = { 0.0, 0.0 };

  for (int s = 0; s < nFrames; ++s)
  {
    for (int p = 0; p < kNumParams; ++p)
      mSmooth[p] = SmoothStep(mSmooth[p], targets[p], paramCoeff);

    const double bounce = mSmooth[kBounce];
    const double bouncePosition = (bounce - 50.0) / 50.0; // -1 tightens, +1 extends
    const double sauceGain = DbToGain(mSmooth[kSauce]);
    const double chilli = mSmooth[kChilli] / 100.0;
    const double groove = mSmooth[kGroove] / 100.0;
    const double juiceGain = DbToGain(mSmooth[kJuice]);
    const double outputGain = DbToGain(mSmooth[kLevel]);
    const double mix = mSmooth[kMix] / 100.0;

    double linkedPeak = 0.0;

    for (int c = 0; c < nChans; ++c)
    {
      dry[c] = static_cast<double>(inputs[c][s]);
      const double x = dry[c];
      const double magnitude = std::abs(x);

      // Fast envelope follows the leading edge; slow envelope follows body energy.
      const double fastCoeff = magnitude > mFastEnv[c] ? fastAttack : fastRelease;
      const double slowCoeff = magnitude > mSlowEnv[c] ? slowAttack : slowRelease;
      mFastEnv[c] += fastCoeff * (magnitude - mFastEnv[c]);
      mSlowEnv[c] += slowCoeff * (magnitude - mSlowEnv[c]);

      // GROOVE lowers the rise threshold so softer attacks are detected more easily.
      const double relativeRise = (mFastEnv[c] - mSlowEnv[c]) / std::max(mSlowEnv[c], 1.0e-7);
      const double riseThreshold = 0.04 + (1.0 - groove) * 0.80;
      const double transientMask = Clamp((relativeRise - riseThreshold) / 0.90, 0.0, 1.0);

      // Remember the envelope peak after an attack. The tail begins only after
      // the sound has fallen meaningfully below that peak.
      if (transientMask > 0.20 && mFastEnv[c] > 1.0e-5)
      {
        mPeakSinceTransient[c] = std::max(mFastEnv[c], mSlowEnv[c]);
        mTailAgeSamples[c] = 0.0;
        mTailActive[c] = false;
      }
      else if (mPeakSinceTransient[c] > 1.0e-5)
      {
        mPeakSinceTransient[c] = std::max(mPeakSinceTransient[c], mSlowEnv[c]);
        if (!mTailActive[c] && mSlowEnv[c] < mPeakSinceTransient[c] * 0.78)
          mTailActive[c] = true;
      }

      double tailMask = 0.0;
      double tailGain = 1.0;
      if (mTailActive[c] && mPeakSinceTransient[c] > 1.0e-5)
      {
        mTailAgeSamples[c] += 1.0;
        const double decayProgress = Clamp(
          (mPeakSinceTransient[c] * 0.78 - mSlowEnv[c]) /
          std::max(mPeakSinceTransient[c] * 0.55, 1.0e-7), 0.0, 1.0);
        tailMask = decayProgress;

        // BOUNCE is neutral at 50. Below centre it progressively attenuates
        // the decay; above centre it progressively lifts the existing decay.
        const double amount = std::abs(bouncePosition);
        const double timeConstant = 0.060 + 0.300 * amount;
        const double ageSeconds = mTailAgeSamples[c] / sr;
        const double tailProgress = 1.0 - std::exp(-ageSeconds / timeConstant);
        const double tailDb = bouncePosition < 0.0
          ? -24.0 * amount * tailProgress
          : 12.0 * amount * tailProgress;
        tailGain = DbToGain(tailDb);
      }

      // Three complementary regions: attack, body/sustain and tail.
      double attackWeight = transientMask;
      double decayWeight = tailMask * (1.0 - attackWeight);
      double bodyWeight = std::max(0.0, 1.0 - attackWeight - decayWeight);
      const double weightSum = attackWeight + bodyWeight + decayWeight;
      if (weightSum > 1.0e-9)
      {
        attackWeight /= weightSum;
        bodyWeight /= weightSum;
        decayWeight /= weightSum;
      }

      // SAUCE affects only the attack; JUICE affects only the body;
      // BOUNCE affects only the detected post-attack decay.
      double y = x * (attackWeight * sauceGain +
                      bodyWeight * juiceGain +
                      decayWeight * tailGain);

      // CHILLI: peak-focused soft saturation with a fixed knee and no extra
      // user-facing controls. The independent safety limiter follows the mix.
      if (chilli > 1.0e-5)
      {
        const double ax = std::abs(y);
        const double knee = 0.35;
        if (ax > knee)
        {
          const double drive = 1.0 + chilli * 12.0;
          const double normalized = Clamp((ax - knee) / (1.0 - knee), 0.0, 1.5);
          const double shaped = knee + (1.0 - knee) *
            std::tanh(normalized * drive) / std::tanh(drive);
          y = std::copysign(shaped, y);
        }
      }

      wet[c] = y;
    }

    // Parallel blend, then final output compensation.
    for (int c = 0; c < nChans; ++c)
    {
      const double blended = dry[c] * (1.0 - mix) + wet[c] * mix;
      wet[c] = blended * outputGain;
      linkedPeak = std::max(linkedPeak, std::abs(wet[c]));
    }

    // Separate stereo-linked sample-peak safety limiter at -1 dBFS.
    const double targetLimiterGain = linkedPeak > ceiling ? ceiling / linkedPeak : 1.0;
    if (targetLimiterGain < mLimiterGain)
      mLimiterGain = targetLimiterGain;
    else
      mLimiterGain += limiterRelease * (targetLimiterGain - mLimiterGain);

    for (int c = 0; c < nChans; ++c)
      outputs[c][s] = static_cast<sample>(wet[c] * mLimiterGain);
  }
}
#endif
