#include "RYDM.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"
#include <cmath>
#include <algorithm>

namespace
{
inline double Clamp(double x, double lo, double hi) { return std::max(lo, std::min(hi, x)); }
inline double SmoothStep(double current, double target, double coeff)
{
  return current + coeff * (target - current);
}
inline double DbToGain(double db) { return std::pow(10.0, db / 20.0); }
}

RYDM::RYDM(const InstanceInfo& info)
: Plugin(info, MakeConfig(kNumParams, 1))
{
  // BOUNCE controls the adaptive tail window, not transient level.
  GetParam(kBounce)->InitDouble("Bounce", 350.0, 50.0, 1500.0, 1.0, "ms");
  // SAUCE is a bipolar transient/attack shaper.
  GetParam(kSauce)->InitDouble("Sauce", 0.0, -12.0, 12.0, 0.1, "dB");
  // CHILLI drives the peak limiter into a fixed -1 dBFS ceiling.
  GetParam(kChilli)->InitDouble("Chilli", 0.0, 0.0, 100.0, 0.1, "%");
  // GROOVE changes how readily the detector recognizes softer attacks.
  GetParam(kGroove)->InitDouble("Groove", 50.0, 0.0, 100.0, 0.1, "%");
  // JUICE adds or reduces the body/sustain component.
  GetParam(kJuice)->InitDouble("Juice", 0.0, -12.0, 12.0, 0.1, "dB");
  GetParam(kLevel)->InitDouble("Level", 0.0, -18.0, 18.0, 0.01, "dB");
  GetParam(kMix)->InitDouble("Mix", 100.0, 0.0, 100.0, 0.1, "%");

  mSmooth[kBounce] = 350.0;
  mSmooth[kGroove] = 50.0;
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

    // Brand plate: RYDM is the instrument name; creator credit stays visible.
    g->AttachControl(new IPanelControl(IRECT(30, 14, 870, 100), steel, true));
    g->AttachControl(new IPanelControl(IRECT(34, 18, 866, 96), chassis, true));
    g->AttachControl(new ITextControl(IRECT(46, 19, 330, 70), "RYDM", IText(42, white, "Arial", EAlign::Near, EVAlign::Middle)));
    g->AttachControl(new ITextControl(IRECT(49, 68, 480, 94), "by waytoojayy  /  MAKE IT HIT DIFFERENT", IText(12, amber, "Arial", EAlign::Near, EVAlign::Middle)));
    g->AttachControl(new ITextControl(IRECT(600, 30, 846, 58), "TRANSIENT  /  TAIL  /  PEAK CONTROL", IText(11, cyan, "Arial", EAlign::Far, EVAlign::Middle)));
    g->AttachControl(new ITextControl(IRECT(600, 61, 846, 84), "PRECISION AUDIO SHAPING SYSTEM", IText(9, muted, "Arial", EAlign::Far, EVAlign::Middle)));

    // Central OLED-style recess: dark glass cavity, inner metal lip and display.
    g->AttachControl(new IPanelControl(IRECT(34, 112, 866, 190), panelEdge, true));
    g->AttachControl(new IPanelControl(IRECT(38, 116, 862, 186), well, true));
    g->AttachControl(new ITextControl(IRECT(54, 124, 846, 151), "SHAPE THE HIT. CONTROL THE HANG. KEEP THE PEAKS IN CHECK.", IText(15, white, "Arial", EAlign::Near, EVAlign::Middle)));
    g->AttachControl(new ITextControl(IRECT(54, 154, 448, 179), "BOUNCE = TAIL   /   SAUCE = ATTACK   /   CHILLI = LIMITER", IText(10, amber, "Arial", EAlign::Near, EVAlign::Middle)));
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
      "TAIL LENGTH  /  50–1500 ms",
      "ATTACK SOFT ↔ HARD  /  ±12 dB",
      "LIMITER DRIVE  /  -1 dBFS CEILING",
      "TRANSIENT DETECTION SENSITIVITY",
      "BODY & SUSTAIN  /  ±12 dB",
      "OUTPUT TRIM  /  ±18 dB"
    };
    const int params[6] = { kBounce, kSauce, kChilli, kGroove, kJuice, kLevel };

    for (int i = 0; i < 6; ++i)
    {
      const float x = start + step * i;
      // Each control sits in a machined raised bay with a dark countersunk knob well.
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
    g->AttachControl(new ITextControl(IRECT(305, 449, 842, 480), "JUICE shapes the body. LEVEL trims the output. MIX blends processed and dry audio.", IText(11, white, "Arial", EAlign::Near, EVAlign::Middle)));
    g->AttachControl(new ITextControl(IRECT(305, 482, 842, 512), "Limiter is sample-peak, stereo-linked, with a fixed -1 dBFS output ceiling.", IText(10, muted, "Arial", EAlign::Near, EVAlign::Middle)));
  };
