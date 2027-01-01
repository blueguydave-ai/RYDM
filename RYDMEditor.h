#pragma once

#include "IPlug_include_in_plug_hdr.h"
#include "RYDMReactor.h"
#include "RYDM.h"
#include <atomic>
#include <functional>
#include <string>
#include <vector>

namespace rydm_ui {
void AttachEditor(iplug::igraphics::IGraphics& g,
                  RYDMReactor*& reactor,
                  const std::atomic<float>* inputWave,
                  const std::atomic<float>* outputWave,
                  const std::atomic<unsigned>* waveWrite,
                  const std::atomic<float>* curvePeakDb,
                  const std::atomic<float>* outputPeakDb,
                  const RYDMDiagnostics* diagnostics,
                  std::function<void()> savePresetCallback,
                  std::function<std::string()> presetLogProvider,
                  iplug::igraphics::IControl*& diagnosticsControl,
                  std::vector<iplug::igraphics::IControl*>& individualControls,
                  std::vector<iplug::igraphics::IControl*>& fullTrackControls);
}
