#include "RYDM.h"
#include "RYDMDSP.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"
#include "resources/resource.h"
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
    g->EnableTooltips(true);

    // Both supplied artworks are compiled into the VST3 resource table.
    // background.jpg is deliberately loaded as JPEG: the repository file
    // named background.png is JPEG-encoded, despite its filename.
    const IBitmap background = g->LoadBitmap(RYDM_BACKGROUND);
    const IBitmap knob = g->LoadBitmap(RYDM_KNOB);
    if (background.IsValid())
      g->AttachControl(new IBitmapControl(IRECT(0.f, 0.f, 770.f, 1000.f), background));
    else
      g->AttachPanelBackground(IColor(255, 8, 10, 15));

    const IColor label(235, 232, 237, 242);
    const IColor amber(220, 238, 166, 91);
    const IColor shadow(70, 0, 0, 0);
    const IText labelStyle(15.f, label, "Arial", EAlign::Center, EVAlign::Middle);

    struct KnobSlot { float cx; float cy; int param; const char* title; const char* hint; };
    const KnobSlot slots[] = {
      { 145.f, 650.f, kBounce, "BOUNCE", "TAIL LENGTH  /  -100  TO  +100" },
      { 385.f, 650.f, kSauce, "SAUCE", "TRANSIENT SOFT  /  HARD" },
      { 625.f, 650.f, kChilli, "FREQUENCY", "LOW  /  MID  /  HIGH  /  ALL" },
      { 265.f, 855.f, kMix, "MIX", "DRY  /  WET" },
      { 505.f, 855.f, kLevel, "VOLUME", "OUTPUT LEVEL" }
    };

    if (knob.IsValid())
    {
      for (const auto& slot : slots)
      {
        const float diameter = 112.f;
        const IRECT knobBounds(slot.cx - diameter * 0.5f, slot.cy - diameter * 0.5f,
                               slot.cx + diameter * 0.5f, slot.cy + diameter * 0.5f);
        // Soft contact shadow, layered behind the real user-supplied knob art.
        g->AttachControl(new ILambdaControl(
          IRECT(knobBounds.L - 13.f, knobBounds.T - 13.f, knobBounds.R + 13.f, knobBounds.B + 13.f),
          [shadow](ILambdaControl*, IGraphics& ctx, IRECT& r) {
            const float cx = r.MW(), cy = r.MH() + 3.f;
            ctx.FillCircle(IColor(18, 0, 0, 0), cx, cy, r.W() * 0.49f);
            ctx.FillCircle(IColor(32, 0, 0, 0), cx, cy, r.W() * 0.43f);
            ctx.FillCircle(shadow, cx, cy, r.W() * 0.36f);
          }, 1000, false));
        // The PNG itself is the zero-angle reference. Bipolar controls are
        // initialized at their midpoint, so the diagonal pointer is preserved.
        g->AttachControl(new IBKnobRotaterControl(knobBounds, knob, slot.param));
        g->AttachControl(new ITextControl(
          IRECT(slot.cx - 104.f, knobBounds.B + 5.f, slot.cx + 104.f, knobBounds.B + 31.f),
          slot.title, labelStyle));
        g->AttachControl(new ITextControl(
          IRECT(slot.cx - 112.f, knobBounds.B + 30.f, slot.cx + 112.f, knobBounds.B + 52.f),
          slot.hint, IText(9.f, amber, "Arial", EAlign::Center, EVAlign::Middle)));
      }
    }
    else
    {
      RYDMLog("EDITOR_LAYOUT: knob bitmap resource could not be loaded");
    }
    RYDMLog("EDITOR_LAYOUT: five artwork-based bitmap controls attached");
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