#endif
}

#if IPLUG_DSP
void RYDM::ProcessBlock(sample** inputs, sample** outputs, int nFrames)
{
  const int nChans = NOutChansConnected();
  const double sr = GetSampleRate();
  if (sr <= 0.0 || nChans <= 0) return;

  const double targets[kNumParams] = {
    GetParam(kBounce)->Value(), GetParam(kSauce)->Value(),
    GetParam(kChilli)->Value(), GetParam(kGroove)->Value(),
    GetParam(kJuice)->Value(), GetParam(kLevel)->Value(),
    GetParam(kMix)->Value()
  };
  const double smoothCoeff = 1.0 - std::exp(-1.0 / (0.012 * sr));
  for (int p = 0; p < kNumParams; ++p)
    mSmooth[p] = SmoothStep(mSmooth[p], targets[p], smoothCoeff);

  const double tailMs = mSmooth[kBounce];
  const double sauceGain = DbToGain(mSmooth[kSauce]);
  const double chilli = mSmooth[kChilli] / 100.0;
  const double preLimiterGain = DbToGain(chilli * 18.0);
  const double groove = mSmooth[kGroove] / 100.0;
  const double juiceGain = DbToGain(mSmooth[kJuice]);
  const double outGain = DbToGain(mSmooth[kLevel]);
  const double mix = mSmooth[kMix] / 100.0;

  // Fast envelope identifies the front edge; the slower envelope follows the tail.
  const double fastAttack = 1.0 - std::exp(-1.0 / (0.0006 * sr));
  const double fastRelease = 1.0 - std::exp(-1.0 / (0.018 * sr));
  const double tailAttack = 1.0 - std::exp(-1.0 / (0.006 * sr));
  const double tailRelease = 1.0 - std::exp(-1.0 / ((tailMs * 0.001) * sr));
  const double limiterRelease = 1.0 - std::exp(-1.0 / (0.080 * sr));
  const double ceiling = DbToGain(-1.0);

  double shaped[2] = { 0.0, 0.0 };
  double dry[2] = { 0.0, 0.0 };

  for (int s = 0; s < nFrames; ++s)
  {
    double linkedPeak = 0.0;

    // First pass: shape each channel and find one shared stereo peak.
    for (int c = 0; c < nChans; ++c)
    {
      dry[c] = static_cast<double>(inputs[c][s]);
      const double x = dry[c];
      const double ax = std::abs(x);

      const double fastCoeff = ax > mAttackEnv[c] ? fastAttack : fastRelease;
      mAttackEnv[c] += fastCoeff * (ax - mAttackEnv[c]);

      const double tailCoeff = ax > mSustainEnv[c] ? tailAttack : tailRelease;
      mSustainEnv[c] += tailCoeff * (ax - mSustainEnv[c]);

      // Groove raises sensitivity toward quieter/faster attacks.
      const double detectorFloor = mSustainEnv[c] * (0.88 - 0.58 * groove);
      const double transient = std::max(0.0, mAttackEnv[c] - detectorFloor);
      const double transientRatio = transient / std::max(mAttackEnv[c], 1.0e-8);
      const double attackDelta = transientRatio * (sauceGain - 1.0);
      double y = x + x * attackDelta;

      // Bounce changes the tail-following time; Juice changes the tail/body level.
      const double tailWeight = Clamp(mSustainEnv[c] / std::max(mAttackEnv[c], 1.0e-8), 0.0, 1.0);
      const double bounceAmount = Clamp((tailMs - 50.0) / 1450.0, 0.0, 1.0);
      const double tailLift = 1.0 + tailWeight * bounceAmount * 0.35;
      const double bodyWeight = Clamp(1.0 - transientRatio, 0.0, 1.0);
      const double bodyDelta = bodyWeight * (juiceGain - 1.0);
      y = y * tailLift + x * bodyDelta;

      shaped[c] = y * outGain * preLimiterGain;
      linkedPeak = std::max(linkedPeak, std::abs(shaped[c]));
    }

    // CHILLI is a real linked peak limiter: it drives the signal harder into
    // a fixed -1 dBFS ceiling. Attack is immediate; release is smoothed.
    const double targetLimiterGain = linkedPeak > ceiling ? ceiling / linkedPeak : 1.0;
    if (targetLimiterGain < mLimiterGain)
      mLimiterGain = targetLimiterGain;
    else
      mLimiterGain += limiterRelease * (targetLimiterGain - mLimiterGain);

    for (int c = 0; c < nChans; ++c)
    {
      const double wet = shaped[c] * mLimiterGain;
      const double result = dry[c] * (1.0 - mix) + wet * mix;
      // Final safety clamp also catches over-range dry input when Mix is at zero.
      outputs[c][s] = static_cast<sample>(Clamp(result, -1.0, 1.0));
    }
  }
}
#endif
