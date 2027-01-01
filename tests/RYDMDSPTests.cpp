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
    double l=0.0,m=0.0,h=0.0,inputEnergy=0.0,outputEnergy=0.0;
    for (int n=0;n<40000;++n) {
      const double x=0.7*std::sin(2.0*3.141592653589793*0.037*n);
      split.Process(x,48000.0,l,m,h);
      if(n>=20000) {
        inputEnergy+=x*x;
        const double sum=l+m+h;
        outputEnergy+=sum*sum;
      }
    }
    const double inputRms=std::sqrt(inputEnergy/20000.0);
    const double outputRms=std::sqrt(outputEnergy/20000.0);
    Require(std::abs(outputRms-inputRms)<inputRms*0.01,
            "Linkwitz-Riley band sum preserves flat magnitude response");
  }
  {
    // Verify complementary crossover summing across the audible spectrum and
    // at common host sample rates, not only at one mid-band test frequency.
    for(const double sr : {44100.0, 48000.0, 96000.0}) {
      for(const double frequency : {80.0, 250.0, 500.0, 1000.0, 4000.0, 8000.0, 16000.0, 20000.0}) {
        if(frequency>=sr*0.45) continue;
        RYDMThreeBandSplitter split;
        split.SetCutoffs(sr,250.0,4000.0);
        double inputEnergy=0.0,outputEnergy=0.0,low=0.0,mid=0.0,high=0.0;
        for(int n=0;n<24000;++n) {
          const double x=0.5*std::sin(2.0*3.141592653589793*frequency*n/sr);
          split.Process(x,sr,low,mid,high);
          if(n>=12000) {
            inputEnergy+=x*x;
            const double sum=low+mid+high;
            outputEnergy+=sum*sum;
          }
        }
        const double ratio=std::sqrt(outputEnergy/inputEnergy);
        Require(ratio>0.98 && ratio<1.02,
                "three-band crossover recombination remains level-flat across frequencies and sample rates");
      }
    }
  }
  {
    auto measureBands=[](double frequency,double lowMid,double midHigh) {
      RYDMThreeBandSplitter split;
      split.SetCutoffs(48000.0,lowMid,midHigh);
      double low=0.0,mid=0.0,high=0.0;
      double lowEnergy=0.0,midEnergy=0.0,highEnergy=0.0;
      for(int n=0;n<48000;++n) {
        const double input=std::sin(2.0*3.141592653589793*frequency*n/48000.0);
        split.Process(input,48000.0,low,mid,high);
        if(n>=24000) {
          lowEnergy+=low*low;
          midEnergy+=mid*mid;
          highEnergy+=high*high;
        }
      }
      const double count=24000.0;
      return std::array<double,3>{std::sqrt(lowEnergy/count),
                                  std::sqrt(midEnergy/count),
                                  std::sqrt(highEnergy/count)};
    };
    const auto lowTone=measureBands(80.0,250.0,4000.0);
    const auto midTone=measureBands(1000.0,250.0,4000.0);
    const auto highTone=measureBands(8000.0,250.0,4000.0);
    Require(lowTone[0]>lowTone[1]*5.0 && lowTone[0]>lowTone[2]*5.0,
            "LOW band rejects MID/HIGH content with steep crossover slopes");
    Require(midTone[1]>midTone[0]*5.0 && midTone[1]>midTone[2]*5.0,
            "MID band isolates content between its crossover boundaries");
    Require(highTone[2]>highTone[0]*5.0 && highTone[2]>highTone[1]*2.0,
            "HIGH band rejects LOW/MID content");
    const auto before=measureBands(300.0,250.0,4000.0);
    const auto after=measureBands(300.0,500.0,4000.0);
    Require(after[0]>before[0]*1.25,
            "moving the LOW/MID bracket moves the actual crossover frequency");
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
    // Exercise the real audio path with decaying sine bursts rather than a
    // constant sample plus an artificial detector impulse. A new hit is sent
    // while the first Bounce tail is still active.
    rydm::BandDynamics dynamics;
    constexpr int sr=48000, firstHit=0, secondHit=10000, burstLength=480;
    double inputPeak=0.0, outputPeak=0.0, retriggerInputPeak=0.0, retriggerOutputPeak=0.0;
    double largestOutputStep=0.0, previousOutput=0.0;
    for(int n=0;n<secondHit+burstLength;++n) {
      const int age=n<firstHit? -1 : (n<secondHit ? n-firstHit : n-secondHit);
      const bool inBurst=age>=0 && age<burstLength;
      const double envelope=inBurst?std::exp(-static_cast<double>(age)/145.0):0.0;
      const double phase=static_cast<double>(age)*2.0*3.14159265358979323846*110.0/sr;
      const double audio=inBurst?0.9*envelope*std::sin(phase):0.0;
      const double out=audio*dynamics.Process(1.0,std::abs(audio),sr,0.0,0,-100.0,0,0.0,1,-60.0);
      if(inBurst && age<240) {
        if(n<secondHit) { inputPeak=std::max(inputPeak,std::abs(audio)); outputPeak=std::max(outputPeak,std::abs(out)); }
        else { retriggerInputPeak=std::max(retriggerInputPeak,std::abs(audio)); retriggerOutputPeak=std::max(retriggerOutputPeak,std::abs(out)); }
      }
      if(n>0) largestOutputStep=std::max(largestOutputStep,std::abs(out-previousOutput));
      previousOutput=out;
    }
    Require(inputPeak>0.4 && outputPeak>inputPeak*0.90,
            "first real waveform transient retains its peak through the audio path");
    Require(retriggerInputPeak>0.4 && retriggerOutputPeak>retriggerInputPeak*0.90,
            "retrigger peak is protected while the previous Bounce tail is active");
    Require(largestOutputStep<0.20,
            "real waveform retrigger remains free of abrupt sample gain steps");
  }
  {
    // Validate Sauce on an actual waveform. The same BandDynamics engine is
    // used by Individual and each independent Full Track band.
    auto measureBurst=[](rydm::BandDynamics& dynamics,double sauceDb) {
      constexpr int sr=48000, length=480;
      double inPeak=0.0,outPeak=0.0,largestStep=0.0,previous=0.0;
      for(int n=0;n<length;++n) {
        const double env=std::exp(-static_cast<double>(n)/145.0);
        const double phase=static_cast<double>(n)*2.0*3.14159265358979323846*110.0/sr;
        const double input=0.9*env*std::sin(phase);
        const double output=input*dynamics.Process(1.0,std::abs(input),sr,sauceDb,0,0.0,1,0.0,1,-60.0);
        inPeak=std::max(inPeak,std::abs(input));
        outPeak=std::max(outPeak,std::abs(output));
        if(n>0) largestStep=std::max(largestStep,std::abs(output-previous));
        previous=output;
      }
      return std::array<double,3>{inPeak,outPeak,largestStep};
    };
    rydm::BandDynamics individual,low,mid,high,negative;
    const auto positive=measureBurst(individual,12.0);
    Require(positive[1]>positive[0]*1.15,
            "positive Sauce increases the measured peak of a real transient");
    Require(positive[2]<0.20,
            "positive Sauce remains click-safe on a real waveform");
    const auto reduced=measureBurst(negative,-12.0);
    Require(reduced[1]<reduced[0]*0.95,
            "negative Sauce reduces the measured peak of a real transient");
    Require(measureBurst(low,12.0)[1]>1.0 &&
            measureBurst(mid,12.0)[1]>1.0 &&
            measureBurst(high,12.0)[1]>1.0,
            "Full Track LOW/MID/HIGH paths preserve the positive Sauce response");
  }
  {
    const double neutral[rydm::TransferCurve::kParameterCount]={
      0.0,0.0,2.0/3.0,2.0/3.0,1.0,1.0,
      0.0,0.0,0.0,0.0,0.50,0.50,0.50,0.50
    };
    for(int i=0;i<=100;++i) {
      const double x=static_cast<double>(i)/100.0;
      Require(std::abs(rydm::TransferCurve::Evaluate(x,neutral)-x)<1.0e-9,
              "default transfer curve is identity across the full input axis");
    }
    Require(rydm::TransferCurve::IsIdentity(neutral),
            "default band curve is recognized as a transparent identity");
    double nonIdentity[rydm::TransferCurve::kParameterCount];
    for(int i=0;i<rydm::TransferCurve::kParameterCount;++i) nonIdentity[i]=neutral[i];
    nonIdentity[3]=0.50;
    Require(!rydm::TransferCurve::IsIdentity(nonIdentity),
            "a changed curve anchor disables neutral crossover bypass");
    // The host stores bend controls before optional point coordinates,
    // while the evaluator expects all five point pairs before the bends.
    // Verify that custom points and bends retain their distinct meanings.
    const double hostControls[rydm::TransferCurve::kParameterCount]={
      0.0,0.0,2.0/3.0,2.0/3.0,1.0,2.0/3.0,
      0.50,0.50,0.50,0.50,
      0.25,0.10,0.45,0.40,
      0.0,0.0,0.0,0.0
    };
    double packedCurve[rydm::TransferCurve::kParameterCount]{};
    rydm::TransferCurve::PackControlValues(hostControls,packedCurve);
    Require(std::abs(packedCurve[6]-0.25)<1.0e-12 &&
            std::abs(packedCurve[7]-0.10)<1.0e-12 &&
            std::abs(packedCurve[8]-0.45)<1.0e-12 &&
            std::abs(packedCurve[9]-0.40)<1.0e-12 &&
            std::abs(packedCurve[10]-0.50)<1.0e-12 &&
            std::abs(packedCurve[13]-0.50)<1.0e-12,
            "host curve packing keeps optional points separate from neutral bends");
    double packedX[5]{},packedY[5]{}; int packedCount=0;
    rydm::TransferCurve::GetPoints(packedCurve,packedX,packedY,packedCount);
    Require(packedCount==5 && std::abs(packedX[1]-0.25)<1.0e-12 &&
            std::abs(packedY[1]-0.10)<1.0e-12 &&
            std::abs(packedX[2]-0.45)<1.0e-12 &&
            std::abs(packedY[2]-0.40)<1.0e-12,
            "packed optional anchors remain editable and are sorted by input level");

    Require(std::abs(rydm::TransferCurve::Evaluate(0.0,neutral)-0.0)<1.0e-10 &&
            std::abs(rydm::TransferCurve::Evaluate(2.0/3.0,neutral)-2.0/3.0)<1.0e-10 &&
            std::abs(rydm::TransferCurve::Evaluate(1.0,neutral)-1.0)<1.0e-10,
            "default envelope anchors form a neutral identity diagonal");
    Require(rydm::TransferCurve::DbToGraph(-INFINITY)==0.0 &&
            std::abs(rydm::TransferCurve::GraphToDb(2.0/3.0))<1.0e-10 &&
            std::abs(rydm::TransferCurve::GraphToDb(1.0)-18.0)<1.0e-10,
            "companded graph maps silence to -infinity, unity to 0 dB and top to +18 dB");
    double previousPosition=0.0;
    for(double db : {-120.0,-60.0,-36.0,-18.0,-9.0,-6.0,-3.0,0.0,3.0,6.0,9.0,12.0,18.0}) {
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
    const double defaultThreshold=rydm::TransferCurve::DbToGraph(-36.0);
    double thresholdCurve[rydm::TransferCurve::kParameterCount]={
      0.0,0.0,defaultThreshold,defaultThreshold,1.0,defaultThreshold,
      0.0,0.0,0.0,0.0,0.50,0.50,0.50,0.50
    };
    const double belowThreshold=rydm::TransferCurve::DbToGraph(-42.0);
    const double aboveThreshold=rydm::TransferCurve::DbToGraph(-24.0);
    Require(std::abs(rydm::TransferCurve::GraphToDb(defaultThreshold)+36.0)<1.0e-8 &&
            std::abs(rydm::TransferCurve::EvaluateCompressor(belowThreshold,thresholdCurve)-belowThreshold)<1.0e-9 &&
            rydm::TransferCurve::EvaluateCompressor(aboveThreshold,thresholdCurve)<aboveThreshold,
            "a -36 dB default threshold stays transparent below threshold and compresses above it");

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
    // Flat anchor pairs must still be shapeable by the bend handle.
    double flatNeutral[rydm::TransferCurve::kParameterCount]={
      0.0,0.0,2.0/3.0,2.0/3.0,1.0,2.0/3.0,
      0.0,0.0,0.0,0.0,0.50,0.50,0.50,0.50
    };
    double flatBendUp[rydm::TransferCurve::kParameterCount]{};
    double flatBendDown[rydm::TransferCurve::kParameterCount]{};
    for(int i=0;i<rydm::TransferCurve::kParameterCount;++i)
      flatBendUp[i]=flatBendDown[i]=flatNeutral[i];
    flatBendUp[11]=1.0;
    flatBendDown[11]=0.0;
    const double flatMid=0.84;
    const double flatBase=rydm::TransferCurve::Evaluate(flatMid,flatNeutral);
    const double flatUp=rydm::TransferCurve::Evaluate(flatMid,flatBendUp);
    const double flatDown=rydm::TransferCurve::Evaluate(flatMid,flatBendDown);
    Require(flatUp>flatBase+0.02 && flatDown<flatBase-0.02,
            "bend handles visibly curve horizontal segments in both directions");
    const double flatCompressorBase=rydm::TransferCurve::EvaluateCompressor(flatMid,flatNeutral);
    const double flatCompressorUp=rydm::TransferCurve::EvaluateCompressor(flatMid,flatBendUp);
    const double flatCompressorDown=rydm::TransferCurve::EvaluateCompressor(flatMid,flatBendDown);
    Require(flatCompressorUp>flatCompressorBase+0.02 &&
            flatCompressorDown<=flatCompressorBase+1.0e-9 &&
            flatCompressorUp<=flatMid && flatCompressorDown<=flatMid,
            "compressor DSP responds to bend changes while remaining compression-only");
    Require(std::abs(rydm::TransferCurve::BendFromNormalized(0.0)+4.0)<1.0e-12 &&
            std::abs(rydm::TransferCurve::BendFromNormalized(0.5))<1.0e-12 &&
            std::abs(rydm::TransferCurve::BendFromNormalized(1.0)-4.0)<1.0e-12,
            "UI bend normalization and DSP share the full signed ±4 range");

    // Double Curve tension must move the S-curve pivot in opposite
    // directions; the prior abs(bend) implementation ignored direction.
    const double doubleUp=rydm::TransferCurve::SegmentValue(0.35,0.0,1.0,3.2,1);
    const double doubleDown=rydm::TransferCurve::SegmentValue(0.35,0.0,1.0,-3.2,1);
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

    // The curve is a compressor transfer, not a volume shaper or limiter:
    // below P2 it is unity; above P2 it attenuates without boosting and keeps
    // a finite maximum ratio of 32:1 rather than flattening to a ceiling.
    {
      const double limiterLookingCurve[rydm::TransferCurve::kParameterCount]={
        0.0,0.0,2.0/3.0,2.0/3.0,1.0,2.0/3.0,
        0.0,0.0,0.0,0.0,0.50,0.50,0.50,0.50
      };
      const double belowThreshold=rydm::TransferCurve::DbToGraph(-6.0);
      Require(std::abs(rydm::TransferCurve::EvaluateCompressor(
                belowThreshold,limiterLookingCurve)-belowThreshold)<1.0e-9,
              "compressor transfer leaves levels below threshold unchanged");
      const double limitedLookingOutput=rydm::TransferCurve::EvaluateCompressor(
        1.0,limiterLookingCurve);
      const double outputDb=rydm::TransferCurve::GraphToDb(limitedLookingOutput);
      Require(outputDb>0.0 && outputDb<18.0 &&
              std::abs(outputDb-0.5625)<1.0e-6,
              "flat user curve is bounded to finite 32:1 compression, not limiting");
      Require(rydm::TransferCurve::EvaluateCompressor(1.0,limiterLookingCurve)<1.0,
              "compressor curve reduces output without acting as a volume boost");

      rydm::DynamicTransferCurve fastAttack,slowAttack;
      for(int n=0;n<128;++n) {
        Require(std::abs(fastAttack.Process(1.5,48000.0,limiterLookingCurve,
                  0.1,100.0,true)-1.0)<1.0e-12,
                "incoming transient remains at unity while its attack phase is active");
        Require(std::abs(slowAttack.Process(1.5,48000.0,limiterLookingCurve,
                  40.0,100.0,true)-1.0)<1.0e-12,
                "slow compressor attack never fades the incoming transient");
      }
      double fastGain=1.0,slowGain=1.0;
      for(int n=0;n<96;++n) {
        fastGain=fastAttack.Process(0.8,48000.0,limiterLookingCurve,0.1,100.0,false);
        slowGain=slowAttack.Process(0.8,48000.0,limiterLookingCurve,40.0,100.0,false);
      }
      Require(fastGain<slowGain,
              "Attack controls how quickly compression engages after the transient");

      rydm::DynamicTransferCurve fastRelease,slowRelease;
      for(int n=0;n<128;++n) {
        fastRelease.Process(1.5,48000.0,limiterLookingCurve,1.0,5.0,true);
        slowRelease.Process(1.5,48000.0,limiterLookingCurve,1.0,500.0,true);
      }
      for(int n=0;n<2400;++n) {
        fastRelease.Process(0.5,48000.0,limiterLookingCurve,1.0,5.0,false);
        slowRelease.Process(0.5,48000.0,limiterLookingCurve,1.0,500.0,false);
      }
      Require(fastRelease.DetectorLevelDb()<slowRelease.DetectorLevelDb()-8.0,
              "Release controls how quickly the falling compressor envelope recovers");

      for(int n=0;n<5000;++n)
        fastGain=fastAttack.Process(1.5,48000.0,limiterLookingCurve,0.1,100.0,false);
      Require(fastGain<0.99,
              "compressor builds gain reduction on the decaying signal");
      Require(std::abs(fastAttack.Process(1.5,48000.0,limiterLookingCurve,
                0.1,100.0,true)-1.0)<1.0e-12,
              "a new transient clears previous-tail gain reduction before the hit");
      for(int n=0;n<96;++n)
        fastGain=fastAttack.Process(0.8,48000.0,limiterLookingCurve,0.1,100.0,false);
      const double quieterHitGain=fastAttack.Process(0.8,48000.0,
        limiterLookingCurve,0.1,100.0,true);
      Require(std::abs(quieterHitGain-1.0)<1.0e-12 &&
              std::abs(fastAttack.DetectorLevelDb()-20.0*std::log10(0.8))<1.0e-6,
              "a quieter new transient resets the previous louder hit's detector history");
      for(int n=0;n<4800;++n)
        fastGain=fastAttack.Process(0.4,48000.0,limiterLookingCurve,0.1,100.0,false);
      Require(fastGain>0.99,
              "a quieter below-threshold tail is not compressed by the previous hit");

      // Exercise the real per-band onset detector feeding the compressor's
      // one-way transient protection, rather than only injecting a test flag.
      rydm::BandDynamics onsetDetector;
      rydm::DynamicTransferCurve onsetCompressor;
      onsetDetector.Process(1.0,1.5,48000.0,0.0,0,0.0,1,0.0,1,
                            -36.0,0.12,25.0,0.0);
      const double onsetGain=onsetCompressor.Process(1.5,48000.0,
        limiterLookingCurve,1.0,100.0,onsetDetector.TransientActive());
      Require(onsetDetector.TransientActive() && std::abs(onsetGain-1.0)<1.0e-12,
              "the live band onset detector protects the first transient sample");
      double tailGain=1.0;
      for(int n=0;n<4800;++n) {
        onsetDetector.Process(0.8,0.8,48000.0,0.0,0,0.0,1,0.0,1,
                              -36.0,0.12,25.0,0.0);
        tailGain=onsetCompressor.Process(0.8,48000.0,limiterLookingCurve,
          1.0,100.0,onsetDetector.TransientActive());
      }
      Require(!onsetDetector.TransientActive() && tailGain<1.0,
              "the compressor follows its transfer curve only after the transient decays");
    }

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

    // Flat/Hold curve segments must not turn the compressor into a gate.
    // The compressor transfer is always finite-ratio above threshold and
    // unity below threshold, even when old projects contain legacy gate modes.
    double gated[rydm::TransferCurve::kParameterCount]={
      0.0,0.0,2.0/3.0,0.0,1.0,2.0/3.0,
      0.0,0.0,0.0,0.0,0.50,0.50,0.50,0.50,0.0,0.0,0.0,0.0
    };
    double holdGate[rydm::TransferCurve::kParameterCount]={
      0.0,0.0,2.0/3.0,2.0/3.0,1.0,2.0/3.0,
      0.0,0.0,0.0,0.0,0.50,0.50,0.50,0.50,2.0,0.0,0.0,0.0
    };
    rydm::DynamicTransferCurve belowThresholdProcessor, finiteRatioProcessor, holdProcessor;
    double belowThresholdGain=1.0, finiteRatioGain=1.0, holdGain=1.0;
    for(int n=0;n<24000;++n) {
      belowThresholdGain=belowThresholdProcessor.Process(0.20,48000.0,gated);
      finiteRatioGain=finiteRatioProcessor.Process(1.50,48000.0,gated);
      holdGain=holdProcessor.Process(1.50,48000.0,holdGate);
    }
    Require(belowThresholdGain>0.999,
            "compressor never changes gain below its threshold anchor");
    Require(finiteRatioGain>0.0 && finiteRatioGain<1.0 &&
            holdGain>0.0 && holdGain<1.0,
            "legacy flat/Hold curves cannot hard-gate or limit the compressor output");

    double raisedFirst[rydm::TransferCurve::kParameterCount]={
      0.0,0.25,2.0/3.0,2.0/3.0,1.0,2.0/3.0,
      0.0,0.0,0.0,0.0,0.50,0.50,0.50,0.50
    };
    rydm::DynamicTransferCurve justBelowFormerMarker,atFormerMarker;
    double justBelowGain=1.0,atMarkerGain=1.0;
    constexpr double minus18Db=0.12589254117941673;
    for(int n=0;n<24000;++n) {
      justBelowGain=justBelowFormerMarker.Process(minus18Db*0.9995,48000.0,raisedFirst);
      atMarkerGain=atFormerMarker.Process(minus18Db,48000.0,raisedFirst);
    }
    Require(std::abs(justBelowGain-atMarkerGain)<0.01,
            "compressor response remains continuous around quiet input levels");

  }
  {
    rydm::BandDynamics fastAttack, slowAttack;
    fastAttack.Process(1.0,1.0,48000.0,0.0,0,0.0,1,0.0,1,-36.0,0.1,25.0,0.0);
    slowAttack.Process(1.0,1.0,48000.0,0.0,0,0.0,1,0.0,1,-36.0,40.0,25.0,0.0);
    Require(fastAttack.FastEnvelope()>slowAttack.FastEnvelope()*10.0,
            "per-band Attack control changes detector rise time");

    rydm::BandDynamics fastRelease, slowRelease;
    for(int n=0;n<4800;++n) {
      fastRelease.Process(1.0,1.0,48000.0,0.0,0,0.0,1,0.0,1,-36.0,0.12,5.0,0.0);
      slowRelease.Process(1.0,1.0,48000.0,0.0,0,0.0,1,0.0,1,-36.0,0.12,500.0,0.0);
    }
    for(int n=0;n<2400;++n) {
      fastRelease.Process(0.0,0.0,48000.0,0.0,0,0.0,1,0.0,1,-36.0,0.12,5.0,0.0);
      slowRelease.Process(0.0,0.0,48000.0,0.0,0,0.0,1,0.0,1,-36.0,0.12,500.0,0.0);
    }
    Require(fastRelease.FastEnvelope()<slowRelease.FastEnvelope()*0.1,
            "per-band Release control changes detector recovery time");

    rydm::BandDynamics neutralSustain, boostedSustain;
    double neutralGain=1.0, boostedGain=1.0;
    for(int n=0;n<24000;++n) {
      neutralGain=neutralSustain.Process(1.0,1.0,48000.0,0.0,0,0.0,1,0.0,1,-60.0,0.12,25.0,0.0);
      boostedGain=boostedSustain.Process(1.0,1.0,48000.0,0.0,0,0.0,1,0.0,1,-60.0,0.12,25.0,6.0);
    }
    Require(std::abs(neutralGain-1.0)<1.0e-9 && boostedGain>1.8,
            "per-band Sustain control is unity at zero and boosts the sustained body when raised");
  }
  {
    // Saturation must preserve small-signal gain instead of adding a hidden
    // level boost when the drive is close to unity.
    RYDMChilliSaturator oversampler;
    const double input[2]={0.01,0.01};
    double output[2]={};
    for(int n=0;n<64;++n)
      oversampler.ProcessFrame(input,2,1.0001,true,output);
    Require(std::abs(output[0]-0.01)<1.0e-4 &&
            std::abs(output[1]-0.01)<1.0e-4,
            "near-zero saturation preserves small-signal level");

    RYDMChilliSaturator peakOversampler;
    const double peakInput[2]={1.0,1.0};
    for(int n=0;n<64;++n)
      peakOversampler.ProcessFrame(peakInput,2,10.0,true,output);
    Require(output[0]<0.35 && output[0]>0.25,
            "maximum saturation audibly rounds high-level peaks");

    RYDMChilliSaturator quietOversampler;
    const double quietInput[2]={0.12589254117941673,0.12589254117941673};
    for(int n=0;n<64;++n)
      quietOversampler.ProcessFrame(quietInput,2,10.0,true,output);
    Require(output[0]<quietInput[0]*0.97 && output[0]>quietInput[0]*0.90,
            "maximum saturation remains audible on quiet -18 dBFS material");
  }
  {
    // Saturation must not smear transients or introduce the high-frequency
    // attenuation caused by averaging linearly interpolated phases.
    for(const double frequency : {100.0, 1000.0, 8000.0, 16000.0, 20000.0}) {
      RYDMChilliSaturator saturator;
      double input[2]{}, output[2]{};
      double inEnergy=0.0,outEnergy=0.0;
      for(int n=0;n<48000;++n) {
        input[0]=input[1]=0.01*std::sin(2.0*3.141592653589793*frequency*n/48000.0);
        saturator.ProcessFrame(input,2,10.0,true,output);
        if(n>=12000) {
          inEnergy+=input[0]*input[0];
          outEnergy+=output[0]*output[0];
        }
      }
      const double ratio=std::sqrt(outEnergy/inEnergy);
      Require(ratio>0.999 && ratio<1.001,
              "low-level saturation does not low-pass or attenuate high-frequency material");
    }
    RYDMChilliSaturator transient;
    const double impulse[2]={0.5,0.5}, silence[2]={0.0,0.0};
    double shaped[2]{};
    transient.ProcessFrame(impulse,2,1.0,true,shaped);
    Require(std::abs(shaped[0]-0.5)<1.0e-6,
            "near-neutral saturation preserves the first transient sample without added delay");
    transient.ProcessFrame(silence,2,1.0,true,shaped);
    Require(std::abs(shaped[0])<1.0e-12,
            "saturation does not smear a transient into following samples");
  }
  {
    // Saturation + linked lookahead limiting must remain finite and respect
    // the 0 dBFS safety ceiling on both channels.
    RYDMChilliOversampler oversampler;
    RYDMLookaheadLimiter limiter;
    constexpr double ceiling=1.0;
    const double release=1.0-std::exp(-1.0/(0.080*48000.0));
    double in[2]={}, saturated[2]={}, out[2]={};
    for(int n=0;n<50000;++n) {
      in[0]=1.25*std::sin(2.0*3.141592653589793*110.0*n/48000.0);
      in[1]=0.95*std::sin(2.0*3.141592653589793*220.0*n/48000.0);
      oversampler.ProcessFrame(in,2,5.0,true,saturated);
      limiter.ProcessFrame(saturated,2,ceiling,release,out);
      Require(std::isfinite(out[0])&&std::isfinite(out[1]),
              "saturator and limiter output remain finite");
      Require(std::abs(out[0])<=ceiling+1.0e-9&&std::abs(out[1])<=ceiling+1.0e-9,
              "linked limiter respects the peak ceiling");
    }
  }
  {
    // The limiter must remain exactly transparent below its ceiling, expose
    // real gain reduction when required, and recover instead of latching down.
    RYDMLookaheadLimiter limiter;
    const double release=1.0-std::exp(-1.0/(0.080*48000.0));
    double input[2]={0.5,0.5}, output[2]{};
    for(int n=0;n<128;++n)
      limiter.ProcessFrame(input,2,1.0,release,output);
    Require(std::abs(limiter.Gain()-1.0)<1.0e-12,
            "limiter adds no gain reduction to material below 0 dBFS");
    input[0]=input[1]=2.0;
    limiter.ProcessFrame(input,2,1.0,release,output);
    Require(limiter.Gain()<=0.5000001,
            "lookahead limiter reports gain reduction for over-ceiling peaks");
    input[0]=input[1]=0.25;
    for(int n=0;n<24000;++n)
      limiter.ProcessFrame(input,2,1.0,release,output);
    Require(limiter.Gain()>0.999,
            "limiter recovers to unity after the over-ceiling transient");
  }
  std::cout<<"RYDM DSP regression tests passed.\n";
  return 0;
}
