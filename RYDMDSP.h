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
  static double ThresholdWeightDb(double levelDb, double thresholdDb)
  {
    const double position = Clamp((levelDb - (thresholdDb - 18.0)) / 36.0, 0.0, 1.0);
    return position * position * (3.0 - 2.0 * position);
  }
  double Process(double input, double linkedMagnitude, double sampleRate,
                 double sauceDb, int sauceShape, double bounce,
                 int bounceShape, double tail, int tailShape,
                 double thresholdDb = -36.0)
  {
    const double sr = std::max(8000.0, sampleRate);
    if (sr != mSampleRate) {
      mSampleRate = sr;
      mFastAttack = OnePole(0.0005, sr);
      mFastRelease = OnePole(0.025, sr);
      mSlowAttack = OnePole(0.008, sr);
      mSlowRelease = OnePole(0.120, sr);
      mTailSlew = OnePole(0.008, sr);
      mTailMaskSlew = OnePole(0.0030, sr);
      mThresholdWeightAttack = OnePole(0.0015, sr);
      mThresholdWeightRelease = OnePole(0.100, sr);
      static constexpr double attackTimes[3]={0.00035,0.0020,0.0080};
      static constexpr double releaseTimes[3]={0.018,0.055,0.140};
      for(int i=0;i<3;++i) {
        mSauceAttack[i]=OnePole(attackTimes[i],sr);
        mSauceRelease[i]=OnePole(releaseTimes[i],sr);
      }
    }
    const double fastCoeff = linkedMagnitude > mFastEnv ? mFastAttack : mFastRelease;
    const double slowCoeff = linkedMagnitude > mSlowEnv ? mSlowAttack : mSlowRelease;
    mFastEnv += fastCoeff * (linkedMagnitude - mFastEnv);
    mSlowEnv += slowCoeff * (linkedMagnitude - mSlowEnv);

    // Reuse the existing fast band envelope: it captures short transients
    // without adding a second detector or delaying threshold response.
    const double levelDb = 20.0 * std::log10(std::max(mFastEnv, 1.0e-9));
    const double thresholdTarget = ThresholdWeightDb(levelDb, thresholdDb);
    const double thresholdWeightCoeff = thresholdTarget > mThresholdWeight ? mThresholdWeightAttack : mThresholdWeightRelease;
    mThresholdWeight += thresholdWeightCoeff * (thresholdTarget - mThresholdWeight);

    // The live detector is used to calculate a smooth threshold weight. The
    // weight is latched per detected hit below so decaying tails retain the
    // strength assigned at the transient instead of fading the effect itself.

    const double relativeRise = (mFastEnv - mSlowEnv) / std::max(mSlowEnv, 1.0e-7);
    const double transientMask = Clamp((relativeRise - 0.44) / 0.90, 0.0, 1.0);
    const bool transientOn = transientMask > 0.22 && mFastEnv > 1.0e-5;
    const bool newTransient = transientOn && mArmed && mSamplesSinceTransient >= 0.002 * sr;

    if (newTransient)
    {
      // Track the slow envelope peak, not the fast attack envelope. The slow
      // detector is still rising at the transient entry; using mFastEnv here
      // falsely starts the release immediately and attenuates the new attack.
      mPeak = mSlowEnv;
      mTailActive = false;
      mTailAge = 0.0;
      // Do not hard-reset the gain. Re-arm smoothly to prevent retrigger clicks.
      mTailGainTarget = 1.0;
      mEventThresholdWeight = thresholdTarget;
      mArmed = false;
      mSamplesSinceTransient = 0.0;
    }
    else
      mSamplesSinceTransient += 1.0;

    // While no release is active, let the weight follow the live detector so
    // sustained/soft material is not stuck with the previous hit's weighting.
    if (!newTransient && !mTailActive && !transientOn)
      mEventThresholdWeight = mThresholdWeight;

    // Threshold scales Sauce, Bounce and Tail together for this detected hit.
    // Holding the weight through its release preserves the intended tail shape.
    sauceDb *= mEventThresholdWeight;
    bounce *= mEventThresholdWeight;
    tail *= mEventThresholdWeight;

    if (!transientOn && transientMask < 0.045)
      mArmed = true;

    if (mPeak > 1.0e-5)
    {
      mPeak = std::max(mPeak, mSlowEnv);
      if (!mTailActive && mSlowEnv < mPeak * 0.78)
        mTailActive = true;
    }

    double tailMaskTarget = 0.0;
    if (mTailActive && mPeak > 1.0e-5)
    {
      mTailAge += 1.0;
      const double start = mPeak * 0.78;
      const double span = std::max(mPeak * 0.62, 1.0e-7);
      const double progress = Clamp((start - mSlowEnv) / span, 0.0, 1.0);
      tailMaskTarget = progress * progress * (3.0 - 2.0 * progress);
      const double requested = TailCurve::Gain(mTailAge, sr, bounce, bounceShape, tail, tailShape);
      mTailGainTarget = std::min(mTailGainTarget, requested);
      if (mSlowEnv < 1.0e-6)
      {
        mTailActive = false;
        mPeak = 0.0;
      }
    }

    mTailGain += mTailSlew * (mTailGainTarget - mTailGain);
    // Retriggering must not instantly erase the old release mask. Slew the
    // mask independently so a tight Bounce cannot create a gain step/pop.
    mTailMask += mTailMaskSlew * (tailMaskTarget - mTailMask);
    // A new transient may smoothly restore the release state; ordinary release
    // remains monotonic and cannot rise again within the same detected note.
    const int shape = static_cast<int>(Clamp(sauceShape, 0, 2));
    const double attackCoeff = transientMask > mAttackWeight ? mSauceAttack[shape] : mSauceRelease[shape];
    mAttackWeight += attackCoeff * (transientMask - mAttackWeight);

    // Avoid an expensive dB conversion on the common neutral-Sauce path.
    const double attackGain = std::abs(sauceDb) < 1.0e-9
      ? 1.0 : std::pow(10.0, sauceDb / 20.0);
    const double transientGain = 1.0 + mAttackWeight * (attackGain - 1.0);
    const double releaseGain = (mTailMask < 1.0e-7 || std::abs(mTailGain - 1.0) < 1.0e-7)
      ? 1.0 : 1.0 + mTailMask * (1.0 - mAttackWeight) * (mTailGain - 1.0);
    return input * transientGain * releaseGain;
  }

  void Reset()
  {
    mFastEnv = mSlowEnv = mPeak = mTailAge = mAttackWeight = 0.0;
    mThresholdWeight = mEventThresholdWeight = 0.0;
    mTailGain = mTailGainTarget = 1.0;
    mTailMask = 0.0;
    mSamplesSinceTransient = 1.0e9;
    mTailActive = false;
    mArmed = true;
  }

