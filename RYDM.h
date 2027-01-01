#pragma once
#include "IPlug_include_in_plug_hdr.h"
#include "RYDMDSP.h"
#include "RYDMReactor.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <chrono>
#include <functional>
#include <string>
#include <vector>

struct RYDMDiagnostics
{
  std::atomic<float> cpuPercent {0.0f};
  std::atomic<float> cpuPeakPercent {0.0f};
  std::atomic<unsigned> cpuPeakBlockFrames {0};
  std::atomic<float> cpuPeakSampleRate {0.0f};
  std::atomic<float> privateMB {0.0f};
  std::atomic<float> workingSetMB {0.0f};
  std::atomic<float> sampleRate {0.0f};
  std::atomic<float> inputPeakDb {-96.0f};
  std::atomic<float> outputPeakDb {-96.0f};
  std::atomic<unsigned> blockFrames {0};
  std::atomic<unsigned> inputChannels {0};
  std::atomic<unsigned> outputChannels {0};
  std::atomic<unsigned> mode {0};
  std::atomic<uint64_t> audioBlocks {0};
  std::atomic<uint64_t> nonFiniteSamples {0};
  std::atomic<uint64_t> overCeilingSamples {0};
  std::atomic<float> bandInputPeak[3] {}, bandOutputPeak[3] {};
  std::atomic<float> bandPostEnvelopePeak[3] {};
  std::atomic<float> bandEnvelopeGain[3] {1.f,1.f,1.f};
  std::atomic<float> bandCurveGain[3] {1.f,1.f,1.f};
  std::atomic<float> bandCombinedGain[3] {1.f,1.f,1.f};
  std::atomic<float> bandFastEnv[3] {}, bandSlowEnv[3] {}, bandDetectedPeak[3] {};
  std::atomic<float> bandTransientMask[3] {}, bandThresholdWeight[3] {};
  std::atomic<float> bandSauceGain[3] {1.f,1.f,1.f}, bandReleaseGain[3] {1.f,1.f,1.f};
  std::atomic<float> bandSustainGain[3] {1.f,1.f,1.f}, bandSustainWeight[3] {};
  std::atomic<float> bandTailMask[3] {}, bandTailAgeMs[3] {};
  std::atomic<float> bandCurveDetectorDb[3] {-96.f,-96.f,-96.f};
  std::atomic<float> bandCurveInputDb[3] {-96.f,-96.f,-96.f}, bandCurveOutputDb[3] {-96.f,-96.f,-96.f};
  std::atomic<float> bandCurveRequestedGainDb[3] {}, bandCurveAppliedGainDb[3] {};
  std::atomic<uint64_t> bandTransientCount[3] {};
  std::atomic<unsigned> bandTailActive[3] {}, bandGateActive[3] {};
  std::atomic<float> individualDetectorDb {-96.f}, individualCurveInputDb {-96.f}, individualCurveOutputDb {-96.f};
  std::atomic<float> individualRequestedGainDb {}, individualAppliedGainDb {};
  std::atomic<float> masterDetectorDb {-96.f}, masterCurveInputDb {-96.f}, masterCurveOutputDb {-96.f};
  std::atomic<float> masterRequestedGainDb {}, masterAppliedGainDb {};
  std::atomic<float> lowMidCrossoverHz {250.f}, midHighCrossoverHz {4000.f}, saturationPercent {};
  std::atomic<float> sauceSettingDb {}, bounceSetting {}, tailSetting {};
  std::atomic<float> stageUsPerSample[4] {}, stageRealtimePercent[4] {};
  std::atomic<float> saturationInputPeakDb {-96.f}, saturationOutputPeakDb {-96.f};
  std::atomic<float> preLimiterPeakDb {-96.f}, postLimiterPeakDb {-96.f};
  std::atomic<float> limiterMinGain {1.f}, limiterGainReductionDb {};
  std::atomic<float> blockPeakDeltaDb {}, callbackDurationUs {}, callbackPeakDurationUs {};
  std::atomic<uint64_t> overBudgetBlocks {};
  // [band][Sauce, Sauce shape, Bounce, Bounce shape, Tail, Tail shape, threshold]
  std::atomic<float> individualControlInputs[7] {};
  // [Sauce, shape, Bounce, shape, Tail, shape, threshold, Attack ms, Release ms, Sustain dB]
  std::atomic<float> bandControlInputs[3][10] {};
  // [curve bank][P1x,P1y,P2x,P2y,P3x,P3y,bend1..4,P4x,P4y,P5x,P5y,type1..4]
  std::atomic<float> curveControlInputs[5][18] {};
};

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
  // Legacy TENSION parameters remain reserved so old projects keep their IDs.
  kTension, kLowTension, kMidTension, kHighTension,
