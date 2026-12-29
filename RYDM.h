#pragma once
#include "IPlug_include_in_plug_hdr.h"
#include "RYDMDSP.h"

enum EParams
{
  kSauce = 0,
  kSauceShape,
  kBounce,
  kBounceShape,
  kTailShape,
  kSaturation,
  kFrequency,
  kNumParams
};

using namespace iplug;
using namespace igraphics;

class RYDM final : public Plugin
{
public:
  RYDM(const InstanceInfo& info);
#if IPLUG_DSP
  void ProcessBlock(sample** inputs, sample** outputs, int nFrames) override;
#endif

private:
  // Linked transient detector and per-note release state.
  double mFastEnv = 0.0;
  double mSlowEnv = 0.0;
  double mPeakSinceTransient = 0.0;
  double mTailAgeSamples = 0.0;
  double mTailGain = 1.0;
  double mAttackWeight = 0.0;
  double mSamplesSinceTransient = 1.0e9;
  bool mTailActive = false;
  bool mTransientArmed = true;

  // Smoothed parameter values in EParams order.
  double mSmooth[kNumParams] {0.0, 1.0, 0.0, 1.0, 0.0, 0.0, 3.0};
  RYDMThreeBandSplitter mBandSplit[2];
  RYDMChilliOversampler mOversampler;
  RYDMLookaheadLimiter mLimiter;
};
