#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace rydm
{
inline double Clamp(double x, double lo, double hi)
{
  return std::max(lo, std::min(hi, x));
}

inline double OnePole(double timeSeconds, double sampleRate)
{
  return 1.0 - std::exp(-1.0 / (std::max(0.00001, timeSeconds) * std::max(1.0, sampleRate)));
}

// A monotonic release curve. Bounce determines duration/depth; Tail determines
// curvature; the Tail response selector changes how quickly that contour bends.
class TailCurve
{
public:
  static double Gain(double ageSamples, double sampleRate, double bounce,
                     int bounceShape, double tail, int tailShape)
  {
    const double amount = Clamp(std::abs(bounce) / 100.0, 0.0, 1.0);
    if (amount < 1.0e-9)
      return 1.0;

    double duration = bounce < 0.0
      ? 0.070 + 0.280 * (1.0 - amount)
      : 0.350 + 1.650 * amount;
    static constexpr double bounceScale[3] = {0.65, 1.0, 1.50};
    static constexpr double tailScale[3] = {0.65, 1.0, 1.50};
    duration *= bounceScale[static_cast<int>(Clamp(bounceShape, 0, 2))];

    const double elapsed = std::max(0.0, ageSamples) / std::max(1.0, sampleRate);
    const double progress = Clamp(elapsed / std::max(0.001, duration), 0.0, 1.0);
    const double tension = Clamp(std::abs(tail) / 100.0, 0.0, 1.0);
    const double basePower = tail < 0.0 ? 1.0 / (1.0 + 3.0 * tension)
                                        : 1.0 + 3.0 * tension;
    const double response = tailScale[static_cast<int>(Clamp(tailShape, 0, 2))];
    const double power = std::pow(basePower, response);
    return 1.0 - amount * std::pow(progress, power);
  }
};

// Independent mono detector/state. Instantiate once per frequency band and
// feed it the stereo-linked magnitude/mono band signal, never another band.
class BandDynamics
{
public:
  double Process(double input, double linkedMagnitude, double sampleRate,
                 double sauceDb, int sauceShape, double bounce,
                 int bounceShape, double tail, int tailShape)
  {
    const double sr = std::max(8000.0, sampleRate);
    const double fastCoeff = linkedMagnitude > mFastEnv ? OnePole(0.0005, sr) : OnePole(0.025, sr);
    const double slowCoeff = linkedMagnitude > mSlowEnv ? OnePole(0.008, sr) : OnePole(0.120, sr);
    mFastEnv += fastCoeff * (linkedMagnitude - mFastEnv);
    mSlowEnv += slowCoeff * (linkedMagnitude - mSlowEnv);

    const double relativeRise = (mFastEnv - mSlowEnv) / std::max(mSlowEnv, 1.0e-7);
    const double transientMask = Clamp((relativeRise - 0.44) / 0.90, 0.0, 1.0);
    const bool transientOn = transientMask > 0.22 && mFastEnv > 1.0e-5;
    const bool newTransient = transientOn && mArmed && mSamplesSinceTransient >= 0.002 * sr;

    if (newTransient)
    {
      mPeak = std::max(mFastEnv, mSlowEnv);
      mTailActive = false;
      mTailAge = 0.0;
      // Do not hard-reset the gain. Re-arm smoothly to prevent retrigger clicks.
      mTailGainTarget = 1.0;
      mArmed = false;
      mSamplesSinceTransient = 0.0;
    }
    else
      mSamplesSinceTransient += 1.0;

    if (!transientOn && transientMask < 0.045)
      mArmed = true;

    if (mPeak > 1.0e-5)
    {
      mPeak = std::max(mPeak, mSlowEnv);
      if (!mTailActive && mSlowEnv < mPeak * 0.78)
        mTailActive = true;
    }

    double tailMask = 0.0;
    if (mTailActive && mPeak > 1.0e-5)
    {
      mTailAge += 1.0;
      const double start = mPeak * 0.78;
      const double span = std::max(mPeak * 0.62, 1.0e-7);
      const double progress = Clamp((start - mSlowEnv) / span, 0.0, 1.0);
      tailMask = progress * progress * (3.0 - 2.0 * progress);
      const double requested = TailCurve::Gain(mTailAge, sr, bounce, bounceShape, tail, tailShape);
      mTailGainTarget = std::min(mTailGainTarget, requested);
      if (mSlowEnv < 1.0e-6)
      {
        mTailActive = false;
        mPeak = 0.0;
      }
    }

    const double gainSlew = OnePole(0.008, sr);
    mTailGain += gainSlew * (mTailGainTarget - mTailGain);
    // A new transient may smoothly restore the release state; ordinary release
    // remains monotonic and cannot rise again within the same detected note.
    const double attackTimes[3] = {0.00035, 0.0020, 0.0080};
    const double releaseTimes[3] = {0.018, 0.055, 0.140};
    const int shape = static_cast<int>(Clamp(sauceShape, 0, 2));
    const double attackCoeff = OnePole(transientMask > mAttackWeight ? attackTimes[shape] : releaseTimes[shape], sr);
    mAttackWeight += attackCoeff * (transientMask - mAttackWeight);

    const double attackGain = std::pow(10.0, sauceDb / 20.0);
    const double transientGain = 1.0 + mAttackWeight * (attackGain - 1.0);
    const double releaseGain = 1.0 + tailMask * (1.0 - mAttackWeight) * (mTailGain - 1.0);
    return input * transientGain * releaseGain;
  }

  void Reset()
  {
    mFastEnv = mSlowEnv = mPeak = mTailAge = mAttackWeight = 0.0;
    mTailGain = mTailGainTarget = 1.0;
    mSamplesSinceTransient = 1.0e9;
    mTailActive = false;
    mArmed = true;
  }

private:
  double mFastEnv = 0.0, mSlowEnv = 0.0, mPeak = 0.0;
  double mTailAge = 0.0, mTailGain = 1.0, mTailGainTarget = 1.0;
  double mAttackWeight = 0.0, mSamplesSinceTransient = 1.0e9;
  bool mTailActive = false, mArmed = true;
};

// Complementary crossover: low + mid + high reconstructs the input exactly.
class ThreeBandSplitter
{
public:
  void Process(double input, double sampleRate, double& low, double& mid, double& high)
  {
    const double sr = std::max(sampleRate, 8000.0);
    const double lowA = OnePole(1.0 / (2.0 * 3.14159265358979323846 * 250.0), sr);
    const double highA = OnePole(1.0 / (2.0 * 3.14159265358979323846 * 4000.0), sr);
    mLow += lowA * (input - mLow);
    mWide += highA * (input - mWide);
    low = mLow;
    mid = mWide - mLow;
    high = input - mWide;
  }
private:
  double mLow = 0.0, mWide = 0.0;
};
} // namespace rydm

using RYDMTailCurve = rydm::TailCurve;
using RYDMThreeBandSplitter = rydm::ThreeBandSplitter;
