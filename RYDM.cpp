#include "RYDM.h"
#include "RYDMDSP.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"
#include <cmath>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <cstdio>
#include <cstring>
#if defined(_WIN32)
#include <windows.h>
#endif

namespace
{
inline double Clamp(double x, double lo, double hi) { return std::max(lo, std::min(hi, x)); }

// Writes lightweight diagnostics outside the audio callback. Logging failures
// are deliberately swallowed so diagnostics can never prevent plugin loading.
void RYDMLog(const char* message) noexcept
{
  // Always emit to the Windows debugger first. This remains useful even when
  // the host's environment or filesystem permissions prevent file logging.
#if defined(_WIN32)
  char debugLine[1024] = {};
  std::snprintf(debugLine, sizeof(debugLine), "[RYDM %s] %s\\n", PLUG_VERSION_STR, message);
  OutputDebugStringA(debugLine);

  // Use Win32 file APIs and the per-user temp directory rather than relying
  // on the C++ filesystem/runtime environment inside a DAW host.
  char tempPath[MAX_PATH] = {};
  const DWORD tempLength = GetTempPathA(MAX_PATH, tempPath);
  if (tempLength > 0 && tempLength < MAX_PATH)
  {
    char logPath[MAX_PATH] = {};
    const int pathLength = std::snprintf(logPath, sizeof(logPath), "%sRYDM-diagnostic.log", tempPath);
    if (pathLength > 0 && pathLength < static_cast<int>(sizeof(logPath)))
    {
      HANDLE file = CreateFileA(logPath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
      if (file != INVALID_HANDLE_VALUE)
      {
        DWORD written = 0;
        WriteFile(file, debugLine, static_cast<DWORD>(std::strlen(debugLine)), &written, nullptr);
        CloseHandle(file);
      }
    }
  }
#else
  try
  {
    static std::mutex logMutex;
    std::lock_guard<std::mutex> lock(logMutex);
    const char* localAppData = std::getenv("LOCALAPPDATA");
    if (!localAppData || !*localAppData) return;
    const std::filesystem::path directory =
      std::filesystem::path(localAppData) / "RYDM" / "Logs";
    std::filesystem::create_directories(directory);
    std::ofstream log(directory / "rydm.log", std::ios::out | std::ios::app);
    if (log)
      log << "[RYDM " << PLUG_VERSION_STR << "] " << message << std::endl;
  }
  catch (...) {}
#endif
}
inline double DbToGain(double db) { return std::pow(10.0, db / 20.0); }
inline double SmoothStep(double current, double target, double coeff)
{
  return current + coeff * (target - current);
}
}

RYDM::RYDM(const InstanceInfo& info)
: Plugin(info, MakeConfig(kNumParams, 1))
{
  RYDMLog("PLUGIN_CONSTRUCTOR: entered");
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
  RYDMLog("PLUGIN_CONSTRUCTOR: parameters initialized");

#if IPLUG_EDITOR
  mMakeGraphicsFunc = [&]() {
    RYDMLog("EDITOR_CREATE: MakeGraphics callback entered");
    return MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS, GetScaleForScreen(PLUG_WIDTH, PLUG_HEIGHT));
  };
  mLayoutFunc = [&](IGraphics* g) {
    RYDMLog("EDITOR_LAYOUT: layout callback entered");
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
    g->AttachControl(new ITextControl(IRECT(52, 449, 190, 476), "DRY / WET", IText(12, cyan, "Arial", EAlign::Near, EVAlign::Middle)));
    g->AttachControl(new IVKnobControl(IRECT(205, 445, 275, 515), kMix, "MIX", knobStyle, true));
    g->AttachControl(new ITextControl(IRECT(305, 449, 842, 480), "SAUCE shapes attacks. JUICE shapes body. BOUNCE shapes the decay.", IText(11, white, "Arial", EAlign::Near, EVAlign::Middle)));
    g->AttachControl(new ITextControl(IRECT(305, 482, 842, 512), "CHILLI adds saturation. A separate linked limiter protects the output.", IText(10, muted, "Arial", EAlign::Near, EVAlign::Middle)));
    RYDMLog("EDITOR_LAYOUT: all seven parameter controls and interface elements attached");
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

  const double paramCoeff = 1.0 - std::exp(-1.0 / (0.012 * sr));
  const double fastAttack = 1.0 - std::exp(-1.0 / (0.0005 * sr));
  const double fastRelease = 1.0 - std::exp(-1.0 / (0.025 * sr));
  const double slowAttack = 1.0 - std::exp(-1.0 / (0.008 * sr));
  const double slowRelease = 1.0 - std::exp(-1.0 / (0.120 * sr));
  const double tailAttack = slowAttack;
  const double tailGainCoeff = 1.0 - std::exp(-1.0 / (0.008 * sr));
  const double limiterRelease = 1.0 - std::exp(-1.0 / (0.080 * sr));
  const double ceiling = DbToGain(-1.0);

  double dry[2] = { 0.0, 0.0 };
  double wet[2] = { 0.0, 0.0 };

  for (int s = 0; s < nFrames; ++s)
  {
    for (int p = 0; p < kNumParams; ++p)
      mSmooth[p] = SmoothStep(mSmooth[p], targets[p], paramCoeff);

    const double bounce = Clamp(mSmooth[kBounce] / 100.0, 0.0, 1.0);
    const double sauceGain = DbToGain(mSmooth[kSauce]);
    const double chilli = mSmooth[kChilli] / 100.0;
    const double groove = mSmooth[kGroove] / 100.0;
    const double juiceGain = DbToGain(mSmooth[kJuice]);
    const double outputGain = DbToGain(mSmooth[kLevel]);
    const double mix = mSmooth[kMix] / 100.0;

    // Shared peak detector keeps the stereo image stable when only one side
    // contains a strong transient.
    double linkedMagnitude = 0.0;
    for (int c = 0; c < nChans; ++c)
    {
      dry[c] = static_cast<double>(inputs[c][s]);
      linkedMagnitude = std::max(linkedMagnitude, std::abs(dry[c]));
    }

    const double fastCoeff = linkedMagnitude > mFastEnv[0] ? fastAttack : fastRelease;
    const double slowCoeff = linkedMagnitude > mSlowEnv[0] ? slowAttack : slowRelease;
    mFastEnv[0] += fastCoeff * (linkedMagnitude - mFastEnv[0]);
    mSlowEnv[0] += slowCoeff * (linkedMagnitude - mSlowEnv[0]);

    // GROOVE changes only the detector threshold. The differential envelope
    // rejects steady-state material and detects a fast rise above its reference.
    const double relativeRise = (mFastEnv[0] - mSlowEnv[0]) /
      std::max(mSlowEnv[0], 1.0e-7);
    const double riseThreshold = 0.04 + (1.0 - groove) * 0.80;
    const double transientMask = Clamp((relativeRise - riseThreshold) / 0.90, 0.0, 1.0);
    const bool transientNow = transientMask > 0.20 && mFastEnv[0] > 1.0e-5;

    // Trigger tail tracking once per detected onset, not on every sample of
    // the attack plateau.
    if (transientNow && !mWasTransient)
    {
      mPeakSinceTransient[0] = std::max(mFastEnv[0], mSlowEnv[0]);
      mTailActive[0] = false;
      mTailAgeSamples[0] = 0.0;
    }
    mWasTransient = transientNow;

    if (mPeakSinceTransient[0] > 1.0e-5)
    {
      mPeakSinceTransient[0] = std::max(mPeakSinceTransient[0], mSlowEnv[0]);
      if (!mTailActive[0] && mSlowEnv[0] < mPeakSinceTransient[0] * 0.78)
        mTailActive[0] = true;
    }

    // BOUNCE controls the actual release time of an independent tail envelope:
    // 25 ms (tight) -> approximately 112 ms (neutral) -> 500 ms (long).
    // The ratio against the unchanged reference envelope converts that release
    // difference into a smooth gain contour applied only to the tail region.
    const double tailReleaseSeconds = bounce <= 0.5
      ? 0.025 * std::pow(4.8, bounce * 2.0)
      : 0.120 * std::pow(4.1666666667, (bounce - 0.5) * 2.0);
    const double tailReleaseCoeff = 1.0 - std::exp(-1.0 / (tailReleaseSeconds * sr));
    const double tailCoeff = linkedMagnitude > mTailEnv[0] ? tailAttack : tailReleaseCoeff;
    mTailEnv[0] += tailCoeff * (linkedMagnitude - mTailEnv[0]);

    double tailMask = 0.0;
    double tailGainTarget = 1.0;
    if (mTailActive[0] && mPeakSinceTransient[0] > 1.0e-5)
    {
      mTailAgeSamples[0] += 1.0;
      const double tailStart = mPeakSinceTransient[0] * 0.78;
      const double tailSpan = std::max(mPeakSinceTransient[0] * 0.62, 1.0e-7);
      const double t = Clamp((tailStart - mSlowEnv[0]) / tailSpan, 0.0, 1.0);
      tailMask = t * t * (3.0 - 2.0 * t); // smoothstep: no abrupt region boundary

      const double envelopeRatio = mTailEnv[0] / std::max(mSlowEnv[0], 1.0e-7);
      tailGainTarget = Clamp(envelopeRatio, 0.25, 2.0);
      if (mSlowEnv[0] < 1.0e-6 && mTailEnv[0] < 1.0e-6)
      {
        mTailActive[0] = false;
        mPeakSinceTransient[0] = 0.0;
      }
    }
    mTailGain[0] += tailGainCoeff * (tailGainTarget - mTailGain[0]);

    // Complementary weights always sum to one. SAUCE touches the attack
    // component, JUICE the body, and BOUNCE the detected release/tail only.
    const double attackWeight = transientMask;
    const double decayWeight = tailMask * (1.0 - attackWeight);
    const double bodyWeight = std::max(0.0, 1.0 - attackWeight - decayWeight);

    for (int c = 0; c < nChans; ++c)
    {
      const double x = dry[c];
      double y = x * (attackWeight * sauceGain +
                      bodyWeight * juiceGain +
                      decayWeight * mTailGain[0]);

      // Memoryless, zero-latency normalized soft saturation. Keeping the
      // nonlinear path latency-free preserves dry/wet phase alignment.
      // CHILLI at zero is an exact bypass; increasing it adds harmonics.
      if (chilli > 1.0e-5)
      {
        const double drive = 1.0 + 14.0 * chilli;
        y = std::tanh(drive * y) / std::tanh(drive);
      }
      wet[c] = y;
    }

    // Oversample CHILLI 4x, low-pass decimate, and delay the dry path by
    // the same 8 samples. MIX therefore remains phase-aligned at every setting.
    double delayedDry[2] = {0.0, 0.0};
    double delayedWet[2] = {0.0, 0.0};
    mOversampler.ProcessFrame(dry, wet, nChans, 1.0 + 14.0 * chilli,
                              chilli > 1.0e-5, delayedDry, delayedWet);

    // MIX and LEVEL are applied after the aligned paths. The linked limiter
    // then adds 8 samples of lookahead and protects both channels together.
    double limiterInput[2] = {0.0, 0.0};
    double limitedOutput[2] = {0.0, 0.0};
    for (int c = 0; c < nChans; ++c)
      limiterInput[c] = (delayedDry[c] * (1.0 - mix) +
                         delayedWet[c] * mix) * outputGain;

    mLimiter.ProcessFrame(limiterInput, nChans, ceiling, limiterRelease, limitedOutput);
    for (int c = 0; c < nChans; ++c)
      outputs[c][s] = static_cast<sample>(limitedOutput[c]);
  }
}
#endif
