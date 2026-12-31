#pragma once
#include "IPlug_include_in_plug_hdr.h"
#include "RYDMDSP.h"
#include "RYDMReactor.h"
#include <array>
#include <atomic>
#include <vector>

enum EParams
{
  kMode = 0,
  kSauce, kSauceShape, kBounce, kBounceShape, kTail, kTailShape, kFrequency,
  kSaturation,
  kLowSauce, kLowSauceShape, kLowBounce, kLowBounceShape, kLowTail, kLowTailShape,
  kMidSauce, kMidSauceShape, kMidBounce, kMidBounceShape, kMidTail, kMidTailShape,
  kHighSauce, kHighSauceShape, kHighBounce, kHighBounceShape, kHighTail, kHighTailShape,
  // Appended to preserve existing parameter IDs and saved automation.
  kThreshold, kLowThreshold, kMidThreshold, kHighThreshold,
  kTension, kLowTension, kMidTension, kHighTension,
  kNumParams
};

using namespace iplug;
using namespace igraphics;

class RYDM final : public Plugin
{
public:
  RYDM(const InstanceInfo& info);
  void OnIdle() override;
  void OnReset() override;
#if IPLUG_DSP
  void ProcessBlock(sample** inputs, sample** outputs, int nFrames) override;
#endif
private:
  double mSmooth[kNumParams] {};
  RYDMThreeBandSplitter mBandSplit[2];
  rydm::BandDynamics mBandDynamics[3];
  rydm::DynamicTension mBandTension[3];
  rydm::DynamicTension mGlobalTension;
  rydm::DynamicTension mIndividualTension;
  RYDMChilliOversampler mOversampler;
  RYDMLookaheadLimiter mLimiter;

  std::array<std::atomic<float>, RYDMReactor::kSamples> mInputWave {};
  std::array<std::atomic<float>, RYDMReactor::kSamples> mOutputWave {};
  std::atomic<unsigned> mWaveWrite {0};
  unsigned mWaveDecimator = 0;
  RYDMReactor* mReactorControl = nullptr;
  std::vector<IControl*> mIndividualControls;
  std::vector<IControl*> mFullTrackControls;
  int mLastUIMode = -1;
};