private:
  double mFastEnv = 0.0, mSlowEnv = 0.0, mPeak = 0.0;
  double mTailAge = 0.0, mTailGain = 1.0, mTailGainTarget = 1.0;
  double mAttackWeight = 0.0, mSamplesSinceTransient = 1.0e9;
  double mSampleRate = 0.0;
  double mFastAttack = 0.0, mFastRelease = 0.0, mSlowAttack = 0.0, mSlowRelease = 0.0;
  double mTailSlew = 0.0, mTailMaskSlew = 0.0, mTailMask = 0.0;
  double mThresholdWeight = 0.0, mEventThresholdWeight = 0.0;
  double mThresholdWeightAttack = 0.0, mThresholdWeightRelease = 0.0;
  std::array<double,3> mSauceAttack{}, mSauceRelease{};
  bool mTailActive = false, mArmed = true;
};

// Dynamic contrast processor with a soft knee and slow loudness-centering.
// Negative values compress level differences; positive values expand them.
// A slow gain-mean tracker prevents the control from acting like a simple
// output-volume knob while preserving short-term level contrast.
class DynamicTension
{
public:
  static double OutputLevelDb(double inputLevelDb, double amount)
  {
    if (std::abs(amount) < 1.0e-9)
      return inputLevelDb;

    constexpr double pivotDb = -24.0;
    constexpr double kneeDb = 9.0;
    const double delta = inputLevelDb - pivotDb;
    const double distance = std::abs(delta);
    const double strength = Clamp(std::abs(amount) / 100.0, 0.0, 1.0);
    const double ratio = amount < 0.0
      ? 1.0 + 5.0 * strength   // up to 6:1 compression
      : 1.0 + 3.0 * strength;  // up to 4:1 expansion
    const double shapedDelta = amount < 0.0 ? delta / ratio : delta * ratio;
    const double kneePosition = Clamp((distance - kneeDb * 0.5) / kneeDb, 0.0, 1.0);
    const double knee = kneePosition * kneePosition * (3.0 - 2.0 * kneePosition);
    return pivotDb + delta + (shapedDelta - delta) * knee;
  }

  static double GainDbForLevel(double inputLevelDb, double amount)
  {
    const double activity = Clamp((inputLevelDb + 84.0) / 12.0, 0.0, 1.0);
    return Clamp((OutputLevelDb(inputLevelDb, amount) - inputLevelDb) * activity,
                 -24.0, 24.0);
  }

