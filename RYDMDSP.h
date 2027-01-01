#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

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
                 double thresholdDb = -36.0, double attackMs = 0.12, double releaseMs = 25.0, double sustainDb = 0.0)
  {
    const double sr = std::max(8000.0, sampleRate);
    if (sr != mSampleRate) {
      mSampleRate = sr;
      mFastAttack = OnePole(0.00012, sr);
      mFastRelease = OnePole(0.025, sr);
      mSlowAttack = OnePole(0.008, sr);
      mSlowRelease = OnePole(0.120, sr);
      mTailSlew = OnePole(0.008, sr);
      mTailMaskSlew = OnePole(0.0030, sr);
      mSustainSlew = OnePole(0.0050, sr);
      mEnvelopeAttackMs = mEnvelopeReleaseMs = -1.0;
      mThresholdWeightAttack = OnePole(0.0015, sr);
      mThresholdWeightRelease = OnePole(0.100, sr);
      static constexpr double attackTimes[3]={0.00010,0.00035,0.00150};
      static constexpr double releaseTimes[3]={0.025,0.055,0.140};
      for(int i=0;i<3;++i) {
        mSauceAttack[i]=OnePole(attackTimes[i],sr);
        mSauceRelease[i]=OnePole(releaseTimes[i],sr);
      }
    }
    attackMs=Clamp(attackMs,0.1,100.0);
    releaseMs=Clamp(releaseMs,5.0,2000.0);
    if(std::abs(attackMs-mEnvelopeAttackMs)>0.001) { mEnvelopeAttackMs=attackMs; mFastAttack=OnePole(attackMs*0.001,sr); }
    if(std::abs(releaseMs-mEnvelopeReleaseMs)>0.01) { mEnvelopeReleaseMs=releaseMs; mFastRelease=OnePole(releaseMs*0.001,sr); }
    // Keep the per-band Attack control on the fast envelope, while the
    // independent onset probe below sees the current sample immediately.
    // This preserves adjustable detector rise time without delaying a fresh hit.
    const double fastCoeff = linkedMagnitude > mFastEnv ? mFastAttack : mFastRelease;
    mFastEnv += fastCoeff * (linkedMagnitude - mFastEnv);
    const double slowCoeff = linkedMagnitude > mSlowEnv ? mSlowAttack : mSlowRelease;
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

    // Use the current sample for onset recognition, not for the adjustable
    // display/threshold envelope. A fresh peak therefore arms Sauce on its
    // actual first sample even when the selected Attack is deliberately slow.
    const double onsetFast = std::max(mFastEnv, linkedMagnitude);
    const double relativeRise = (onsetFast - mSlowEnv) / std::max(mSlowEnv, 1.0e-7);
    const double transientMask = Clamp((relativeRise - 0.44) / 0.90, 0.0, 1.0);
    const bool transientOn = transientMask > 0.22 && mFastEnv > 1.0e-5;
    const bool newTransient = transientOn && mArmed && mSamplesSinceTransient >= 0.002 * sr;
    mLastTransient = newTransient; if(newTransient) ++mTransientCount; mLastTransientMask = transientMask;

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
      // A confirmed onset is already present in the current sample. Start its
      // Sauce response at the detected mask immediately; do not ramp it in
      // behind the audio and create a softened/swelling first hit.
      mAttackWeight = std::max(mAttackWeight, transientMask);
      const double eventLevelDb=20.0*std::log10(std::max({mFastEnv,linkedMagnitude,1.0e-9}));
      mEventThresholdWeight = ThresholdWeightDb(eventLevelDb,thresholdDb);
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
    const double sauceAttackCoeff = transientMask > mAttackWeight ? mSauceAttack[shape] : mSauceRelease[shape];
    mAttackWeight += sauceAttackCoeff * (transientMask - mAttackWeight);

    // Avoid an expensive dB conversion on the common neutral-Sauce path.
    const double attackGain = std::abs(sauceDb) < 1.0e-9
      ? 1.0 : std::pow(10.0, sauceDb / 20.0);
    const double transientGain = 1.0 + mAttackWeight * (attackGain - 1.0);
    // Sustain shapes the body after the leading transient; its transition is
    // smoothed so changing the ADSR stage does not create a gain discontinuity.
    const double sustainTarget=(mFastEnv>1.0e-5)?(1.0-transientMask):0.0;
    mSustainWeight+=mSustainSlew*(sustainTarget-mSustainWeight);
    const double sustainLinear=std::pow(10.0,Clamp(sustainDb,-24.0,12.0)/20.0);
    const double sustainGain=1.0+mSustainWeight*(sustainLinear-1.0);
    mLastSustainGain=sustainGain;
    mLastSustainWeight=mSustainWeight;
    // A newly detected hit must not inherit attenuation from the previous
    // note's release. The detector mask rises with the transient envelope, so
    // it protects the new onset continuously while the old tail mask slews
    // back to zero; this avoids a hard gain reset and the resulting click.
    const double effectiveTailMask=mTailMask*(1.0-transientMask);
    const double releaseGain = (effectiveTailMask < 1.0e-7 || std::abs(mTailGain - 1.0) < 1.0e-7)
      ? 1.0 : 1.0 + effectiveTailMask * (mTailGain - 1.0);
    mLastTransientGain = transientGain; mLastReleaseGain = releaseGain;

    // mAttackWeight already applies the selected Sauce attack/release contour.
    // A second 3 ms gain smoother was blunting every transient, especially
    // retriggers during an active Bounce tail. Apply this shaped gain directly;
    // the detector contour and independently slewed tail mask provide
    // continuity without adding another attack stage.
    return input*transientGain*releaseGain*sustainGain;
  }

  double FastEnvelope() const { return mFastEnv; }
  double SlowEnvelope() const { return mSlowEnv; }
  double DetectedPeak() const { return mPeak; }
  double TransientMask() const { return mLastTransientMask; }
  double ThresholdWeight() const { return mEventThresholdWeight; }
  double SauceGain() const { return mLastTransientGain; }
  double TailGain() const { return mLastReleaseGain; }
  double TailMask() const { return mTailMask; }
  double SustainGain() const { return mLastSustainGain; }
  double SustainWeight() const { return mLastSustainWeight; }
  double TailAgeSamples() const { return mTailAge; }
  bool TailActive() const { return mTailActive; }
  uint64_t TransientCount() const { return mTransientCount; }
  bool TransientActive() const { return mLastTransientMask > 0.22; }

  void Reset()
  {
    mFastEnv = mSlowEnv = mPeak = mTailAge = mAttackWeight = mSustainWeight = 0.0;
    mLastSustainGain=1.0; mLastSustainWeight=0.0;
    mLastTransientMask=0.0; mLastTransientGain=mLastReleaseGain=1.0; mLastTransient=false; mTransientCount=0;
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
  double mTailSlew = 0.0, mTailMaskSlew = 0.0, mSustainSlew=0.0, mTailMask = 0.0;
  double mEnvelopeAttackMs=-1.0,mEnvelopeReleaseMs=-1.0,mSustainWeight=0.0;
  double mLastSustainGain=1.0,mLastSustainWeight=0.0;
  double mThresholdWeight = 0.0, mEventThresholdWeight = 0.0;
  double mThresholdWeightAttack = 0.0, mThresholdWeightRelease = 0.0;
  std::array<double,3> mSauceAttack{}, mSauceRelease{};
  bool mTailActive = false, mArmed = true, mLastTransient=false;
  double mLastTransientMask=0.0, mLastTransientGain=1.0, mLastReleaseGain=1.0;
  uint64_t mTransientCount=0;
};

