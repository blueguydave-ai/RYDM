#pragma once
#include "IPlug_include_in_plug_hdr.h"

enum EParams
{
  kBounce = 0,
  kSauce,
  kChilli,
  kGroove,
  kJuice,
  kLevel,
  kMix,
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
  double mAttackEnv[2] {0.0, 0.0};
  double mSustainEnv[2] {0.0, 0.0};
  double mDcX[2] {0.0, 0.0};
  double mDcY[2] {0.0, 0.0};
  double mSmooth[7] {0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
};
