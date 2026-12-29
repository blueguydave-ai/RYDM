#include "../RYDMDSP.h"
#include <cmath>
#include <cstdlib>
#include <iostream>

static void Require(bool condition, const char* message)
{
  if (!condition) { std::cerr << "FAIL: " << message << "\n"; std::exit(1); }
}

int main()
{
  {
    RYDMChilliOversampler dsp;
    double dryIn[2] = {0.0, 0.0}, wetIn[2] = {0.0, 0.0};
    double dryOut[2] = {}, wetOut[2] = {};
    for (int n = 0; n < 8; ++n)
    {
      if (n == 0) dryIn[0] = wetIn[0] = 1.0;
      dsp.ProcessFrame(dryIn, wetIn, 1, 8.0, false, dryOut, wetOut);
      Require(std::abs(dryOut[0]) < 1.0e-12, "dry path must respect the declared 8-sample delay");
      Require(std::abs(wetOut[0]) < 1.0e-12, "zero-saturation path must respect the same delay");
      dryIn[0] = wetIn[0] = 0.0;
    }
    dsp.ProcessFrame(dryIn, wetIn, 1, 8.0, false, dryOut, wetOut);
    Require(std::abs(dryOut[0] - 1.0) < 1.0e-12, "dry impulse must emerge at sample 8");
    Require(std::abs(wetOut[0] - 1.0) < 1.0e-12, "CHILLI zero must be an exact delayed bypass");
  }

  {
    RYDMChilliOversampler dsp;
    double dryIn[2] = {}, wetIn[2] = {}, dryOut[2] = {}, wetOut[2] = {};
    double difference = 0.0, maximum = 0.0;
    for (int n = 0; n < 12000; ++n)
    {
      wetIn[0] = 0.9 * std::sin(2.0 * 3.141592653589793 * 0.071 * n);
      dsp.ProcessFrame(dryIn, wetIn, 1, 12.0, true, dryOut, wetOut);
      if (n > 100)
      {
        difference += std::abs(wetOut[0] - dryOut[0]);
        maximum = std::max(maximum, std::abs(wetOut[0]));
      }
    }
    Require(difference > 100.0, "CHILLI must create measurable nonlinear change");
    Require(maximum <= 1.001, "normalized saturator must remain bounded");
  }

  {
    RYDMThreeBandSplitter splitter;
    double low = 0.0, mid = 0.0, high = 0.0;
    for (int n = 0; n < 20000; ++n)
    {
      const double input = 0.7 * std::sin(2.0 * 3.141592653589793 * 0.037 * n);
      splitter.Process(input, 48000.0, low, mid, high);
      Require(std::abs((low + mid + high) - input) < 1.0e-12,
              "three frequency bands must reconstruct the input exactly");
    }
  }

  {
    double previous = 1.0;
    for (int n = 0; n < 48000; ++n)
    {
      const double gain = RYDMTailCurve::Gain(static_cast<double>(n), 48000.0, -100.0);
      Require(gain <= previous + 1.0e-12, "negative BOUNCE tail gain must never rebound within a note");
      previous = gain;
    }
    Require(std::abs(RYDMTailCurve::Gain(24000.0, 48000.0, 0.0) - 1.0) < 1.0e-12,
            "zero BOUNCE must remain neutral");

    const double linear = RYDMTailCurve::Gain(24000.0, 48000.0, 100.0, 1, 0.0);
    const double downCurve = RYDMTailCurve::Gain(24000.0, 48000.0, 100.0, 1, 100.0);
    const double upCurve = RYDMTailCurve::Gain(24000.0, 48000.0, 100.0, 1, -100.0);
    Require(downCurve > linear && linear > upCurve,
            "TAIL tension must order downward, linear, and upward release curves");

    const double sharpBounce = RYDMTailCurve::Gain(9600.0, 48000.0, 100.0, 0, 0.0);
    const double mediumBounce = RYDMTailCurve::Gain(9600.0, 48000.0, 100.0, 1, 0.0);
    const double slowBounce = RYDMTailCurve::Gain(9600.0, 48000.0, 100.0, 2, 0.0);
    Require(sharpBounce < mediumBounce && mediumBounce < slowBounce,
            "BOUNCE response options must progressively lengthen the release");
    previous = 1.0;
    for (int n = 0; n < 48000; ++n)
    {
      const double gain = RYDMTailCurve::Gain(static_cast<double>(n), 48000.0, 100.0);
      Require(gain <= previous + 1.0e-12, "positive BOUNCE tail gain must never rebound within a note");
      previous = gain;
    }
  }

  {
    RYDMLookaheadLimiter limiter;
    double input[2] = {}, output[2] = {};
    for (int n = 0; n <= 8; ++n)
    {
      input[0] = n == 0 ? 2.0 : 0.0;
      limiter.ProcessFrame(input, 1, 0.5, 0.01, output);
      if (n < 8) Require(std::abs(output[0]) < 1.0e-12, "limiter must delay by 8 samples");
    }
    Require(std::abs(output[0] - 0.5) < 1.0e-9, "lookahead limiter must catch the impulse before output");
  }

  {
    RYDMLookaheadLimiter limiter;
    double input[2] = {}, output[2] = {};
    for (int n = 0; n <= 16; ++n)
    {
      input[0] = n == 8 ? 2.0 : 0.0;
      limiter.ProcessFrame(input, 1, 0.5, 0.01, output);
    }
    Require(std::abs(output[0] - 0.5) < 1.0e-9, "lookahead must protect a peak eight samples ahead");
  }

  std::cout << "RYDM DSP regression tests passed.\n";
  return 0;
}