// Editable compressor input/output transfer. Its companded amplitude axes
// span exact silence (-infinity dB) through +9 dB. P2 is the threshold anchor;
// the effective transfer is unity below it and finite-ratio compression above.
// Two additional anchors and four segment bends are supported.
class TransferCurve
{
public:
  static constexpr int kParameterCount = 18;

  // Host/UI order is P1-P3, four bends, P4-P5, four segment types.
  // DSP order is P1-P5, four bends, four segment types. Keep this mapping
  // centralized so editable points can never be mistaken for bend controls.
  static void PackControlValues(const double* controls, double* dsp)
  {
    for(int i=0;i<6;++i) dsp[i]=controls[i];
    for(int i=0;i<4;++i) dsp[6+i]=controls[10+i];
    for(int i=0;i<4;++i) dsp[10+i]=controls[6+i];
    for(int i=0;i<4;++i) dsp[14+i]=controls[14+i];
  }
  // The graph coordinate is a companded amplitude axis: p=0 is exact silence
  // (-infinity dB), p=2/3 is unity (0 dB), and p=1 is +18 dB. The wider
  // headroom keeps the unity anchor position while expanding editable range.
  static constexpr double kMaxDb = 18.0;
  static constexpr double kMaxGain = 7.943282347242816;
  static constexpr double kGraphGamma = 5.110986228540816;

