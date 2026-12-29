#pragma once
#include "IPlug_include_in_plug_hdr.h"
#include "RYDMDSP.h"

enum EParams
{
  kBounce = 0,
  kSauce,
  kFrequency,
  kMix,
  kVolume,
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
  // Per-channel envelope state used to separate attack, body and decay.
  double mFastEnv[2] {0.0, 0.0};
  double mSlowEnv[2] {0.0, 0.0};
  double mPeakSinceTransient[2] {0.0, 0.0};
  double mTailAgeSamples[2] {0.0, 0.0};
  bool mTailActive[2] {false, false};
  bool mWasTransient = false;
  double mTailEnv[2] {0.0, 0.0};
  double mTailGain[2] {1.0, 1.0};

  // Parameter smoothing state, in EParams order.
  double mSmooth[kNumParams] {0.0, 0.0, 3.0, 100.0, 0.0};
  RYDMThreeBandSplitter mBandSplit[2];
  RYDMChilliOversampler mOversampler;
  RYDMLookaheadLimiter mLimiter;
};