  double Process(double input, double linkedMagnitude, double sampleRate, double amount)
  {
    const double sr = std::max(8000.0, sampleRate);
    if (sr != mSampleRate) {
      mSampleRate = sr;
      mDetectorAttack = OnePole(0.002, sr);
      mDetectorRelease = OnePole(0.120, sr);
      mGainAttack = OnePole(0.003, sr);
      mGainRelease = OnePole(0.080, sr);
      mGainMeanCoeff = OnePole(8.0, sr);
    }

    const double magnitude = std::max(0.0, linkedMagnitude);
    const double power = magnitude * magnitude;
    const double detectorCoeff = power > mPowerEnvelope ? mDetectorAttack : mDetectorRelease;
    mPowerEnvelope += detectorCoeff * (power - mPowerEnvelope);
    const double rmsEnvelope = std::sqrt(std::max(0.0, mPowerEnvelope));
    const double levelDb = 20.0 * std::log10(std::max(rmsEnvelope, 1.0e-12));

    const double requestedGainDb = GainDbForLevel(levelDb, amount);
    const double gainCoeff = requestedGainDb < mGainDb ? mGainAttack : mGainRelease;
    mGainDb += gainCoeff * (requestedGainDb - mGainDb);

    // Track the long-term mean correction in dB and remove it from the
    // instantaneous correction. This keeps average loudness centred while
    // allowing louder and quieter passages to move in opposite directions.
    mGainMeanDb += mGainMeanCoeff * (mGainDb - mGainMeanDb);
    const double compensatedGain = std::pow(10.0, (mGainDb - mGainMeanDb) / 20.0);
    return input * compensatedGain;
  }

  void Reset()
  {
    mPowerEnvelope = 0.0;
    mGainDb = 0.0;
    mGainMeanDb = 0.0;
  }

private:
  double mSampleRate = 0.0;
  double mPowerEnvelope = 0.0;
  double mGainDb = 0.0, mGainMeanDb = 0.0;
  double mDetectorAttack = 0.0, mDetectorRelease = 0.0;
  double mGainAttack = 0.0, mGainRelease = 0.0, mGainMeanCoeff = 0.0;
};

// Complementary crossover: low + mid + high reconstructs the input exactly.
class ThreeBandSplitter
{
public:
  void Process(double input, double sampleRate, double& low, double& mid, double& high)
  {
    const double sr = std::max(sampleRate, 8000.0);
    if(sr!=mSampleRate) {
      mSampleRate=sr;
      mLowA=1.0-std::exp(-2.0*3.14159265358979323846*250.0/sr);
      mHighA=1.0-std::exp(-2.0*3.14159265358979323846*4000.0/sr);
    }
    mLow += mLowA * (input - mLow);
    mWide += mHighA * (input - mWide);
    low = mLow;
    mid = mWide - mLow;
    high = input - mWide;
  }
private:
  double mLow = 0.0, mWide = 0.0;
  double mSampleRate = 0.0, mLowA = 0.0, mHighA = 0.0;
};
} // namespace rydm

using RYDMTailCurve = rydm::TailCurve;
using RYDMThreeBandSplitter = rydm::ThreeBandSplitter;

class RYDMChilliOversampler
{
public:
  static constexpr int kLatencySamples = 8;
  void ProcessFrame(const double* wetIn, int channels,
                   double drive, bool enabled, double* wetOut)
  {
    // The nonlinear normalization is unnecessary when saturation is bypassed.
    const double normalizer = enabled
      ? std::max(std::tanh(std::max(1.0, drive)), 1.0e-9) : 1.0;
    for (int c=0;c<channels;++c) {
      wetOut[c]=mWet[c][mPos];
      if (!enabled) {
        mWet[c][mPos]=wetIn[c];
        mPrevious[c]=wetIn[c];
      } else {
        const double previous=mPrevious[c];
        double sum=0.0;
        for(int phase=1;phase<=4;++phase) {
          const double t=static_cast<double>(phase)/4.0;
          const double interpolated=previous+(wetIn[c]-previous)*t;
          sum+=std::tanh(std::max(1.0,drive)*interpolated)/normalizer;
        }
        mPrevious[c]=wetIn[c];
        mWet[c][mPos]=sum*0.25;
      }
    }
    mPos=(mPos+1)%kLatencySamples;
  }
private:
  std::array<std::array<double,kLatencySamples>,2> mWet{};
  std::array<double,2> mPrevious{};
  int mPos=0;
};

class RYDMLookaheadLimiter
{
public:
  static constexpr int kLookaheadSamples=8;
  static constexpr int kWindow=kLookaheadSamples+1;
  void ProcessFrame(const double* input,int channels,double ceiling,
                    double releaseCoefficient,double* output)
  {
    for(int c=0;c<channels;++c) mBuffer[c][mWrite]=input[c];
    const int oldest=(mWrite+1)%kWindow;
    double peak=0.0;
    for(int c=0;c<channels;++c)
      for(int i=0;i<kWindow;++i)
        peak=std::max(peak,std::abs(mBuffer[c][(oldest+i)%kWindow]));
    const double target=peak>ceiling?ceiling/peak:1.0;
    if(target<mGain) mGain=target;
    else mGain+=releaseCoefficient*(target-mGain);
    for(int c=0;c<channels;++c) output[c]=mBuffer[c][oldest]*mGain;
    mWrite=oldest;
  }
private:
  std::array<std::array<double,kWindow>,2> mBuffer{};
  int mWrite=0;
  double mGain=1.0;
};