  static double DbToGraph(double db)
  {
    if(!std::isfinite(db)) return db>0.0?1.0:0.0;
    const double gain=std::pow(10.0,db/20.0);
    const double ratio=Clamp(gain/kMaxGain,0.0,1.0);
    return std::pow(ratio,1.0/kGraphGamma);
  }

  static double GraphToDb(double position)
  {
    const double p=Clamp(position,0.0,1.0);
    if(p<=0.0) return -std::numeric_limits<double>::infinity();
    return 20.0*std::log10(kMaxGain*std::pow(p,kGraphGamma));
  }

  static void GetPoints(const double* p,double* x,double* y,int& count,int* slots=nullptr)
  {
    count=0;
    for(int slot=0;slot<5;++slot) {
      const double px=Clamp(p[slot*2],0.0,1.0);
      const double py=Clamp(p[slot*2+1],0.0,1.0);
      if(slot<3 || px>1.0e-4) {
        int at=count++;
        while(at>0 && x[at-1]>px) {
          x[at]=x[at-1]; y[at]=y[at-1];
          if(slots) slots[at]=slots[at-1];
          --at;
        }
        x[at]=px; y[at]=py;
        if(slots) slots[at]=slot;
      }
    }
    for(int i=1;i<count;++i)
      x[i]=Clamp(x[i],x[i-1]+0.001,1.0-(count-1-i)*0.001);
  }

  static double BendFromNormalized(double value)
  {
    return Clamp(value*8.0-4.0,-4.0,4.0);
  }

  static double SegmentValue(double u,double y0,double y1,double bend,int curveType=0)
  {
    u=Clamp(u,0.0,1.0);
    bend=Clamp(bend,-4.0,4.0);
    if(u<=0.0) return Clamp(y0,0.0,1.0);
    if(u>=1.0) return Clamp(y1,0.0,1.0);

    double shaped=u;
    switch(curveType) {
      case 1: { // Double Curve: an S transition whose midpoint moves with handle tension.
        // The pivot is deliberately directional: moving the handle up or down
        // changes where the transition accelerates, rather than being ignored.
        const double pivot=Clamp(0.5+0.40*bend,0.10,0.90);
        if(u<=pivot) {
          const double t=u/pivot;
          shaped=0.5*(t*t*(3.0-2.0*t));
        } else {
          const double t=(u-pivot)/(1.0-pivot);
          shaped=0.5+0.5*(t*t*(3.0-2.0*t));
        }
        break;
      }
      case 2: // Hold: retain the first value until the next anchor.
        shaped=0.0;
        break;
      case 3: { // Stairs: discrete steps; handle controls the step count.
        const int steps=2+static_cast<int>(std::round(std::abs(bend)*10.0));
        shaped=std::floor(u*steps)/static_cast<double>(steps);
        break;
      }
      case 4: { // Smooth Stairs: short smooth transitions followed by holds.
        const int steps=2+static_cast<int>(std::round(std::abs(bend)*10.0));
        const double phase=u*steps;
        const int step=std::min(steps-1,static_cast<int>(std::floor(phase)));
        const double fraction=phase-step;
        const double transition=0.20;
        const double t=Clamp(fraction/transition,0.0,1.0);
        const double eased=t*t*(3.0-2.0*t);
        shaped=(step+eased)/static_cast<double>(steps);
        break;
      }
      default: { // Single Curve: bounded vertical bow, never overshoots either anchor.
        const double linear=y0+(y1-y0)*u;
        // Flat anchor pairs must remain shapeable. The previous bow was
        // multiplied by abs(y1-y0), making a horizontal segment impossible
        // to curve. Compressor evaluation clamps this independent bow to
        // the valid threshold and finite-ratio envelope.
        const double bow=bend*0.055*4.0*u*(1.0-u);
        return Clamp(linear+bow,0.0,1.0);
      }
    }
    return Clamp(y0+(y1-y0)*shaped,0.0,1.0);
  }

  static double Evaluate(double input,const double* p)
  {
    double x[5]{},y[5]{}; int count=0;
    GetPoints(p,x,y,count);
    if(count<2) return Clamp(input,0.0,1.0);
    const double value=Clamp(input,0.0,1.0);
    int segment=0;
    while(segment<count-2 && value>x[segment+1]) ++segment;
    const double span=std::max(1.0e-9,x[segment+1]-x[segment]);
    const double u=Clamp((value-x[segment])/span,0.0,1.0);
    const int slot=std::min(segment,3);
    const double bend=BendFromNormalized(p[10+slot]);
    const int curveType=static_cast<int>(std::round(Clamp(p[14+slot],0.0,4.0)));
    return SegmentValue(u,y[segment],y[segment+1],bend,curveType);
  }

