#include "../RYDMDSP.h"
#include <cmath>
#include <cstdlib>
#include <iostream>

static void Require(bool ok, const char* message)
{
  if (!ok) { std::cerr << "FAIL: " << message << "\n"; std::exit(1); }
}

int main()
{
  {
    RYDMThreeBandSplitter split;
    double l=0.0,m=0.0,h=0.0;
    for (int n=0;n<20000;++n) {
      const double x=0.7*std::sin(2.0*3.141592653589793*0.037*n);
      split.Process(x,48000.0,l,m,h);
      Require(std::abs(l+m+h-x)<1.0e-12,"bands reconstruct input");
    }
  }
  {
    const double a=RYDMTailCurve::Gain(9600,48000,100,0,0,1);
    const double b=RYDMTailCurve::Gain(9600,48000,100,1,0,1);
    const double c=RYDMTailCurve::Gain(9600,48000,100,2,0,1);
    Require(a<b && b<c,"Bounce Sharp/Medium/Slow ordering");
    const double sharp=RYDMTailCurve::Gain(24000,48000,100,1,100,0);
    const double slow=RYDMTailCurve::Gain(24000,48000,100,1,100,2);
    Require(sharp<slow,"Tail response selector changes contour");
    double previous=1.0;
    for(int n=0;n<48000;++n) {
      const double g=RYDMTailCurve::Gain(n,48000,100,1,35,1);
      Require(g<=previous+1.0e-12,"release never rebounds");
      previous=g;
    }
    Require(std::abs(RYDMTailCurve::Gain(24000,48000,0,1,100,1)-1.0)<1.0e-12,
            "zero Bounce remains neutral");
  }
  {
    const double quiet = rydm::BandDynamics::ThresholdWeightDb(-48.0, -36.0);
    const double threshold = rydm::BandDynamics::ThresholdWeightDb(-36.0, -36.0);
    const double loud = rydm::BandDynamics::ThresholdWeightDb(-12.0, -36.0);
    Require(quiet < threshold && threshold < loud,
            "threshold progressively increases effect strength with level");
    Require(rydm::BandDynamics::ThresholdWeightDb(-60.0, -36.0) == 0.0 &&
            rydm::BandDynamics::ThresholdWeightDb(0.0, -36.0) == 1.0,
            "threshold soft knee has quiet and loud end-stops");
  }
  {
    rydm::BandDynamics low, mid, high;
    double lowOut=0.0, midOut=0.0, highOut=0.0;
    for(int n=0;n<24000;++n) {
      const double lowIn=0.3*std::sin(2.0*3.141592653589793*80*n/48000.0);
      const double midIn=0.3*std::sin(2.0*3.141592653589793*1000*n/48000.0);
      const double highIn=0.3*std::sin(2.0*3.141592653589793*8000*n/48000.0);
      lowOut=low.Process(lowIn,std::abs(lowIn),48000,0,1,0,1,0,1);
      midOut=mid.Process(midIn,std::abs(midIn),48000,0,1,0,1,0,1);
      highOut=high.Process(highIn,std::abs(highIn),48000,0,1,0,1,0,1);
    }
    Require(std::isfinite(lowOut)&&std::isfinite(midOut)&&std::isfinite(highOut),
            "independent band processors remain finite");
    // A transient in LOW is not shared with the MID or HIGH detector state.
    low.Reset();
    mid.Reset();
    high.Reset();
    for(int n=0;n<200;++n) {
      const double x=n==0?1.0:0.0;
      low.Process(x,std::abs(x),48000,6,0,70,2,70,2);
    }
    const double untouchedMid=mid.Process(0.01,0.01,48000,0,1,0,1,0,1);
    const double untouchedHigh=high.Process(0.01,0.01,48000,0,1,0,1,0,1);
    Require(std::abs(untouchedMid-0.01)<1.0e-12 && std::abs(untouchedHigh-0.01)<1.0e-12,
            "a transient in one band cannot alter another band's state");
  }
  {
    // Constant audio input isolates detector-driven gain discontinuities.
    // A second transient arrives while the first tight release is still active.
    rydm::BandDynamics dynamics;
    double previous=1.0;
    double largestRetriggerStep=0.0;
    double gainAtRetrigger=0.0, gainAfterRetrigger=0.0;
    constexpr int retriggerAt=10000;
    for(int n=0;n<retriggerAt+260;++n) {
      const double detector=(n==0 || n==retriggerAt) ? 1.0 : 0.0;
      const double out=dynamics.Process(1.0,detector,48000.0,0.0,1,-100.0,0,0.0,1);
      if(n>=retriggerAt-3 && n<=retriggerAt+12)
        largestRetriggerStep=std::max(largestRetriggerStep,std::abs(out-previous));
      if(n==retriggerAt) gainAtRetrigger=out;
      if(n==retriggerAt+240) gainAfterRetrigger=out;
      previous=out;
    }
    Require(largestRetriggerStep<0.02,
            "tight Bounce retrigger gain transition is click-safe");
    Require(gainAfterRetrigger>gainAtRetrigger+0.50,
            "new transient smoothly restores gain after tight Bounce");
  }
  {
    using rydm::DynamicTension;
    const double pivot = -24.0;
    Require(std::abs(DynamicTension::OutputLevelDb(pivot, -100.0)-pivot)<1.0e-12 &&
            std::abs(DynamicTension::OutputLevelDb(pivot, 100.0)-pivot)<1.0e-12,
            "TENSION keeps its pivot level fixed");
    Require(std::abs(DynamicTension::OutputLevelDb(-40.0, 0.0)+40.0)<1.0e-12,
            "zero TENSION is an exact neutral curve");
    const double quiet=-48.0, loud=-6.0;
    const double compressedQuiet=DynamicTension::OutputLevelDb(quiet,-100.0);
    const double compressedLoud=DynamicTension::OutputLevelDb(loud,-100.0);
    const double expandedQuiet=DynamicTension::OutputLevelDb(quiet,100.0);
    const double expandedLoud=DynamicTension::OutputLevelDb(loud,100.0);
    Require(compressedQuiet>quiet && compressedLoud<loud &&
            (compressedLoud-compressedQuiet)<(loud-quiet),
            "negative TENSION bends loud and quiet levels toward each other");
    Require(expandedQuiet<quiet && expandedLoud>loud &&
            (expandedLoud-expandedQuiet)>(loud-quiet),
            "positive TENSION bends loud and quiet levels further apart");
    Require(DynamicTension::GainDbForLevel(-120.0,-100.0)==0.0,
            "TENSION does not amplify the noise floor or silence");
    Require(std::abs(DynamicTension::GainDbForLevel(pivot,100.0))<1.0e-12,
            "TENSION applies no gain change at its reference level");
    DynamicTension a,b;
    double outA=0.0,outB=0.0;
    for(int n=0;n<24000;++n) {
      const double sample=0.09*std::sin(2.0*3.141592653589793*110.0*n/48000.0);
      const double linked=std::abs(sample);
      outA=a.Process(sample,linked,48000.0,-75.0);
      outB=b.Process(sample,linked,48000.0,-75.0);
    }
    Require(std::abs(outA-outB)<1.0e-12,
            "TENSION response is independent of unrelated parameter settings");
    Require(std::isfinite(outA),"TENSION output remains finite");
  }

  {
    // TENSION must alter the distance between quiet and loud passages,
    // rather than simply scaling the entire signal.
    auto measureSeparation = [](double amount) {
      rydm::DynamicTension tension;
      constexpr double sr = 48000.0;
      constexpr int segmentSamples = 24000;
      const double amplitudes[2] = {0.012, 0.50};
      double rms[2] = {};
      for (int segment=0; segment<2; ++segment) {
        double sumSquares = 0.0;
        for (int n=0; n<segmentSamples; ++n) {
          const double x = amplitudes[segment] *
            std::sin(2.0 * 3.141592653589793 * 110.0 * n / sr);
          const double y = tension.Process(x, std::abs(x), sr, amount);
          if (n >= segmentSamples / 2) sumSquares += y * y;
        }
        rms[segment] = std::sqrt(sumSquares / (segmentSamples / 2));
      }
      return 20.0 * std::log10(std::max(rms[1],1.0e-12) /
                               std::max(rms[0],1.0e-12));
    };
    const double neutralSeparation = measureSeparation(0.0);
    const double compressedSeparation = measureSeparation(-100.0);
    const double expandedSeparation = measureSeparation(100.0);
    Require(compressedSeparation < neutralSeparation - 3.0,
            "negative TENSION audibly reduces quiet-to-loud passage separation");
    Require(expandedSeparation > neutralSeparation + 3.0,
            "positive TENSION audibly increases quiet-to-loud passage separation");
  }
  {
    // Saturation + linked lookahead limiting must remain finite and respect
    // the configured -1 dBFS ceiling on both channels.
    RYDMChilliOversampler oversampler;
    RYDMLookaheadLimiter limiter;
    constexpr double ceiling=0.8912509381337456;
    const double release=1.0-std::exp(-1.0/(0.080*48000.0));
    double in[2]={}, saturated[2]={}, out[2]={};
    for(int n=0;n<50000;++n) {
      in[0]=1.25*std::sin(2.0*3.141592653589793*110.0*n/48000.0);
      in[1]=0.95*std::sin(2.0*3.141592653589793*220.0*n/48000.0);
      oversampler.ProcessFrame(in,2,5.0,true,saturated);
      limiter.ProcessFrame(saturated,2,ceiling,release,out);
      Require(std::isfinite(out[0])&&std::isfinite(out[1]),
              "oversampler and limiter output remain finite");
      Require(std::abs(out[0])<=ceiling+1.0e-9&&std::abs(out[1])<=ceiling+1.0e-9,
              "linked limiter respects the peak ceiling");
    }
  }
  std::cout<<"RYDM DSP regression tests passed.\n";
  return 0;
}
