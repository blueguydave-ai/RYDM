#pragma once
#include <algorithm>
#include <array>
#include <cmath>

// Fixed 4x oversampling path. It is used only when saturation is enabled;
// the aligned bypass preserves the same latency when the drive is at zero.
class RYDMChilliOversampler
{
public:
  static constexpr int kLatencySamples = 8;
  static constexpr int kFactor = 4;
  static constexpr int kTaps = 62;

  RYDMChilliOversampler()
  {
    constexpr double fc = 0.125;
    constexpr double pi = 3.14159265358979323846;
    double sum = 0.0;
    for (int n = 0; n < kTaps; ++n)
    {
      const double m = static_cast<double>(n) - (kTaps - 1) * 0.5;
      const double sinc = std::abs(m) < 1.0e-12
        ? 1.0 : std::sin(2.0 * pi * fc * m) / (2.0 * pi * fc * m);
      const double window = 0.54 - 0.46 * std::cos(2.0 * pi * n / (kTaps - 1));
      mCoefficients[n] = 2.0 * fc * sinc * window;
      sum += mCoefficients[n];
    }
    for (double& coefficient : mCoefficients)
      coefficient /= sum;
  }

  void ProcessFrame(const double* dryIn, const double* wetIn, int channels,
                    double drive, bool enabled, double* dryOut, double* wetOut)
  {
    double bypass[2] = {0.0, 0.0};
    for (int c = 0; c < channels; ++c)
    {
      dryOut[c] = mDryDelay[c][mDelayPosition];
      mDryDelay[c][mDelayPosition] = dryIn[c];
      bypass[c] = mWetBypassDelay[c][mDelayPosition];
      mWetBypassDelay[c][mDelayPosition] = wetIn[c];
    }

    const double normalizer = std::max(std::tanh(std::max(1.0, drive)), 1.0e-9);
    double filtered[2] = {0.0, 0.0};
    for (int phase = 0; phase < kFactor; ++phase)
    {
      for (int c = 0; c < channels; ++c)
      {
        const double shaped = enabled
          ? std::tanh(std::max(1.0, drive) * wetIn[c]) / normalizer
          : wetIn[c];
        mHistory[c][mWritePosition] = shaped;
      }
      mWritePosition = (mWritePosition + 1) % kTaps;

      if (phase == 0)
      {
        for (int c = 0; c < channels; ++c)
        {
          double value = 0.0;
          for (int tap = 0; tap < kTaps; ++tap)
          {
            const int index = (mWritePosition + kTaps - 1 - tap) % kTaps;
            value += mCoefficients[tap] * mHistory[c][index];
          }
          filtered[c] = value;
        }
      }
    }

    for (int c = 0; c < channels; ++c)
    {
      const double safeFiltered = std::max(-1.0, std::min(1.0, filtered[c]));
      wetOut[c] = enabled ? safeFiltered : bypass[c];
    }

    mDelayPosition = (mDelayPosition + 1) % kLatencySamples;
  }

private:
  std::array<double, kTaps> mCoefficients {};
  std::array<std::array<double, kTaps>, 2> mHistory {};
  std::array<std::array<double, kLatencySamples>, 2> mDryDelay {};
  std::array<std::array<double, kLatencySamples>, 2> mWetBypassDelay {};
  int mWritePosition = 0;
  int mDelayPosition = 0;
};

// Monotonic per-note release. Bounce selects the available release duration;
// its three response settings scale that duration. Tail selects the contour:
// linear, convex/downward, or concave/upward. A release can never rebound.
class RYDMTailCurve
{
public:
  static double Gain(double ageSamples, double sampleRate, double bounce,
                     int bounceShape = 1, double tailTension = 0.0)
  {
    const double amount = std::min(1.0, std::abs(bounce) / 100.0);
    if (amount < 1.0e-9)
      return 1.0;

    double duration = bounce < 0.0
      ? 0.070 + 0.280 * (1.0 - amount)
      : 0.350 + 1.650 * amount;

    static constexpr double responseScale[3] = {0.65, 1.0, 1.50};
    const int response = std::max(0, std::min(2, bounceShape));
    duration *= responseScale[response];

    const double elapsed = std::max(0.0, ageSamples) / std::max(1.0, sampleRate);
    const double progress = std::min(1.0, elapsed / std::max(0.001, duration));
    const double tension = std::min(1.0, std::abs(tailTension) / 100.0);
    // Negative TAIL values produce a concave/upward release; positive values
    // produce a convex/downward release. The centre position is linear.
    const double curvePower = tailTension < 0.0
      ? 1.0 / (1.0 + 3.0 * tension)
      : 1.0 + 3.0 * tension;
    const double shapedProgress = std::pow(progress, curvePower);
    return 1.0 - amount * shapedProgress;
  }
};

// Complementary one-pole crossover. All three bands sum to the original.
class RYDMThreeBandSplitter
{
public:
  void Process(double input, double sampleRate, double& low, double& mid, double& high)
  {
    const double sr = std::max(sampleRate, 8000.0);
    const double lowA = 1.0 - std::exp(-2.0 * 3.14159265358979323846 * 250.0 / sr);
    const double highA = 1.0 - std::exp(-2.0 * 3.14159265358979323846 * 4000.0 / sr);
    mLowState += lowA * (input - mLowState);
    mWideState += highA * (input - mWideState);
    low = mLowState;
    mid = mWideState - mLowState;
    high = input - mWideState;
  }
private:
  double mLowState = 0.0;
  double mWideState = 0.0;
};

// Linked stereo lookahead limiter; catches peaks introduced by attack boost
// and saturation, with a smoothed release to avoid abrupt gain modulation.
class RYDMLookaheadLimiter
{
public:
  static constexpr int kLookaheadSamples = 8;
  static constexpr int kWindow = kLookaheadSamples + 1;

  void ProcessFrame(const double* input, int channels, double ceiling,
                    double releaseCoefficient, double* output)
  {
    for (int c = 0; c < channels; ++c)
      mBuffer[c][mWritePosition] = input[c];

    const int oldest = (mWritePosition + 1) % kWindow;
    double peak = 0.0;
    for (int c = 0; c < channels; ++c)
    {
      for (int i = 0; i < kWindow; ++i)
      {
        const int index = (oldest + i) % kWindow;
        peak = std::max(peak, std::abs(mBuffer[c][index]));
      }

      for (int i = 1; i < kWindow - 2; ++i)
      {
        const double p0 = mBuffer[c][(oldest + i - 1) % kWindow];
        const double p1 = mBuffer[c][(oldest + i) % kWindow];
        const double p2 = mBuffer[c][(oldest + i + 1) % kWindow];
        const double p3 = mBuffer[c][(oldest + i + 2) % kWindow];
        for (int q = 1; q <= 3; ++q)
        {
          const double t = 0.25 * q;
          const double t2 = t * t;
          const double t3 = t2 * t;
          const double interpolated = 0.5 * (
            2.0 * p1 + (-p0 + p2) * t +
            (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3) * t2 +
            (-p0 + 3.0 * p1 - 3.0 * p2 + p3) * t3);
          peak = std::max(peak, std::abs(interpolated));
        }
      }
    }

    const double targetGain = peak > ceiling ? ceiling / peak : 1.0;
    if (targetGain < mGain)
      mGain = targetGain;
    else
      mGain += releaseCoefficient * (targetGain - mGain);

    for (int c = 0; c < channels; ++c)
      output[c] = mBuffer[c][oldest] * mGain;

    mWritePosition = oldest;
  }

private:
  std::array<std::array<double, kWindow>, 2> mBuffer {};
  int mWritePosition = 0;
  double mGain = 1.0;
};