  // Compressor-only transfer: below P2 (the threshold anchor), output is
  // unity. Above it, the editable curve controls gain reduction, but output
  // can never exceed input and the maximum ratio is finite (32:1), never a
  // horizontal limiter ceiling.
  static double ConstrainCompressorOutput(double input,double output,const double* p)
  {
    const double inputPos=Clamp(input,0.0,1.0);
    const double inputDb=GraphToDb(inputPos);
    const double thresholdPosition=Clamp(p[2],0.0,1.0);
    const double thresholdDb=thresholdPosition<=1.0e-9?-144.0:GraphToDb(thresholdPosition);
    if(!std::isfinite(inputDb) || inputDb<=thresholdDb)
      return inputPos;
    const double rawOutputDb=GraphToDb(Clamp(output,0.0,1.0));
    const double minimumOutputDb=thresholdDb+(inputDb-thresholdDb)/32.0;
    return DbToGraph(Clamp(rawOutputDb,minimumOutputDb,inputDb));
  }

  static double EvaluateCompressor(double input,const double* p)
  {
    return ConstrainCompressorOutput(input,Evaluate(input,p),p);
  }

  static bool IsIdentity(const double* p)
  {
    static constexpr double identity[kParameterCount]={
      0.0,0.0,2.0/3.0,2.0/3.0,1.0,1.0,
      0.0,0.0,0.0,0.0,
      0.50,0.50,0.50,0.50,
      0.0,0.0,0.0,0.0
    };
    for(int i=0;i<kParameterCount;++i)
      if(std::abs(p[i]-identity[i])>1.0e-9) return false;
    return true;
  }

  static bool IsFloorSegment(double input,const double* p)
  {
    double x[5]{},y[5]{}; int count=0;
    GetPoints(p,x,y,count);
    const double value=Clamp(input,0.0,1.0);
    for(int i=0;i<count-1;++i) {
      const int curveType=static_cast<int>(std::round(Clamp(p[14+std::min(i,3)],0.0,4.0)));
      if(value>=x[i] && value<=x[i+1] && y[i]<=1.0e-4 &&
         (y[i+1]<=1.0e-4 || curveType==2 || curveType==3))
        return true;
    }
    return false;
  }
};