#define RYDM_CURVE_PARAM_BLOCK(prefix) \
  prefix##P1X, prefix##P1Y, prefix##P2X, prefix##P2Y, prefix##P3X, prefix##P3Y, \
  prefix##Bend0, prefix##Bend1, prefix##Bend2, prefix##Bend3,
  RYDM_CURVE_PARAM_BLOCK(kIndividualCurve)
  RYDM_CURVE_PARAM_BLOCK(kMasterCurve)
  RYDM_CURVE_PARAM_BLOCK(kLowCurve)
  RYDM_CURVE_PARAM_BLOCK(kMidCurve)
  RYDM_CURVE_PARAM_BLOCK(kHighCurve)
#undef RYDM_CURVE_PARAM_BLOCK
#define RYDM_CURVE_EXTRA_PARAM_BLOCK(prefix) prefix##P4X, prefix##P4Y, prefix##P5X, prefix##P5Y,
  RYDM_CURVE_EXTRA_PARAM_BLOCK(kIndividualCurve)
  RYDM_CURVE_EXTRA_PARAM_BLOCK(kMasterCurve)
  RYDM_CURVE_EXTRA_PARAM_BLOCK(kLowCurve)
  RYDM_CURVE_EXTRA_PARAM_BLOCK(kMidCurve)
  RYDM_CURVE_EXTRA_PARAM_BLOCK(kHighCurve)
#undef RYDM_CURVE_EXTRA_PARAM_BLOCK
  // Segment curve types are appended so existing automation and saved projects
  // retain every earlier parameter ID.
#define RYDM_CURVE_TYPE_PARAM_BLOCK(prefix) prefix##Type0, prefix##Type1, prefix##Type2, prefix##Type3,
  RYDM_CURVE_TYPE_PARAM_BLOCK(kIndividualCurve)
  RYDM_CURVE_TYPE_PARAM_BLOCK(kMasterCurve)
  RYDM_CURVE_TYPE_PARAM_BLOCK(kLowCurve)
  RYDM_CURVE_TYPE_PARAM_BLOCK(kMidCurve)
  RYDM_CURVE_TYPE_PARAM_BLOCK(kHighCurve)
#undef RYDM_CURVE_TYPE_PARAM_BLOCK
  // Log-frequency crossover positions shared by adjacent band ranges.
  kLowMidCrossover, kMidHighCrossover,
  // Appended per-band envelope controls; existing parameter IDs remain stable.
  kLowAttack, kLowRelease, kLowSustain,
  kMidAttack, kMidRelease, kMidSustain,
  kHighAttack, kHighRelease, kHighSustain,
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
  void SavePresetCapture();
  std::string ReadPresetCaptureLog() const;
#if IPLUG_DSP
  void ProcessBlock(sample** inputs, sample** outputs, int nFrames) override;
#endif
private:
  double mSmooth[kNumParams] {};
  RYDMThreeBandSplitter mBandSplit[2];
  rydm::BandDynamics mBandDynamics[3];
  rydm::DynamicTransferCurve mBandCurve[3];
  rydm::DynamicTransferCurve mIndividualCurve;
  rydm::DynamicTransferCurve mMasterCurve;
  RYDMChilliSaturator mSaturator;
  RYDMLookaheadLimiter mLimiter;

  std::array<std::atomic<float>, RYDMReactor::kSamples> mInputWave {};
  std::array<std::atomic<float>, RYDMReactor::kSamples> mOutputWave {};
  // Peak-hold input level for Individual, Master, Low, Mid and High envelope views.
  std::array<std::atomic<float>,5> mCurvePeakDb {};
  // Actual post-limiter output peak shared by every envelope view.
  std::atomic<float> mOutputPeakDb {-96.0f};
  RYDMDiagnostics mDiagnostics;
  IControl* mDiagnosticsControl = nullptr;
  std::chrono::steady_clock::time_point mLastMemorySample{};
  std::atomic<unsigned> mWaveWrite {0};
  unsigned mWaveDecimator = 0;
  unsigned mProfileDecimator = 0;
  RYDMReactor* mReactorControl = nullptr;
  std::vector<IControl*> mIndividualControls;
  std::vector<IControl*> mFullTrackControls;
  int mLastUIMode = -1;
};
