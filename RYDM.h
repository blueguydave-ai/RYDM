#pragma once
#include "IPlug_include_in_plug_hdr.h"
#include "RYDMDSP.h"

enum EParams
{
  kMode = 0, // 0 Individual Track, 1 Full Track
  kSauce, kSauceShape, kBounce, kBounceShape, kTail, kTailShape, kFrequency,
  kSaturation,
  kLowSauce, kLowSauceShape, kLowBounce, kLowBounceShape, kLowTail, kLowTailShape,
  kMidSauce, kMidSauceShape, kMidBounce, kMidBounceShape, kMidTail, kMidTailShape,
  kHighSauce, kHighSauceShape, kHighBounce, kHighBounceShape, kHighTail, kHighTailShape,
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
  void OnParamChange(int paramIdx) override;
private:
  double mSmooth[kNumParams] {};
  RYDMThreeBandSplitter mBandSplit[2];
  rydm::BandDynamics mBandDynamics[3];
  RYDMChilliOversampler mOversampler;
  RYDMLookaheadLimiter mLimiter;
};