// Stereo-linked, transient-first compressor. Its peak detector captures rises
// instantly and decays only; the transfer curve shapes gain reduction on the
// falling envelope. The editor renders this same effective compressor curve.
class DynamicTransferCurve
{
public:
  double Process(double linkedMagnitude,double sampleRate,const double* curve,
                 double attackMs=6.0,double releaseMs=60.0,bool transientPhase=false)
  {
    const double sr=std::max(8000.0,std::isfinite(sampleRate)?sampleRate:48000.0);
    if(sr!=mSampleRate) {
      mSampleRate=sr;
      // The sidechain captures rising peaks immediately and decays only on
      // the way down. Gain reduction is separately timed by the user Attack.
      mDetectorRelease=OnePole(0.100,sr);
      mGainAttack=OnePole(0.0060,sr);
      mGainRelease=OnePole(0.0005,sr);
      mGateClose=OnePole(0.0400,sr);
      mGateOpen=OnePole(0.0010,sr);
      mAttackMs=mReleaseMs=-1.0; // Rebuild user-time coefficients at the new sample rate.
    }

    const double magnitude=std::isfinite(linkedMagnitude)
      ? std::max(0.0,linkedMagnitude) : 0.0;
    // Instantaneous peak capture on the way up; exponential decay on the
    // way down. A newly detected transient starts a fresh detector history,
    // so a previous louder hit cannot keep the next hit over-compressed.
    if(transientPhase && !mWasTransientPhase) mPeakEnvelope=magnitude;
    else if(magnitude>mPeakEnvelope) mPeakEnvelope=magnitude;
    else mPeakEnvelope+=mDetectorRelease*(magnitude-mPeakEnvelope);
    mWasTransientPhase=transientPhase;

    attackMs=Clamp(attackMs,0.1,100.0);
    releaseMs=Clamp(releaseMs,5.0,2000.0);
    if(std::abs(attackMs-mAttackMs)>0.001) {
      mAttackMs=attackMs;
      mGainAttack=OnePole(attackMs*0.001,sr);
    }
    if(std::abs(releaseMs-mReleaseMs)>0.01) {
      mReleaseMs=releaseMs;
      // Release shapes the one-way detector decay; a short gain smoother
      // follows that moving target without adding a second long release.
      mDetectorRelease=OnePole(releaseMs*0.001,sr);
      mGainRelease=OnePole(0.0005,sr);
    }
    const double levelDb=20.0*std::log10(std::max(mPeakEnvelope,1.0e-12));
    const double inputX=TransferCurve::DbToGraph(levelDb);
    const double outputY=TransferCurve::EvaluateCompressor(inputX,curve);
    const double outputDb=TransferCurve::GraphToDb(outputY);

    // Zero amplitude is represented by the bottom edge (-infinity dB).
    // A flat zero-output segment is therefore a true gate over the selected
    // level range, not a -18 dB floor with an audible below-range bypass.
    const bool activeSignal=mPeakEnvelope>1.0e-12;
    const bool gateActive=activeSignal && outputY<=1.0e-6 &&
      TransferCurve::IsFloorSegment(inputX,curve);
    const double requestedGainDb=!activeSignal ? 0.0 :
      (gateActive ? -144.0 : Clamp(outputDb-levelDb,-144.0,36.0));
    mLastInputX=inputX; mLastOutputY=outputY; mLastRequestedGainDb=requestedGainDb;

    // The transient phase is deliberately one-way: unity gain while the hit
    // arrives, then the transfer curve controls compression on its decay.
    // A new hit also clears gain reduction left by the preceding tail.
    if(transientPhase) {
      mGainDb=0.0;
      mGateActive=false;
      mGateRecovering=false;
    } else {
    // Attack controls how quickly compression engages after the transient;
    // Release controls recovery back to unity. Neither changes input level.
    double gainCoeff=requestedGainDb<mGainDb ? mGainAttack : mGainRelease;
    if(gateActive) {
      // Remember the gate transition until the gain has actually recovered.
      // Applying the fast-open coefficient for only one sample leaves the
      // processor stuck recovering at the much slower compressor release rate.
      mGateRecovering=true;
      if(requestedGainDb<mGainDb) gainCoeff=mGateClose;
    } else if(mGateRecovering && requestedGainDb>mGainDb) {
      gainCoeff=mGateOpen;
    }
    mGateActive=gateActive;
    mGainDb+=gainCoeff*(requestedGainDb-mGainDb);
    if(!std::isfinite(mGainDb)) mGainDb=0.0;
    if(!gateActive && mGainDb>-0.01) mGateRecovering=false;
    }
    if(mGateActive && mGainDb<=-120.0) return 0.0;
    return Clamp(std::pow(10.0,mGainDb/20.0),0.0,1.0);
  }

  double DetectorLevelDb() const { return 20.0*std::log10(std::max(mPeakEnvelope,1.0e-12)); }
  double CurveInputPosition() const { return mLastInputX; }
  double CurveOutputPosition() const { return mLastOutputY; }
  double RequestedGainDb() const { return mLastRequestedGainDb; }
  double AppliedGainDb() const { return mGainDb; }
  bool GateActive() const { return mGateActive; }
  void Reset() { mPeakEnvelope=0.0; mGainDb=0.0; mGateActive=false; mGateRecovering=false; mWasTransientPhase=false; mLastInputX=0.0; mLastOutputY=0.0; mLastRequestedGainDb=0.0; }

private:
  double mSampleRate=0.0,mPeakEnvelope=0.0,mGainDb=0.0;
  double mDetectorRelease=0.0,mAttackMs=-1.0,mReleaseMs=-1.0;
  double mGainAttack=0.0,mGainRelease=0.0,mGateClose=0.0,mGateOpen=0.0;
  bool mGateActive=false,mGateRecovering=false,mWasTransientPhase=false;
  double mLastInputX=0.0,mLastOutputY=0.0,mLastRequestedGainDb=0.0;
};

// Linkwitz-Riley 4th-order complementary crossovers. The low/high outputs
// of each split are phase-aligned and sum to an all-pass response, keeping
// the overall magnitude flat while sharply isolating the three bands.
class ThreeBandSplitter
{
  struct Biquad
  {
    double b0=1.0,b1=0.0,b2=0.0,a1=0.0,a2=0.0;
    double x1=0.0,x2=0.0,y1=0.0,y2=0.0;
    void Set(double nb0,double nb1,double nb2,double na1,double na2)
    { b0=nb0;b1=nb1;b2=nb2;a1=na1;a2=na2; }
    double Process(double x)
    {
      const double y=b0*x+b1*x1+b2*x2-a1*y1-a2*y2;
      x2=x1;x1=x;y2=y1;y1=y;
      return std::isfinite(y)?y:0.0;
    }
    void Reset() { x1=x2=y1=y2=0.0; }
  };

