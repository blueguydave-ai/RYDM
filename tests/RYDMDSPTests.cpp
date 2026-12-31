#include "../RYDMDSP.h"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <utility>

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
    // High Sauce must not create a discontinuous gain step. The same
    // BandDynamics processor is used in Individual and each Full Track band.
    auto checkSauceSlew=[](rydm::BandDynamics& dynamics,double sauceDb) {
      double previous=0.8;
      double largestStep=0.0;
      double earlyPeak=0.0;
      for(int n=0;n<12000;++n) {
        const double detector=n==0?1.0:0.0;
        const double out=dynamics.Process(0.8,detector,48000.0,
                                          sauceDb,0,0.0,1,0.0,1,-60.0);
        if(n>0) largestStep=std::max(largestStep,std::abs(out-previous));
        if(n<240) earlyPeak=std::max(earlyPeak,std::abs(out));
        previous=out;
      }
      return std::pair<double,double>{largestStep,earlyPeak};
    };
    rydm::BandDynamics individual,low,mid,high;
    const auto individualResult=checkSauceSlew(individual,12.0);
    Require(individualResult.first<0.20,
            "maximum positive Individual Sauce remains click-safe");
    Require(individualResult.second>1.10,
            "positive Sauce restores transient impact within the first 5 ms");
    rydm::BandDynamics negativeSauce;
    Require(checkSauceSlew(negativeSauce,-12.0).first<0.20,
            "maximum negative Individual Sauce remains click-safe");
    Require(checkSauceSlew(low,12.0).first<0.20 && checkSauceSlew(mid,12.0).first<0.20 &&
            checkSauceSlew(high,12.0).first<0.20,
            "Full Track LOW/MID/HIGH Sauce paths each remain click-safe");
  }
  {
    const double neutral[rydm::TransferCurve::kParameterCount]={
      0.0,0.0,2.0/3.0,2.0/3.0,1.0,2.0/3.0,
      0.0,0.0,0.0,0.0,0.50,0.50,0.50,0.50
    };
    Require(std::abs(rydm::TransferCurve::Evaluate(0.0,neutral)-0.0)<1.0e-10 &&
            std::abs(rydm::TransferCurve::Evaluate(2.0/3.0,neutral)-2.0/3.0)<1.0e-10 &&
            std::abs(rydm::TransferCurve::Evaluate(1.0,neutral)-2.0/3.0)<1.0e-10,
            "default envelope anchors are -infinity/-infinity, 0/0 and +9/0 dB");
    Require(rydm::TransferCurve::DbToGraph(-INFINITY)==0.0 &&
            std::abs(rydm::TransferCurve::GraphToDb(2.0/3.0))<1.0e-10 &&
            std::abs(rydm::TransferCurve::GraphToDb(1.0)-9.0)<1.0e-10,
            "companded graph maps silence to -infinity, unity to 0 dB and top to +9 dB");
    double previousPosition=0.0;
    for(double db : {-120.0,-60.0,-36.0,-18.0,-9.0,-6.0,-3.0,0.0,3.0,6.0,9.0}) {
      const double position=rydm::TransferCurve::DbToGraph(db);
      Require(position>previousPosition && position<=1.0,
              "companded dB scale remains ordered across the full audio range");
      Require(std::abs(rydm::TransferCurve::GraphToDb(position)-db)<1.0e-8,
              "companded graph coordinate round-trips dB values");
      previousPosition=position;
    }
    const double compressed[rydm::TransferCurve::kParameterCount]={
      0.0,0.0,0.50,0.50,1.0,2.0/3.0,
      0.0,0.0,0.0,0.0,0.50,0.50,0.50,0.50
    };
    const double expanded[rydm::TransferCurve::kParameterCount]={
      0.0,0.0,0.50,0.10,1.0,1.0,
      0.0,0.0,0.0,0.0,0.50,0.50,0.50,0.50
    };
    const double quietX=0.25,loudX=0.85;
    const double compressedQuiet=rydm::TransferCurve::Evaluate(quietX,compressed);
    const double compressedLoud=rydm::TransferCurve::Evaluate(loudX,compressed);
    const double expandedQuiet=rydm::TransferCurve::Evaluate(quietX,expanded);
    const double expandedLoud=rydm::TransferCurve::Evaluate(loudX,expanded);
    Require((compressedLoud-compressedQuiet)<(loudX-quietX),
            "post-threshold curve can compress the input/output level range");
    Require((expandedLoud-expandedQuiet)>(loudX-quietX),
            "curve can expand the input/output level range");

    double bentUp[rydm::TransferCurve::kParameterCount]={
      0.0,0.0,2.0/3.0,2.0/3.0,1.0,2.0/3.0,
      0.0,0.0,0.0,0.0,1.0,0.50,0.50,0.50
    };
    double bentDown[rydm::TransferCurve::kParameterCount]={
      0.0,0.0,2.0/3.0,2.0/3.0,1.0,2.0/3.0,
      0.0,0.0,0.0,0.0,0.0,0.50,0.50,0.50
    };
    const double segmentMid=1.0/3.0;
    Require(rydm::TransferCurve::Evaluate(segmentMid,bentUp)>
            rydm::TransferCurve::Evaluate(segmentMid,neutral)&&
            rydm::TransferCurve::Evaluate(segmentMid,bentDown)<
            rydm::TransferCurve::Evaluate(segmentMid,neutral),
            "segment bend handles change convex/concave contour");
    // Double Curve tension must move the S-curve pivot in opposite
    // directions; the prior abs(bend) implementation ignored direction.
    const double doubleUp=rydm::TransferCurve::SegmentValue(0.35,0.0,1.0,0.8,1);
    const double doubleDown=rydm::TransferCurve::SegmentValue(0.35,0.0,1.0,-0.8,1);
    Require(std::abs(doubleUp-doubleDown)>0.02,
            "Double Curve tension responds directionally");
    Require(std::abs(rydm::TransferCurve::SegmentValue(0.0,0.2,0.8,0.8,1)-0.2)<1.0e-12 &&
            std::abs(rydm::TransferCurve::SegmentValue(1.0,0.2,0.8,-0.8,1)-0.8)<1.0e-12,
            "directional Double Curve retains exact endpoints");

    // All five Maximus-style segment modes must preserve their anchors,
    // remain bounded, and never reverse direction.
    for(int curveType=0;curveType<5;++curveType) {
      double previousUp=0.0,previousDown=1.0;
      for(int i=0;i<=1000;++i) {
        const double u=i/1000.0;
        const double up=rydm::TransferCurve::SegmentValue(u,0.0,1.0,0.35,curveType);
        const double down=rydm::TransferCurve::SegmentValue(u,1.0,0.0,0.35,curveType);
        Require(up>=-1.0e-12 && up<=1.0+1.0e-12 &&
                down>=-1.0e-12 && down<=1.0+1.0e-12,
                "all curve types remain inside their anchor range");
        Require(up+1.0e-12>=previousUp && down<=previousDown+1.0e-12,
                "all curve types remain monotonic");
        previousUp=up;
        previousDown=down;
      }
      Require(std::abs(rydm::TransferCurve::SegmentValue(0.0,0.2,0.8,0.35,curveType)-0.2)<1.0e-12 &&
              std::abs(rydm::TransferCurve::SegmentValue(1.0,0.2,0.8,0.35,curveType)-0.8)<1.0e-12,
              "all curve types preserve exact endpoints");
    }

    // Every bend setting must preserve segment direction and stay between
    // its anchors. This catches overshoot/clamping and near-step instability.
    for(int bendStep=-100;bendStep<=100;++bendStep) {
      const double bend=bendStep/100.0;
      double previousUp=0.0,previousDown=1.0;
      for(int i=0;i<=1000;++i) {
        const double u=i/1000.0;
        const double up=rydm::TransferCurve::SegmentValue(u,0.0,1.0,bend);
        const double down=rydm::TransferCurve::SegmentValue(u,1.0,0.0,bend);
        Require(up>=-1.0e-12 && up<=1.0+1.0e-12 &&
                down>=-1.0e-12 && down<=1.0+1.0e-12,
                "bent segments remain inside their anchor range");
        Require(up+1.0e-12>=previousUp && down<=previousDown+1.0e-12,
                "bent segments remain monotonic for every handle position");
        previousUp=up;
        previousDown=down;
      }
      Require(std::abs(rydm::TransferCurve::SegmentValue(0.0,0.2,0.8,bend)-0.2)<1.0e-12 &&
              std::abs(rydm::TransferCurve::SegmentValue(1.0,0.2,0.8,bend)-0.8)<1.0e-12,
              "bent segments preserve exact endpoints");
    }

    // Optional anchors are inserted in input order even when added out of order.
    double added[rydm::TransferCurve::kParameterCount]={
      0.0,0.0,2.0/3.0,2.0/3.0,1.0,2.0/3.0,
      0.30,0.20,0.45,0.40,0.50,0.50,0.50,0.50
    };
    double px[5]{},py[5]{}; int pointCount=0;
    rydm::TransferCurve::GetPoints(added,px,py,pointCount);
    Require(pointCount==5 && px[0]<px[1] && px[1]<px[2] &&
            px[2]<px[3] && px[3]<px[4],
            "optional points are sorted into input-level order");

    rydm::DynamicTransferCurve processor;
    Require(std::abs(processor.Process(0.0,48000.0,neutral)-1.0)<1.0e-12,
            "transfer curve remains unity at silence");
    double outputGain=1.0;
    for(int n=0;n<24000;++n) {
      const double sample=0.09*std::sin(2.0*3.141592653589793*110.0*n/48000.0);
      outputGain=processor.Process(std::abs(sample),48000.0,compressed);
      Require(std::isfinite(outputGain)&&outputGain>0.0,
              "transfer curve processor output remains finite and positive");
    }
    rydm::DynamicTransferCurve neutralProcessor, compressedProcessor;
    double neutralGain=1.0, compressedGain=1.0;
    for(int n=0;n<24000;++n) {
      neutralGain=neutralProcessor.Process(0.8,48000.0,neutral);
      compressedGain=compressedProcessor.Process(0.8,48000.0,compressed);
    }
    Require(compressedGain<neutralGain*0.95,
            "moving the graph threshold/ratio changes actual DSP output gain");

    rydm::DynamicTransferCurve movingCurve;
    double previousGain=1.0;
    double largestParameterStep=0.0;
    for(int n=0;n<48000;++n) {
      const double* activeCurve=n<24000?neutral:compressed;
      const double gain=movingCurve.Process(0.8,48000.0,activeCurve);
      if(n>=23999 && n<=24500)
        largestParameterStep=std::max(largestParameterStep,std::abs(gain-previousGain));
      previousGain=gain;
    }
    Require(largestParameterStep<0.01,
            "live curve changes produce smooth gain transitions without zipper steps");

    double gated[rydm::TransferCurve::kParameterCount]={
      0.0,0.0,2.0/3.0,0.0,1.0,2.0/3.0,
      0.0,0.0,0.0,0.0,0.50,0.50,0.50,0.50,0.0,0.0,0.0,0.0
    };
    double holdGate[rydm::TransferCurve::kParameterCount]={
      0.0,0.0,2.0/3.0,2.0/3.0,1.0,2.0/3.0,
      0.0,0.0,0.0,0.0,0.50,0.50,0.50,0.50,2.0,0.0,0.0,0.0
    };
    rydm::DynamicTransferCurve defaultQuietProcessor, defaultAtFloorProcessor;
    rydm::DynamicTransferCurve gateProcessor, inRangeGateProcessor, holdGateProcessor;
    double quietGain=1.0, atFloorGain=1.0, gateGain=1.0, inRangeGateGain=1.0, holdGateGain=1.0;
    constexpr double minus18Db=0.12589254117941673;
    for(int n=0;n<24000;++n) {
      quietGain=defaultQuietProcessor.Process(0.05,48000.0,neutral);
      atFloorGain=defaultAtFloorProcessor.Process(minus18Db,48000.0,neutral);
      gateGain=gateProcessor.Process(0.05,48000.0,gated);
      inRangeGateGain=inRangeGateProcessor.Process(0.20,48000.0,gated);
      holdGateGain=holdGateProcessor.Process(0.20,48000.0,holdGate);
    }
    Require(quietGain>0.95 && atFloorGain>0.95,
            "default curve preserves material below and exactly at the graph floor");

    double raisedFirst[rydm::TransferCurve::kParameterCount]={
      0.0,0.25,2.0/3.0,2.0/3.0,1.0,2.0/3.0,
      0.0,0.0,0.0,0.0,0.50,0.50,0.50,0.50
    };
    rydm::DynamicTransferCurve justBelowFormerMarker,atFormerMarker;
    double justBelowGain=1.0,atMarkerGain=1.0;
    for(int n=0;n<24000;++n) {
      justBelowGain=justBelowFormerMarker.Process(minus18Db*0.9995,48000.0,raisedFirst);
      atMarkerGain=atFormerMarker.Process(minus18Db,48000.0,raisedFirst);
    }
    Require(std::abs(justBelowGain-atMarkerGain)<0.01,
            "transfer response remains continuous across the former -18 dB marker");

    Require(gateGain<0.001 && inRangeGateGain<0.001 && holdGateGain<0.001,
            "flat-floor and Hold-to-MUTE transfer segments hard-gate the intended signal range");

    rydm::DynamicTransferCurve gateTransition;
    double previousGateGain=1.0, largestGateCloseStep=0.0, reopenedGain=0.0;
    for(int n=0;n<24000;++n) {
      const double* activeCurve=n<12000?neutral:gated;
      const double gain=gateTransition.Process(0.20,48000.0,activeCurve);
      if(n>=12000 && n<12500)
        largestGateCloseStep=std::max(largestGateCloseStep,std::abs(gain-previousGateGain));
      previousGateGain=gain;
    }
    for(int n=0;n<4000;++n)
      reopenedGain=gateTransition.Process(0.20,48000.0,neutral);
    Require(largestGateCloseStep<0.01 && reopenedGain>0.90,
            "gate closes smoothly and reopens promptly without chatter");
  }
  {
    // Saturation must preserve small-signal gain instead of adding a hidden
    // level boost when the drive is close to unity.
    RYDMChilliOversampler oversampler;
    const double input[2]={0.01,0.01};
    double output[2]={};
    for(int n=0;n<64;++n)
      oversampler.ProcessFrame(input,2,1.0001,true,output);
    Require(std::abs(output[0]-0.01)<1.0e-4 &&
            std::abs(output[1]-0.01)<1.0e-4,
            "near-zero saturation preserves small-signal level");

    RYDMChilliOversampler peakOversampler;
    const double peakInput[2]={1.0,1.0};
    for(int n=0;n<64;++n)
      peakOversampler.ProcessFrame(peakInput,2,10.0,true,output);
    Require(output[0]<0.35 && output[0]>0.25,
            "maximum saturation audibly rounds high-level peaks");

    RYDMChilliOversampler quietOversampler;
    const double quietInput[2]={0.12589254117941673,0.12589254117941673};
    for(int n=0;n<64;++n)
      quietOversampler.ProcessFrame(quietInput,2,10.0,true,output);
    Require(output[0]<quietInput[0]*0.97 && output[0]>quietInput[0]*0.90,
            "maximum saturation remains audible on quiet -18 dBFS material");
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