  struct BiquadPair
  {
    Biquad first,second;
    void Set(double sr,double fc,bool highpass)
    {
      const double w=2.0*3.14159265358979323846*fc/sr;
      const double cosine=std::cos(w),sine=std::sin(w);
      const double alpha=sine/(2.0*0.7071067811865476);
      const double a0=1.0+alpha;
      double b0,b1,b2;
      if(highpass) {
        b0=(1.0+cosine)*0.5/a0;
        b1=-(1.0+cosine)/a0;
        b2=b0;
      } else {
        b0=(1.0-cosine)*0.5/a0;
        b1=(1.0-cosine)/a0;
        b2=b0;
      }
      const double a1=-2.0*cosine/a0;
      const double a2=(1.0-alpha)/a0;
      first.Set(b0,b1,b2,a1,a2);
      second.Set(b0,b1,b2,a1,a2);
    }
    double Process(double x) { return second.Process(first.Process(x)); }
    void Reset() { first.Reset();second.Reset(); }
  };

public:
  void SetCutoffs(double sampleRate,double lowMidHz,double midHighHz)
  {
    const double sr=std::max(8000.0,std::isfinite(sampleRate)?sampleRate:48000.0);
    const double lowHz=Clamp(lowMidHz,25.0,sr*0.20);
    const double highHz=Clamp(midHighHz,lowHz*1.35,sr*0.45);
    if(sr==mSampleRate && std::abs(lowHz-mLowMidHz)<0.05 &&
       std::abs(highHz-mMidHighHz)<0.05) return;
    mSampleRate=sr;mLowMidHz=lowHz;mMidHighHz=highHz;
    mLowPass.Set(sr,lowHz,false);
    mLowReject.Set(sr,lowHz,true);
    mMidPass.Set(sr,highHz,false);
    mHighPass.Set(sr,highHz,true);
  }

  void Process(double input,double sampleRate,double& low,double& mid,double& high)
  {
    if(mSampleRate<=0.0 || sampleRate!=mSampleRate)
      SetCutoffs(sampleRate,mLowMidHz,mMidHighHz);
    Process(input,low,mid,high);
  }

  void Process(double input,double& low,double& mid,double& high)
  {
    low=mLowPass.Process(input);
    const double aboveLow=mLowReject.Process(input);
    mid=mMidPass.Process(aboveLow);
    high=mHighPass.Process(aboveLow);
  }

  void Reset()
  {
    mLowPass.Reset();mLowReject.Reset();mMidPass.Reset();mHighPass.Reset();
  }

private:
  BiquadPair mLowPass,mLowReject,mMidPass,mHighPass;
  double mSampleRate=0.0,mLowMidHz=250.0,mMidHighHz=4000.0;
};
} // namespace rydm

using RYDMTailCurve = rydm::TailCurve;
using RYDMThreeBandSplitter = rydm::ThreeBandSplitter;

// Memoryless soft saturation. The previous "oversampler" linearly interpolated
// four phases and averaged them, which acted as a low-pass blend (up to 12 dB
// loss at Nyquist) and softened transients. Keep this stage sample-aligned and
// leave transient shape to the user's Sauce/Bounce/curve controls.
class RYDMChilliSaturator
{
public:
  static constexpr int kLatencySamples = 0;
  void ProcessFrame(const double* wetIn, int channels,
                    double drive, bool enabled, double* wetOut)
  {
    const double amount=enabled?rydm::Clamp((drive-1.0)/9.0,0.0,1.0):0.0;
    for(int c=0;c<channels;++c) {
      const double x=std::isfinite(wetIn[c])?wetIn[c]:0.0;
      wetOut[c]=amount>0.0
        ? x/std::sqrt(1.0+8.0*amount*x*x)
        : x;
    }
  }
};

// Source compatibility for any downstream test or integration using the old
// internal type name. This stage no longer performs sample-rate conversion.
using RYDMChilliOversampler = RYDMChilliSaturator;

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
  double Gain() const { return mGain; }
private:
  std::array<std::array<double,kWindow>,2> mBuffer{};
  int mWrite=0;
  double mGain=1.0;
};
