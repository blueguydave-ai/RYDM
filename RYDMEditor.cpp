#include "RYDM.h"
#include "RYDMEditor.h"
#include "IControls.h"
#include "RYDMControls.h"
#include "RYDMLayout.h"
#include "RYDMTheme.h"
#include "config.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <cstring>
#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
#endif

using namespace iplug::igraphics;

namespace rydm_ui {

class DiagnosticsOverlayControl final : public IControl
{
public:
  DiagnosticsOverlayControl(const IRECT& bounds,const RYDMDiagnostics* stats,
                             std::function<std::string()> presetLogProvider)
  : IControl(bounds),mStats(stats),mPresetLogProvider(std::move(presetLogProvider)) {}

  void Draw(IGraphics& g) override
  {
    g.FillRect(IColor(246,10,12,15),mRECT);
    g.DrawRect(IColor(255,190,82,43),mRECT,nullptr,1.4f);
    g.DrawText(IText(17.f,kText,"Roboto-Regular"),"RYDM  /  RUNTIME DIAGNOSTICS  /  TEMPORARY",
      IRECT(mRECT.L+22.f,mRECT.T+17.f,mRECT.R-22.f,mRECT.T+46.f));
    g.DrawText(IText(9.f,kMuted,"Roboto-Regular"),
      "LIVE HOST MEMORY + PLUGIN AUDIO-PROCESSING TELEMETRY",
      IRECT(mRECT.L+22.f,mRECT.T+48.f,mRECT.R-22.f,mRECT.T+65.f));

    const float cpu=mStats?mStats->cpuPercent.load(std::memory_order_relaxed):0.f;
    const float cpuPeak=mStats?mStats->cpuPeakPercent.load(std::memory_order_relaxed):0.f;
    const float privateMB=mStats?mStats->privateMB.load(std::memory_order_relaxed):0.f;
    const float workingMB=mStats?mStats->workingSetMB.load(std::memory_order_relaxed):0.f;
    const float sr=mStats?mStats->sampleRate.load(std::memory_order_relaxed):0.f;
    const float inDb=mStats?mStats->inputPeakDb.load(std::memory_order_relaxed):-96.f;
    const float outDb=mStats?mStats->outputPeakDb.load(std::memory_order_relaxed):-96.f;
    const unsigned frames=mStats?mStats->blockFrames.load(std::memory_order_relaxed):0;
    const unsigned inCh=mStats?mStats->inputChannels.load(std::memory_order_relaxed):0;
    const unsigned outCh=mStats?mStats->outputChannels.load(std::memory_order_relaxed):0;
    const unsigned mode=mStats?mStats->mode.load(std::memory_order_relaxed):0;
    const uint64_t blocks=mStats?mStats->audioBlocks.load(std::memory_order_relaxed):0;
    const uint64_t bad=mStats?mStats->nonFiniteSamples.load(std::memory_order_relaxed):0;
    const uint64_t ceiling=mStats?mStats->overCeilingSamples.load(std::memory_order_relaxed):0;

    char line[256];
    const float left=mRECT.L+25.f, right=mRECT.R-25.f;
    float y=mRECT.T+91.f;
    auto drawLine=[&](const char* label,const char* value) {
      g.DrawText(IText(10.f,kMuted,"Roboto-Regular"),label,IRECT(left,y,left+255.f,y+19.f));
      g.DrawText(IText(11.f,kText,"Roboto-Regular"),value,IRECT(left+260.f,y,right,y+19.f));
      y+=43.f;
    };
    std::snprintf(line,sizeof(line),"Private bytes: %.1f MB     |     Working set: %.1f MB",privateMB,workingMB);
    drawLine("HOST PROCESS MEMORY",line);
    std::snprintf(line,sizeof(line),"Current: %.2f%% realtime     |     Peak: %.2f%% realtime",cpu,cpuPeak);
    drawLine("AUDIO PROCESSING LOAD",line);
    std::snprintf(line,sizeof(line),"%.0f Hz     |     %u frames/block     |     %u in / %u out",sr,frames,inCh,outCh);
    drawLine("AUDIO CONFIGURATION",line);
    std::snprintf(line,sizeof(line),"%s     |     Input peak: %.1f dBFS     |     Output peak: %.1f dBFS",
                  mode?"FULL TRACK":"INDIVIDUAL",inDb,outDb);
    drawLine("ACTIVE MODE / LEVELS",line);
    std::snprintf(line,sizeof(line),"Blocks: %llu     |     Non-finite samples: %llu     |     Near-ceiling samples: %llu",
                  static_cast<unsigned long long>(blocks),
                  static_cast<unsigned long long>(bad),
                  static_cast<unsigned long long>(ceiling));
    drawLine("CUMULATIVE COUNTERS",line);

    g.DrawText(IText(9.f,kMuted,"Roboto-Regular"),
      "Memory figures belong to the DAW host process (e.g. FL Studio), not RYDM alone.",
      IRECT(left,y+3.f,right,y+20.f));
    g.DrawText(IText(9.f,kMuted,"Roboto-Regular"),
      "CPU is measured around RYDM's audio callback; it is not total system CPU usage.",
      IRECT(left,y+22.f,right,y+39.f));

    const IRECT copy(mRECT.R-270.f,mRECT.B-55.f,mRECT.R-145.f,mRECT.B-20.f);
    const IRECT close(mRECT.R-130.f,mRECT.B-55.f,mRECT.R-22.f,mRECT.B-20.f);
    g.FillRect(kOrange,copy);
    g.DrawRect(IColor(255,230,160,125),copy,nullptr,0.8f);
    g.DrawText(IText(10.f,IColor(255,20,20,20),"Roboto-Regular",EAlign::Center),"COPY LOG",copy);
    g.FillRect(IColor(225,31,34,38),close);
    g.DrawRect(IColor(180,130,132,135),close,nullptr,0.8f);
    g.DrawText(IText(10.f,kText,"Roboto-Regular",EAlign::Center),"CLOSE",close);
  }

  void OnMouseDown(float x,float y,const IMouseMod&) override
  {
    const IRECT copy(mRECT.R-270.f,mRECT.B-55.f,mRECT.R-145.f,mRECT.B-20.f);
    const IRECT close(mRECT.R-130.f,mRECT.B-55.f,mRECT.R-22.f,mRECT.B-20.f);
    const bool hitCopy=x>=copy.L&&x<=copy.R&&y>=copy.T&&y<=copy.B;
    const bool hitClose=x>=close.L&&x<=close.R&&y>=close.T&&y<=close.B;
    if(hitCopy) CopyLog();
    else if(hitClose) { Hide(true); SetDirty(false); }
  }

private:
  std::string BuildLog() const
  {
    if(!mStats) return "RYDM diagnostics unavailable.\r\n";
    char log[32768];
    int used=std::snprintf(log,sizeof(log),
      "RYDM ENVELOPE SHAPER / RUNTIME DIAGNOSTICS\r\n"
      "==========================================\r\n"
      "HOST PROCESS MEMORY (shared DAW process, not plugin-only)\r\n"
      "Private bytes: %.2f MB\r\nWorking set: %.2f MB\r\n"
      "PLUGIN AUDIO CALLBACK\r\n"
      "Current realtime load: %.3f%%\r\nPeak realtime load: %.3f%%\r\n"
      "Sample rate: %.0f Hz | Block: %u frames | Inputs: %u | Outputs: %u\r\n"
      "Mode: %s | Input peak: %.2f dBFS | Output peak: %.2f dBFS\r\n"
      "Blocks: %llu | Non-finite samples: %llu | Near-ceiling samples: %llu\r\n"
      "PROCESS SETTINGS\r\n"
      "Low/Mid crossover: %.1f Hz | Mid/High crossover: %.1f Hz | Saturation: %.2f%%\r\n"
      "Individual Sauce: %.2f dB | Bounce: %.2f%% | Tail: %.2f%%\r\n"
      "SAMPLED STAGE PROFILE (microseconds/sample | estimated realtime share)\r\n"
      "Input + crossover split: %.4f us | %.2f%%\r\n"
      "Band envelope + band curves: %.4f us | %.2f%%\r\n"
      "Saturation + master/individual curve: %.4f us | %.2f%%\r\n"
      "Limiter + output/meter/waveform: %.4f us | %.2f%%\r\n"
      "INDIVIDUAL CURVE (last processed detector state)\r\n"
      "Detector: %.2f dBFS | Curve input: %.2f dBFS | Curve output: %.2f dBFS | Requested gain: %.2f dB | Applied gain: %.2f dB\r\n"
      "MASTER CURVE (last processed detector state)\r\n"
      "Detector: %.2f dBFS | Curve input: %.2f dBFS | Curve output: %.2f dBFS | Requested gain: %.2f dB | Applied gain: %.2f dB\r\n",
      mStats->privateMB.load(std::memory_order_relaxed),mStats->workingSetMB.load(std::memory_order_relaxed),
      mStats->cpuPercent.load(std::memory_order_relaxed),mStats->cpuPeakPercent.load(std::memory_order_relaxed),
      mStats->sampleRate.load(std::memory_order_relaxed),mStats->blockFrames.load(std::memory_order_relaxed),
      mStats->inputChannels.load(std::memory_order_relaxed),mStats->outputChannels.load(std::memory_order_relaxed),
      mStats->mode.load(std::memory_order_relaxed)?"FULL TRACK":"INDIVIDUAL",
      mStats->inputPeakDb.load(std::memory_order_relaxed),mStats->outputPeakDb.load(std::memory_order_relaxed),
      static_cast<unsigned long long>(mStats->audioBlocks.load(std::memory_order_relaxed)),
      static_cast<unsigned long long>(mStats->nonFiniteSamples.load(std::memory_order_relaxed)),
      static_cast<unsigned long long>(mStats->overCeilingSamples.load(std::memory_order_relaxed)),
      mStats->lowMidCrossoverHz.load(std::memory_order_relaxed),mStats->midHighCrossoverHz.load(std::memory_order_relaxed),
      mStats->saturationPercent.load(std::memory_order_relaxed),mStats->sauceSettingDb.load(std::memory_order_relaxed),
      mStats->bounceSetting.load(std::memory_order_relaxed),mStats->tailSetting.load(std::memory_order_relaxed),
      mStats->stageUsPerSample[0].load(std::memory_order_relaxed),mStats->stageRealtimePercent[0].load(std::memory_order_relaxed),
      mStats->stageUsPerSample[1].load(std::memory_order_relaxed),mStats->stageRealtimePercent[1].load(std::memory_order_relaxed),
      mStats->stageUsPerSample[2].load(std::memory_order_relaxed),mStats->stageRealtimePercent[2].load(std::memory_order_relaxed),
      mStats->stageUsPerSample[3].load(std::memory_order_relaxed),mStats->stageRealtimePercent[3].load(std::memory_order_relaxed),
      mStats->individualDetectorDb.load(std::memory_order_relaxed),mStats->individualCurveInputDb.load(std::memory_order_relaxed),
      mStats->individualCurveOutputDb.load(std::memory_order_relaxed),mStats->individualRequestedGainDb.load(std::memory_order_relaxed),
      mStats->individualAppliedGainDb.load(std::memory_order_relaxed),
      mStats->masterDetectorDb.load(std::memory_order_relaxed),mStats->masterCurveInputDb.load(std::memory_order_relaxed),
      mStats->masterCurveOutputDb.load(std::memory_order_relaxed),mStats->masterRequestedGainDb.load(std::memory_order_relaxed),
      mStats->masterAppliedGainDb.load(std::memory_order_relaxed));
    const int signalPathLine=std::snprintf(log+used,sizeof(log)-static_cast<size_t>(used),
      "\r\nSIGNAL PATH PEAK PROBES (block peak measurements)\r\n"
      "Saturation input peak: %.2f dBFS | Saturation output peak: %.2f dBFS\r\n"
      "Pre-limiter peak: %.2f dBFS | Post-limiter peak: %.2f dBFS\r\n"
      "Limiter minimum gain: %.4f | Maximum gain reduction: %.2f dB\r\n"
      "Input-to-output block peak delta: %.2f dB (not a sample-aligned gain measurement)\r\n"
      "Callback duration: %.2f us | Longest callback: %.2f us | Over-budget callbacks: %llu\r\n"
      "Peak-load context: %u frames @ %.0f Hz\r\n",
      mStats->saturationInputPeakDb.load(std::memory_order_relaxed),
      mStats->saturationOutputPeakDb.load(std::memory_order_relaxed),
      mStats->preLimiterPeakDb.load(std::memory_order_relaxed),
      mStats->postLimiterPeakDb.load(std::memory_order_relaxed),
      mStats->limiterMinGain.load(std::memory_order_relaxed),
      mStats->limiterGainReductionDb.load(std::memory_order_relaxed),
      mStats->blockPeakDeltaDb.load(std::memory_order_relaxed),
      mStats->callbackDurationUs.load(std::memory_order_relaxed),
      mStats->callbackPeakDurationUs.load(std::memory_order_relaxed),
      static_cast<unsigned long long>(mStats->overBudgetBlocks.load(std::memory_order_relaxed)),
      mStats->cpuPeakBlockFrames.load(std::memory_order_relaxed),
      mStats->cpuPeakSampleRate.load(std::memory_order_relaxed));
    if(signalPathLine>0) used+=std::min(signalPathLine,static_cast<int>(sizeof(log)-static_cast<size_t>(used)-1));
    const int individualLine=std::snprintf(log+used,sizeof(log)-static_cast<size_t>(used),
      "\r\nINDIVIDUAL MODE CONTROL INPUTS: Sauce %.2f dB (shape %.0f) | Bounce %.2f%% (shape %.0f) | Tail %.2f%% (shape %.0f) | Threshold %.2f dB\r\n",
      mStats->individualControlInputs[0].load(std::memory_order_relaxed),
      mStats->individualControlInputs[1].load(std::memory_order_relaxed),
      mStats->individualControlInputs[2].load(std::memory_order_relaxed),
      mStats->individualControlInputs[3].load(std::memory_order_relaxed),
      mStats->individualControlInputs[4].load(std::memory_order_relaxed),
      mStats->individualControlInputs[5].load(std::memory_order_relaxed),
      mStats->individualControlInputs[6].load(std::memory_order_relaxed));
    if(individualLine>0) used+=std::min(individualLine,static_cast<int>(sizeof(log)-static_cast<size_t>(used)-1));
    for(int b=0;b<3 && used>0 && static_cast<size_t>(used)<sizeof(log);++b) {
      const char* name=b==0?"LOW":(b==1?"MID":"HIGH");
      const int n=std::snprintf(log+used,sizeof(log)-static_cast<size_t>(used),
        "\r\n%s BAND ENVELOPE SHAPER\r\n"
        "Input peak: %.6f (%.2f dBFS) | Post-envelope peak: %.6f | Post-curve peak: %.6f\r\n"
        "Envelope gain: %.6f | Curve gain: %.6f | Combined band gain: %.6f\r\n"
        "Fast env: %.6f | Slow env: %.6f | Detected peak: %.6f\r\n"
        "Transient mask: %.5f | Threshold weight: %.5f | Transient events: %llu\r\n"
        "Sauce gain: %.6f | Release gain: %.6f | Tail mask: %.6f | Tail age: %.2f ms | Tail active: %u\r\n"
        "Sustain stage gain: %.6f | Sustain weight: %.5f\r\n"
        "Band curve detector: %.2f dBFS | Curve input: %.2f dBFS | Curve output: %.2f dBFS\r\n"
        "Band curve requested gain: %.2f dB | Applied gain: %.2f dB | Gate active: %u\r\n",
        name,mStats->bandInputPeak[b].load(std::memory_order_relaxed),
        20.0f*std::log10(std::max(mStats->bandInputPeak[b].load(std::memory_order_relaxed),1.0e-9f)),
        mStats->bandPostEnvelopePeak[b].load(std::memory_order_relaxed),
        mStats->bandOutputPeak[b].load(std::memory_order_relaxed),
        mStats->bandEnvelopeGain[b].load(std::memory_order_relaxed),
        mStats->bandCurveGain[b].load(std::memory_order_relaxed),
        mStats->bandCombinedGain[b].load(std::memory_order_relaxed),
        mStats->bandFastEnv[b].load(std::memory_order_relaxed),mStats->bandSlowEnv[b].load(std::memory_order_relaxed),
        mStats->bandDetectedPeak[b].load(std::memory_order_relaxed),mStats->bandTransientMask[b].load(std::memory_order_relaxed),
        mStats->bandThresholdWeight[b].load(std::memory_order_relaxed),
        static_cast<unsigned long long>(mStats->bandTransientCount[b].load(std::memory_order_relaxed)),
        mStats->bandSauceGain[b].load(std::memory_order_relaxed),mStats->bandReleaseGain[b].load(std::memory_order_relaxed),
        mStats->bandTailMask[b].load(std::memory_order_relaxed),mStats->bandTailAgeMs[b].load(std::memory_order_relaxed),
        mStats->bandTailActive[b].load(std::memory_order_relaxed),
        mStats->bandSustainGain[b].load(std::memory_order_relaxed),
        mStats->bandSustainWeight[b].load(std::memory_order_relaxed),
        mStats->bandCurveDetectorDb[b].load(std::memory_order_relaxed),
        mStats->bandCurveInputDb[b].load(std::memory_order_relaxed),mStats->bandCurveOutputDb[b].load(std::memory_order_relaxed),
        mStats->bandCurveRequestedGainDb[b].load(std::memory_order_relaxed),mStats->bandCurveAppliedGainDb[b].load(std::memory_order_relaxed),
        mStats->bandGateActive[b].load(std::memory_order_relaxed));
      if(n<0) break; used+=std::min(n,static_cast<int>(sizeof(log)-static_cast<size_t>(used)-1));
    }
    static const char* curveNames[5]={"INDIVIDUAL","MASTER","LOW","MID","HIGH"};
    static const char* curveParamNames[18]={
      "P1 input","P1 output","P2 input","P2 output","P3 input","P3 output",
      "Bend 1","Bend 2","Bend 3","Bend 4",
      "P4 input","P4 output","P5 input","P5 output",
      "Segment 1 type","Segment 2 type","Segment 3 type","Segment 4 type"};
    for(int bank=0;bank<5 && used>0 && static_cast<size_t>(used)<sizeof(log);++bank) {
      int n=std::snprintf(log+used,sizeof(log)-static_cast<size_t>(used),
        "\r\n%s CURVE CONTROL INPUTS\r\n",curveNames[bank]);
      if(n<0) break; used+=std::min(n,static_cast<int>(sizeof(log)-static_cast<size_t>(used)-1));
      for(int v=0;v<18 && used>0 && static_cast<size_t>(used)<sizeof(log);++v) {
        n=std::snprintf(log+used,sizeof(log)-static_cast<size_t>(used),"%s=%.5f%s",
          curveParamNames[v],mStats->curveControlInputs[bank][v].load(std::memory_order_relaxed),(v==17?"\r\n":" | "));
        if(n<0) break; used+=std::min(n,static_cast<int>(sizeof(log)-static_cast<size_t>(used)-1));
      }
    }
    for(int b=0;b<3 && used>0 && static_cast<size_t>(used)<sizeof(log);++b) {
      int n=std::snprintf(log+used,sizeof(log)-static_cast<size_t>(used),
        "%s CONTROL INPUTS: Sauce %.2f dB (shape %.0f) | Bounce %.2f%% (shape %.0f) | Tail %.2f%% (shape %.0f) | Threshold %.2f dB\r\n",
        b==0?"LOW":(b==1?"MID":"HIGH"),
        mStats->bandControlInputs[b][0].load(std::memory_order_relaxed),
        mStats->bandControlInputs[b][1].load(std::memory_order_relaxed),
        mStats->bandControlInputs[b][2].load(std::memory_order_relaxed),
        mStats->bandControlInputs[b][3].load(std::memory_order_relaxed),
        mStats->bandControlInputs[b][4].load(std::memory_order_relaxed),
        mStats->bandControlInputs[b][5].load(std::memory_order_relaxed),
        mStats->bandControlInputs[b][6].load(std::memory_order_relaxed));
      if(n<0) break; used+=std::min(n,static_cast<int>(sizeof(log)-static_cast<size_t>(used)-1));
      n=std::snprintf(log+used,sizeof(log)-static_cast<size_t>(used),
        "  ENVELOPE ADSR: Attack %.2f ms | Release %.1f ms | Sustain %.2f dB\r\n",
        mStats->bandControlInputs[b][7].load(std::memory_order_relaxed),
        mStats->bandControlInputs[b][8].load(std::memory_order_relaxed),
        mStats->bandControlInputs[b][9].load(std::memory_order_relaxed));
      if(n<0) break; used+=std::min(n,static_cast<int>(sizeof(log)-static_cast<size_t>(used)-1));
    }
    if(used>0 && static_cast<size_t>(used)<sizeof(log))
      std::snprintf(log+used,sizeof(log)-static_cast<size_t>(used),
        "\r\nNOTES\r\n"
        "Host memory is the DAW process, not plugin-only; this log does not claim plugin-only RAM attribution. "
        "Callback duration is wall-clock time and can include host/OS scheduling interruptions, not only DSP execution. "
        "Blocks of 16 frames or fewer make realtime-load percentages highly sensitive to scheduler jitter. "
        "Stage timings are sampled estimates (one frame per 1024), not full per-sample tracing. "
        "Band curve preview gain is applied in Full Track mode; in Individual mode band curves are kept warm but not applied. "
        "Envelope values are latest-block state; block peaks and event counts reset each callback unless identified as cumulative counters. "
        "Raw audio samples are not written to the log.\r\n");
    std::string result(log);
    if(mPresetLogProvider) {
      const std::string captures=mPresetLogProvider();
      result += "\r\n\r\nSAVED PRESET CAPTURES\r\n=====================\r\n";
      result += captures.empty() ? "No saved preset captures yet.\r\n" : captures;
    }
    return result;
  }

  void CopyLog() const
  {
#ifdef _WIN32
    const std::string text=BuildLog();
    if(!OpenClipboard(nullptr)) return;
    EmptyClipboard();
    HGLOBAL memory=GlobalAlloc(GMEM_MOVEABLE,text.size()+1);
    if(memory) {
      void* destination=GlobalLock(memory);
      if(destination) {
        std::memcpy(destination,text.c_str(),text.size()+1);
        GlobalUnlock(memory);
        if(!SetClipboardData(CF_TEXT,memory)) GlobalFree(memory);
      } else GlobalFree(memory);
    }
    CloseClipboard();
#endif
  }

  const RYDMDiagnostics* mStats=nullptr;
  std::function<std::string()> mPresetLogProvider;
};

class SavePresetButtonControl final : public IControl
{
public:
  SavePresetButtonControl(const IRECT& bounds,std::function<void()> callback)
  : IControl(bounds),mCallback(std::move(callback)) {}
  void Draw(IGraphics& g) override
  {
    g.FillRect(IColor(225,31,34,38),mRECT);
    g.DrawRect(IColor(220,190,82,43),mRECT,nullptr,1.0f);
    g.DrawText(IText(9.f,kOrange,"Roboto-Regular",EAlign::Center),"SAVE PRESET",mRECT);
  }
  void OnMouseDown(float,float,const IMouseMod&) override
  {
    if(mCallback) mCallback();
  }
private:
  std::function<void()> mCallback;
};

class DiagnosticsToggleControl final : public IControl
{
public:
  DiagnosticsToggleControl(const IRECT& bounds,DiagnosticsOverlayControl* panel)
  : IControl(bounds),mPanel(panel) {}
  void Draw(IGraphics& g) override
  {
    g.FillRect(IColor(190,27,29,32),mRECT);
    g.DrawRect(IColor(165,190,82,43),mRECT,nullptr,0.8f);
    g.DrawText(IText(8.f,kMuted,"Roboto-Regular",EAlign::Center),"LOG",mRECT);
  }
  void OnMouseDown(float,float,const IMouseMod&) override
  {
    if(mPanel) { mPanel->Hide(false); mPanel->SetDirty(false); }
  }
private:
  DiagnosticsOverlayControl* mPanel=nullptr;
};


class ResponseSelectorControl final : public IControl
{
public:
  ResponseSelectorControl(const IRECT& bounds,int parameter,const char* label)
  : IControl(bounds,parameter),mLabel(label?label:"RESPONSE") {}

  void Draw(IGraphics& g) override
  {
    static const char* labels[3]={"SHARP","MID","SLOW"};
    const IParam* param=GetParam(0);
    const int selected=static_cast<int>(std::round(
      param?param->FromNormalized(GetValue()):GetValue()*2.0));
    const float labelWidth=38.f,gap=3.f;
    const float buttonWidth=std::max(1.f,(mRECT.R-mRECT.L-labelWidth-3.f*gap)/3.f);
    g.DrawText(IText(7.5f,kMuted,"Roboto-Regular",EAlign::Near),mLabel.c_str(),
      IRECT(mRECT.L+1.f,mRECT.T,mRECT.L+labelWidth-2.f,mRECT.B));
    for(int i=0;i<3;++i) {
      const float left=mRECT.L+labelWidth+gap+i*(buttonWidth+gap);
      const IRECT button(left,mRECT.T+1.f,left+buttonWidth,mRECT.B-1.f);
      const bool active=i==selected;
      g.FillRect(active?kOrange:IColor(205,30,33,36),button);
      g.DrawRect(active?IColor(255,228,142,105):IColor(135,105,109,113),
                 button,nullptr,0.8f);
      g.DrawText(IText(7.5f,active?IColor(255,20,20,20):kText,
                       "Roboto-Regular",EAlign::Center),labels[i],button);
    }
  }

  void OnMouseDown(float x,float,const IMouseMod&) override
  {
    const float labelWidth=38.f,gap=3.f;
    const float buttonWidth=std::max(1.f,(mRECT.R-mRECT.L-labelWidth-3.f*gap)/3.f);
    const int selected=std::max(0,std::min(2,
      static_cast<int>((x-(mRECT.L+labelWidth+gap))/(buttonWidth+gap))));
    const IParam* param=GetParam(0);
    const double normalized=param?param->ToNormalized(selected):selected/2.0;
    SetValueFromUserInput(normalized);
  }

private:
  std::string mLabel;
};

class BandExpander final : public IControl
{
public:
  using ExpandCallback = std::function<void(int)>;
  BandExpander(const IRECT& bounds,int index,ExpandCallback callback)
  : IControl(bounds),mButtonRECT(bounds),mIndex(index),mExpandCallback(std::move(callback))
  {
    // The panel animates below the button. Its full extent must be part of
    // this control's draw rect so iPlug invalidates and repaints the old
    // child-control positions when the controls slide or become hidden.
    SetRECT(IRECT(bounds.L,bounds.T,bounds.R,bounds.B+86.f));
    SetTargetRECT(bounds); // Keep mouse hit-testing limited to the button.
  }

  void AddAdvancedControl(IControl* control,const IRECT& expandedRect)
  {
    if(!control) return;
    control->Hide(true);
    control->SetTargetAndDrawRECTs(expandedRect.GetTranslated(0.f,-18.f));
    mAdvanced.push_back(control);
    mExpandedRects.push_back(expandedRect);
  }
  void Collapse() { if(mTargetOpen) AnimateTo(false); }
  void Hide(bool hide) override
  {
    IControl::Hide(hide);
    for(auto* control:mAdvanced)
      if(control) control->Hide(hide||!mTargetOpen);
  }
  void OnMouseDown(float,float,const IMouseMod&) override
  {
    const bool open=!mTargetOpen;
    if(open&&mExpandCallback) mExpandCallback(mIndex);
    AnimateTo(open);
  }
  void Draw(IGraphics& g) override
  {
    const float panelTop=mButtonRECT.B+2.f;
    const IRECT panel(mButtonRECT.L,panelTop,mButtonRECT.R,panelTop+84.f*mProgress);
    if(mProgress>0.001f) {
      g.FillRect(IColor(static_cast<int>(88.f*mProgress),25,27,30),panel);
      g.DrawRect(IColor(static_cast<int>(80.f*mProgress),190,82,43),panel,nullptr,1.f);
    }
    g.FillRect(IColor(205,28,30,33),mButtonRECT);
    g.FillRect(kOrange,IRECT(mButtonRECT.L,mButtonRECT.T,mButtonRECT.L+3.f,mButtonRECT.B));
    g.DrawRect(IColor(190,106,109,112),mButtonRECT,nullptr,1.f);
    g.DrawText(IText(10.f,kText,"Roboto-Regular",EAlign::Near),
               mTargetOpen?"ADSR + SHAPES   -":"ADSR + SHAPES   +",
               IRECT(mButtonRECT.L+12.f,mButtonRECT.T,mButtonRECT.R-26.f,mButtonRECT.B));
    const float cx=mButtonRECT.R-13.f,cy=(mButtonRECT.T+mButtonRECT.B)*0.5f;
    if(mTargetOpen) {
      g.DrawLine(kOrange,cx-4.f,cy+2.f,cx,cy-2.f,nullptr,1.5f);
      g.DrawLine(kOrange,cx,cy-2.f,cx+4.f,cy+2.f,nullptr,1.5f);
    } else {
      g.DrawLine(kOrange,cx-4.f,cy-2.f,cx,cy+2.f,nullptr,1.5f);
      g.DrawLine(kOrange,cx,cy+2.f,cx+4.f,cy-2.f,nullptr,1.5f);
    }
  }
private:
  void AnimateTo(bool open)
  {
    mTargetOpen=open;
    mStartProgress=mProgress;
    mTargetProgress=open?1.f:0.f;
    if(open) for(auto* control:mAdvanced) if(control) control->Hide(false);
    SetAnimation([this](IControl* caller) {
      const double raw=caller->GetAnimationProgress();
      const float t=static_cast<float>(std::max(0.0,std::min(1.0,raw)));
      mProgress=mStartProgress+(mTargetProgress-mStartProgress)*t;
      for(size_t i=0;i<mAdvanced.size();++i) {
        if(!mAdvanced[i]) continue;
        const IRECT& target=mExpandedRects[i];
        const float y=target.T-18.f*(1.f-mProgress);
        mAdvanced[i]->SetTargetAndDrawRECTs(IRECT(target.L,y,target.R,y+(target.B-target.T)));
        mAdvanced[i]->SetDirty(false);
      }
      if(raw>=1.0) {
        mProgress=mTargetProgress;
        if(!mTargetOpen) for(auto* control:mAdvanced) if(control) control->Hide(true);
        caller->OnEndAnimation();
      }
      caller->SetDirty(false);
    },230);
  }
  int mIndex=0;
  IRECT mButtonRECT;
  ExpandCallback mExpandCallback;
  std::vector<IControl*> mAdvanced;
  std::vector<IRECT> mExpandedRects;
  float mProgress=0.f,mStartProgress=0.f,mTargetProgress=0.f;
  bool mTargetOpen=false;
};

class BandRangeControl final : public IControl
{
public:
  explicit BandRangeControl(const IRECT& bounds,int band)
  : IControl(bounds,{kLowMidCrossover,kMidHighCrossover}),mBand(band)
  {
    SetTooltip("Drag either bracket handle to resize the frequency range. Drag the middle of the MID bracket to shift its range. Adjacent band boundaries stay linked.");
  }

  void Draw(IGraphics& g) override
  {
    const double low=Clamp01(GetValue(0));
    const double high=Clamp01(GetValue(1));
    const double left=mBand==0?0.0:(mBand==2?high:low);
    const double right=mBand==2?1.0:(mBand==0?low:high);
    const float trackL=mRECT.L+8.f,trackR=mRECT.R-8.f;
    const float trackY=mRECT.T+29.f;
    const float width=std::max(1.f,trackR-trackL);
    const float xL=trackL+static_cast<float>(left)*width;
    const float xR=trackL+static_cast<float>(right)*width;
    static const char* labels[3]={"LOW  /  20 Hz TO CROSSOVER","MID  /  BAND WIDTH","HIGH  /  CROSSOVER TO 20 kHz"};
    g.DrawText(IText(8.f,kMuted,"Roboto-Regular"),labels[mBand],
      IRECT(mRECT.L+2.f,mRECT.T+1.f,mRECT.R-2.f,mRECT.T+15.f));
    g.DrawLine(IColor(90,175,178,181),trackL,trackY,trackR,trackY,nullptr,4.f);
    g.DrawLine(IColor(255,190,82,43),xL,trackY,xR,trackY,nullptr,4.f);
    g.FillCircle(IColor(255,220,218,211),xL,trackY,5.2f);
    g.FillCircle(IColor(255,220,218,211),xR,trackY,5.2f);
    g.DrawCircle(kOrange,xL,trackY,5.2f,nullptr,1.2f);
    g.DrawCircle(kOrange,xR,trackY,5.2f,nullptr,1.2f);
    char rangeText[72];
    std::snprintf(rangeText,sizeof(rangeText),"%s  —  %s",
      FrequencyLabel(left).c_str(),FrequencyLabel(right).c_str());
    g.DrawText(IText(7.5f,kText,"Roboto-Regular",EAlign::Center),rangeText,
      IRECT(mRECT.L+2.f,mRECT.T+36.f,mRECT.R-2.f,mRECT.B));
  }

  void OnMouseDown(float x,float,const IMouseMod&) override
  {
    const double low=Clamp01(GetValue(0));
    const double high=Clamp01(GetValue(1));
    const float trackL=mRECT.L+8.f,trackR=mRECT.R-8.f;
    const float width=std::max(1.f,trackR-trackL);
    const float xL=trackL+static_cast<float>(mBand==0?0.0:(mBand==2?high:low))*width;
    const float xR=trackL+static_cast<float>(mBand==2?1.0:(mBand==0?low:high))*width;
    mStartX=x;
    mStartLow=low;
    mStartHigh=high;
    mDragMode=0;
    if(mBand==0) mDragMode=2;
    else if(mBand==2) mDragMode=1;
    else {
      const double dl=std::abs(x-xL),dr=std::abs(x-xR);
      if(dl<11.0 || dr<11.0) mDragMode=dl<=dr?1:2;
      else if(x>xL && x<xR) mDragMode=3;
      else mDragMode=dl<=dr?1:2;
    }
  }

  void OnMouseDrag(float x,float,float,float,const IMouseMod&) override
  {
    if(mDragMode==0) return;
    const double width=std::max(1.f,mRECT.R-mRECT.L-16.f);
    const double delta=(x-mStartX)/width;
    constexpr double minGap=0.035;
    if(mBand==0) {
      const double right=Clamp01(mStartLow+delta);
      SetValueFromUserInput(std::max(minGap,right),0);
    } else if(mBand==2) {
      const double left=Clamp01(mStartHigh+delta);
      SetValueFromUserInput(std::min(1.0-minGap,left),1);
    } else if(mDragMode==1) {
      SetValueFromUserInput(Clamp01(std::min(mStartHigh-minGap,mStartLow+delta)),0);
    } else if(mDragMode==2) {
      SetValueFromUserInput(Clamp01(std::max(mStartLow+minGap,mStartHigh+delta)),1);
    } else {
      const double shift=std::max(-mStartLow,std::min(1.0-mStartHigh,delta));
      SetValueFromUserInput(mStartLow+shift,0);
      SetValueFromUserInput(mStartHigh+shift,1);
    }
  }

  void OnMouseUp(float,float,const IMouseMod&) override { mDragMode=0; }

private:
  static double Clamp01(double value) { return std::max(0.0,std::min(1.0,value)); }
  static std::string FrequencyLabel(double position)
  {
    const double hz=20.0*std::pow(1000.0,Clamp01(position));
    char text[24];
    if(hz>=1000.0) std::snprintf(text,sizeof(text),"%.2f kHz",hz/1000.0);
    else std::snprintf(text,sizeof(text),"%.0f Hz",hz);
    return std::string(text);
  }
  int mBand=0,mDragMode=0; // 1=left edge, 2=right edge, 3=shift range
  float mStartX=0.f;
  double mStartLow=0.0,mStartHigh=1.0;
};

class TransferCurveControl final : public IControl
{
  static int PointParameterIndex(int slot)
  {
    // The first three anchors occupy 0..5; optional anchors live after them,
    // while indices 6..9 are reserved for segment tension handles.
    return slot < 3 ? slot * 2 : 6 + (slot - 3) * 2;
  }
public:
  TransferCurveControl(const IRECT& bounds,int parameterBase,int extraParameterBase,
                        int typeParameterBase,const char* label,
                        const std::atomic<float>* peakDb=nullptr,
                        const std::atomic<float>* outputPeakDb=nullptr)
  : IControl(bounds,{parameterBase,parameterBase+1,parameterBase+2,parameterBase+3,
                     parameterBase+4,parameterBase+5,extraParameterBase,extraParameterBase+1,
                     extraParameterBase+2,extraParameterBase+3,parameterBase+6,parameterBase+7,
                     parameterBase+8,parameterBase+9,typeParameterBase,typeParameterBase+1,
                     typeParameterBase+2,typeParameterBase+3}),
    mLabel(label?label:"COMPRESSION TRANSFER"),mPeakDb(peakDb),mOutputPeakDb(outputPeakDb)
  {
    SetTooltip("Drag the threshold anchor horizontally. Drag the other white anchors in either direction. Only segments above the threshold have an orange BEND handle; drag it vertically to curve the active compression contour, including flat segments (±4 range). Right-click it to cycle curve modes. Double-click empty graph space to add an anchor; double-click an optional anchor to remove it.");
  }

  void Draw(IGraphics& g) override
  {
    const IRECT plot=PlotRect();
    g.FillRect(IColor(122,12,14,17),mRECT);
    g.DrawRect(IColor(105,145,148,151),mRECT,nullptr,0.8f);
    g.DrawText(IText(8.5f,kMuted,"Roboto-Regular"),mLabel.c_str(),
               IRECT(mRECT.L+7.f,mRECT.T+2.f,mRECT.R-5.f,mRECT.T+17.f));
    const float width=plot.R-plot.L,height=plot.B-plot.T;
    if(width<8.f||height<8.f) return;

    static constexpr double dbTicks[6]={-36.0,-18.0,-9.0,0.0,9.0,18.0};
    for(double db:dbTicks) {
      const float p=static_cast<float>(rydm::TransferCurve::DbToGraph(db));
      const float x=plot.L+width*p;
      const float y=plot.B-height*p;
      g.DrawLine(IColor(35,210,213,217),x,plot.T,x,plot.B,nullptr,0.7f);
      g.DrawLine(IColor(35,210,213,217),plot.L,y,plot.R,y,nullptr,0.7f);
    }
    g.DrawLine(IColor(85,210,213,217),plot.L,plot.B,plot.R,plot.T,nullptr,1.f);

    const auto values=ReadValues();
    const double firstY=rydm::TransferCurve::EvaluateCompressor(0.0,values.data());
    float previousX=plot.L,previousY=plot.B-static_cast<float>(firstY)*height;
    for(int i=1;i<=256;++i) {
      const double x=static_cast<double>(i)/256.0;
      const double y=rydm::TransferCurve::EvaluateCompressor(x,values.data());
      const float px=plot.L+static_cast<float>(x)*width;
      const float py=plot.B-static_cast<float>(y)*height;
      // Filled area is deliberately below the transfer contour, never above it.
      g.FillRect(IColor(34,225,112,70),IRECT(previousX,std::max(previousY,py),px,plot.B));
      // Colour is a shaping-severity warning, not an input-level meter.
      // As the transfer departs farther from unity, the contour moves from
      // the normal orange toward red. Quiet-axis values are excluded because
      // their dB representation approaches negative infinity.
      const double inputDb=rydm::TransferCurve::GraphToDb(x);
      const double outputDb=rydm::TransferCurve::GraphToDb(y);
      const double deviationDb=(x>0.015 && std::isfinite(inputDb) && std::isfinite(outputDb))
        ? std::abs(inputDb-outputDb) : 0.0;
      const double warning=Clamp01((deviationDb-2.0)/16.0);
      const int red=static_cast<int>(225.0+30.0*warning);
      const int green=static_cast<int>(112.0-70.0*warning);
      const int blue=static_cast<int>(70.0-42.0*warning);
      g.DrawLine(IColor(255,red,green,blue),previousX,previousY,px,py,nullptr,1.8f);
      previousX=px; previousY=py;
    }
    const float peakDb=mPeakDb?mPeakDb->load(std::memory_order_relaxed):-96.0f;
    const float peakX=plot.L+static_cast<float>(rydm::TransferCurve::DbToGraph(peakDb))*width;
    g.FillRect(IColor(42,220,220,220),IRECT(plot.L,plot.T,peakX,plot.B));
    g.DrawLine(IColor(255,225,225,225),peakX,plot.T,peakX,plot.B,nullptr,1.2f);
    char peakText[48],outputText[48];
    std::snprintf(peakText,sizeof(peakText),"IN  %.1f dBFS",peakDb);
    const float outputDb=mOutputPeakDb?mOutputPeakDb->load(std::memory_order_relaxed):-96.0f;
    std::snprintf(outputText,sizeof(outputText),"OUT  %.1f dBFS",outputDb);
    g.DrawText(IText(8.f,kText,"Roboto-Regular",EAlign::Near),peakText,
               IRECT(plot.L+3.f,plot.T+2.f,plot.L+105.f,plot.T+14.f));
    g.DrawText(IText(8.f,kOrange,"Roboto-Regular",EAlign::Far),outputText,
               IRECT(plot.R-105.f,plot.T+2.f,plot.R-3.f,plot.T+14.f));
    const double thresholdDb=rydm::TransferCurve::GraphToDb(values[2]);
    const bool aboveThreshold=peakDb>thresholdDb;
    char thresholdText[64];
    std::snprintf(thresholdText,sizeof(thresholdText),"THR %+.1f dB  %s",thresholdDb,aboveThreshold?"ABOVE":"BELOW THRESHOLD");
    g.DrawText(IText(7.f,aboveThreshold?kOrange:kMuted,"Roboto-Regular",EAlign::Center),thresholdText,IRECT(plot.L+108.f,plot.T+2.f,plot.R-108.f,plot.T+14.f));

    double nodeX[5]{},nodeY[5]{}; int nodeCount=0; int nodeSlots[5]{};
    rydm::TransferCurve::GetPoints(values.data(),nodeX,nodeY,nodeCount,nodeSlots);
    for(int i=0;i<nodeCount;++i)
      nodeY[i]=rydm::TransferCurve::EvaluateCompressor(nodeX[i],values.data());
    for(int i=0;i<nodeCount-1;++i) {
        // Below-threshold transfer is deliberately unity; exposing a bend
        // handle there creates a control that can move but cannot affect
        // either the rendered compressor contour or the audio.
        if(nodeX[i+1] <= values[2] + 1.0e-6) continue;
      const double midX=0.5*(nodeX[i]+nodeX[i+1]);
      const int curveType=static_cast<int>(std::round(values[14+i]));
      const double midY=rydm::TransferCurve::SegmentValue(
        0.5,nodeY[i],nodeY[i+1],rydm::TransferCurve::BendFromNormalized(values[10+i]),curveType);
      const float hx=plot.L+static_cast<float>(midX)*width;
      const float hy=plot.B-static_cast<float>(midY)*height;
      const float linearY=plot.B-static_cast<float>(0.5*(nodeY[i]+nodeY[i+1]))*height;
      g.DrawLine(IColor(145,190,82,43),hx,hy,hx,linearY,nullptr,0.8f);
      g.FillCircle(IColor(245,28,30,33),hx,hy,6.2f);
      g.DrawCircle(IColor(255,245,151,104),hx,hy,7.0f,nullptr,1.8f);
      g.FillCircle(IColor(255,245,151,104),hx,hy,2.0f);
      if(curveType!=0) {
        static const char* typeLabels[5]={"SINGLE","DOUBLE","HOLD","STAIRS","SMOOTH STAIRS"};
        g.DrawText(IText(6.f,kOrange,"Roboto-Regular",EAlign::Center),
                   typeLabels[std::max(0,std::min(4,curveType))],
                   IRECT(hx-38.f,hy+5.f,hx+38.f,hy+14.f));
      }
    }
    for(int i=0;i<nodeCount;++i) {
      const float px=plot.L+static_cast<float>(nodeX[i])*width;
      const float py=plot.B-static_cast<float>(nodeY[i])*height;
      g.FillCircle(IColor(255,232,225,215),px,py,4.4f);
      g.DrawCircle(kOrange,px,py,5.5f,nullptr,1.4f);
      if(nodeSlots[i]==1)
        g.DrawText(IText(7.f,kOrange,"Roboto-Regular"),"THRESHOLD",
                   IRECT(px+7.f,py-15.f,px+72.f,py-5.f));
    }
    g.DrawText(IText(7.f,kMuted,"Roboto-Regular"),"+18 dB OUT",
               IRECT(plot.L,plot.T-1.f,plot.L+58.f,plot.T+9.f));
    g.DrawText(IText(7.f,kMuted,"Roboto-Regular",EAlign::Far),"+18 dB IN",
               IRECT(plot.R-48.f,plot.B-9.f,plot.R,plot.B+1.f));
    for(double db:dbTicks) {
      const float p=static_cast<float>(rydm::TransferCurve::DbToGraph(db));
      const float x=plot.L+width*p;
      const float y=plot.B-height*p;
      char label[16];
      std::snprintf(label,sizeof(label),"%+.0f",db);
      g.DrawText(IText(6.5f,kMuted,"Roboto-Regular",EAlign::Center),label,
                 IRECT(x-15.f,plot.B+1.f,x+15.f,plot.B+10.f));
      g.DrawText(IText(6.5f,kMuted,"Roboto-Regular",EAlign::Near),label,
                 IRECT(plot.L-1.f,y-4.f,plot.L+25.f,y+5.f));
    }
    g.DrawText(IText(6.5f,kMuted,"Roboto-Regular"),"-\u221E",
               IRECT(plot.L,plot.B+1.f,plot.L+18.f,plot.B+10.f));
    g.DrawText(IText(6.5f,kMuted,"Roboto-Regular",EAlign::Near),"-\u221E / MUTE",
               IRECT(plot.L-1.f,plot.B-8.f,plot.L+54.f,plot.B+1.f));
  }

  void OnMouseDown(float x,float y,const IMouseMod& mod) override
  {
    const IRECT plot=PlotRect();
    const double width=std::max(1.f,plot.R-plot.L);
    const double height=std::max(1.f,plot.B-plot.T);
    const auto values=ReadValues();
    double nodeX[5]{},nodeY[5]{}; int nodeCount=0; int nodeSlots[5]{};
    rydm::TransferCurve::GetPoints(values.data(),nodeX,nodeY,nodeCount,nodeSlots);
    for(int i=0;i<nodeCount;++i)
      nodeY[i]=rydm::TransferCurve::EvaluateCompressor(nodeX[i],values.data());
    if(mod.R) {
      // Right-clicking a tension handle cycles the segment's curve type.
      int cycleSegment=-1;
      double closestHandle=18.0*18.0;
      for(int i=0;i<nodeCount-1;++i) {
        // Below-threshold transfer is deliberately unity; exposing a bend
        // handle there creates a control that can move but cannot affect
        // either the rendered compressor contour or the audio.
        if(nodeX[i+1] <= values[2] + 1.0e-6) continue;
        const double midX=0.5*(nodeX[i]+nodeX[i+1]);
        const int curveType=static_cast<int>(std::round(values[14+i]));
        const double midY=rydm::TransferCurve::SegmentValue(
          0.5,nodeY[i],nodeY[i+1],rydm::TransferCurve::BendFromNormalized(values[10+i]),curveType);
        const double px=plot.L+midX*width,py=plot.B-midY*height;
        const double dx=x-px,dy=y-py,d2=dx*dx+dy*dy;
        if(d2<closestHandle) { closestHandle=d2; cycleSegment=i; }
      }
      if(cycleSegment>=0) {
        const int current=static_cast<int>(std::round(values[14+cycleSegment]));
        const int next=(current+1)%5;
        const IParam* typeParam=GetParam(14+cycleSegment);
        const double normalizedValue=typeParam?typeParam->ToNormalized(static_cast<double>(next))
                                               :static_cast<double>(next)/4.0;
        SetValueFromUserInput(normalizedValue,14+cycleSegment);
        mDragKind=0;
        return;
      }

      int removeSlot=-1;
      double closest=18.0*18.0;
      for(int i=0;i<nodeCount;++i) if(nodeSlots[i]>=3) {
        const double px=plot.L+nodeX[i]*width,py=plot.B-nodeY[i]*height;
        const double dx=x-px,dy=y-py,d2=dx*dx+dy*dy;
        if(d2<closest) { closest=d2; removeSlot=nodeSlots[i]; }
      }
      if(removeSlot>=3) {
        const int pointParam=PointParameterIndex(removeSlot);
        SetValueFromUserInput(0.0,pointParam);
        SetValueFromUserInput(0.0,pointParam+1);
      }
      // A right-click away from a point or handle is intentionally a no-op.
      // It must never reset the complete transfer curve as a side effect.
      mDragKind=0;
      return;
    }
    // Anchor hit-testing takes priority near a node. Otherwise use a generous
    // handle hit-area so curve shaping is easy at normal plugin scale.
    double bestPoint=14.0*14.0;
    mDragKind=0;
    for(int i=0;i<nodeCount;++i) {
      const double px=plot.L+nodeX[i]*width,py=plot.B-nodeY[i]*height;
      const double dx=x-px,dy=y-py,d2=dx*dx+dy*dy;
      if(d2<bestPoint) { bestPoint=d2; mDragKind=1; mDragIndex=nodeSlots[i]; }
    }
    if(mDragKind==0) {
      double bestHandle=30.0*30.0;
      for(int i=0;i<nodeCount-1;++i) {
        // Below-threshold transfer is deliberately unity; exposing a bend
        // handle there creates a control that can move but cannot affect
        // either the rendered compressor contour or the audio.
        if(nodeX[i+1] <= values[2] + 1.0e-6) continue;
        const double midX=0.5*(nodeX[i]+nodeX[i+1]);
        const int curveType=static_cast<int>(std::round(values[14+i]));
        const double midY=rydm::TransferCurve::SegmentValue(
          0.5,nodeY[i],nodeY[i+1],rydm::TransferCurve::BendFromNormalized(values[10+i]),curveType);
        const double px=plot.L+midX*width,py=plot.B-midY*height;
        const double dx=x-px,dy=y-py,d2=dx*dx+dy*dy;
        if(d2<bestHandle) { bestHandle=d2; mDragKind=2; mDragIndex=i; }
      }
    }
    mMouseDownY=y;
    mInitialValue=mDragKind==2?values[10+mDragIndex]:0.0;
  }

  void OnMouseDrag(float x,float y,float,float,const IMouseMod&) override
  {
    if(mDragKind==0) return;
    const IRECT plot=PlotRect();
    const double width=std::max(1.f,plot.R-plot.L);
    const double height=std::max(1.f,plot.B-plot.T);
    if(mDragKind==2) {
      const double bend=Clamp01(mInitialValue+(mMouseDownY-y)/height);
      SetValueFromUserInput(bend,10+mDragIndex);
      return;
    }
    const auto values=ReadValues();
    const int point=mDragIndex;
    double nodeX[5]{},nodeY[5]{}; int nodeCount=0; int nodeSlots[5]{};
    rydm::TransferCurve::GetPoints(values.data(),nodeX,nodeY,nodeCount,nodeSlots);
    for(int i=0;i<nodeCount;++i)
      nodeY[i]=rydm::TransferCurve::EvaluateCompressor(nodeX[i],values.data());
    int orderedIndex=0;
    while(orderedIndex<nodeCount && nodeSlots[orderedIndex]!=point) ++orderedIndex;
    const double previousX=orderedIndex==0?0.0:nodeX[orderedIndex-1];
    const double nextX=orderedIndex>=nodeCount-1?1.0:nodeX[orderedIndex+1];
    const double lower=orderedIndex==0?0.0:previousX+0.012;
    const double upper=orderedIndex>=nodeCount-1?1.0:nextX-0.012;
    const double inputX=ClampRange((x-plot.L)/width,lower,upper);
    // Output points are intentionally not monotonic: downward bends are
    // required for gating/expansion and upward bends for compression.
    double outputY=Clamp01((plot.B-y)/height);
    outputY=point==1?inputX:
      rydm::TransferCurve::ConstrainCompressorOutput(inputX,outputY,values.data());
    const int pointParam=PointParameterIndex(point);
    SetValueFromUserInput(inputX,pointParam);
    SetValueFromUserInput(outputY,pointParam+1);
  }

  void OnMouseUp(float,float,const IMouseMod&) override { mDragKind=0; }
  void OnMouseDblClick(float x,float y,const IMouseMod&) override
  {
    const IRECT plot=PlotRect();
    const double width=std::max(1.f,plot.R-plot.L);
    const double height=std::max(1.f,plot.B-plot.T);
    const auto values=ReadValues();
    double nodeX[5]{},nodeY[5]{}; int nodeCount=0; int nodeSlots[5]{};
    rydm::TransferCurve::GetPoints(values.data(),nodeX,nodeY,nodeCount,nodeSlots);
    for(int i=0;i<nodeCount;++i)
      nodeY[i]=rydm::TransferCurve::EvaluateCompressor(nodeX[i],values.data());

    // Double-clicking an optional anchor removes exactly that anchor.
    int removeSlot=-1;
    double closest=14.0*14.0;
    for(int i=0;i<nodeCount;++i) if(nodeSlots[i]>=3) {
      const double px=plot.L+nodeX[i]*width,py=plot.B-nodeY[i]*height;
      const double dx=x-px,dy=y-py,d2=dx*dx+dy*dy;
      if(d2<closest) { closest=d2; removeSlot=nodeSlots[i]; }
    }
    if(removeSlot>=3) {
      const int pointParam=PointParameterIndex(removeSlot);
      SetValueFromUserInput(0.0,pointParam);
      SetValueFromUserInput(0.0,pointParam+1);
      mDragKind=0;
      return;
    }

    // Otherwise add a point in the first available optional slot.
    int slot=-1;
    if(values[6]<=1.0e-4) slot=3;
    else if(values[8]<=1.0e-4) slot=4;
    if(slot>=0) {
      const double px=ClampRange((x-plot.L)/width,0.02,0.98);
      const double py=rydm::TransferCurve::ConstrainCompressorOutput(
        px,Clamp01((plot.B-y)/height),values.data());
      const int pointParam=PointParameterIndex(slot);
      SetValueFromUserInput(px,pointParam);
      SetValueFromUserInput(py,pointParam+1);
    }
    mDragKind=0;
  }

private:
  IRECT PlotRect() const
  {
    return IRECT(mRECT.L+12.f,mRECT.T+19.f,mRECT.R-8.f,mRECT.B-13.f);
  }
  std::array<double,rydm::TransferCurve::kParameterCount> ReadValues() const
  {
    std::array<double,rydm::TransferCurve::kParameterCount> values{};
    for(int i=0;i<NVals();++i) {
      const double normalized=GetValue(i);
      if(i>=14) {
        const IParam* param=GetParam(i);
        values[static_cast<size_t>(i)]=param?param->FromNormalized(normalized):normalized*4.0;
      } else {
        values[static_cast<size_t>(i)]=normalized;
      }
    }
    return values;
  }
  static double Clamp01(double value) { return std::max(0.0,std::min(1.0,value)); }
  static double ClampRange(double value,double lo,double hi)
  {
    if(hi<lo) hi=lo;
    return std::max(lo,std::min(hi,value));
  }

  std::string mLabel;
  const std::atomic<float>* mPeakDb=nullptr;
  const std::atomic<float>* mOutputPeakDb=nullptr;
  int mDragKind=0; // 1 = anchor point, 2 = segment bend handle
  int mDragIndex=0;
  double mMouseDownY=0.0,mInitialValue=0.5;
};

class EnvelopeSelectorControl final : public IControl
{
public:
  EnvelopeSelectorControl(const IRECT& bounds,const std::array<IControl*,4>& banks)
  : IControl(bounds),mBanks(banks) {}
  void Draw(IGraphics& g) override
  {
    static const char* labels[4]={"LOW","MID","HIGH","MASTER"};
    const float w=(mRECT.R-mRECT.L)/4.f;
    for(int i=0;i<4;++i) {
      const IRECT r(mRECT.L+i*w+2.f,mRECT.T,mRECT.L+(i+1)*w-2.f,mRECT.B);
      g.FillRect(i==mSelected?kOrange:IColor(205,30,33,36),r);
      g.DrawRect(i==mSelected?IColor(255,228,142,105):IColor(120,105,109,113),r,nullptr,0.8f);
      g.DrawText(IText(9.f,i==mSelected?IColor(255,20,20,20):kText,"Roboto-Regular",EAlign::Center),
                 labels[i],r);
    }
  }
  void Hide(bool hide) override
  {
    IControl::Hide(hide);
    for(int i=0;i<4;++i)
      if(mBanks[i]) mBanks[i]->Hide(hide || i!=mSelected);
  }
  void OnMouseDown(float x,float,const IMouseMod&) override
  {
    const float w=(mRECT.R-mRECT.L)/4.f;
    const int selected=static_cast<int>(std::max(0.f,std::min(3.f,(x-mRECT.L)/w)));
    mSelected=selected;
    for(int i=0;i<4;++i) if(mBanks[i]) mBanks[i]->Hide(i!=mSelected);
    SetDirty(false);
  }
private:
  std::array<IControl*,4> mBanks{};
  int mSelected=0;
};

class TransientTailGlyph final : public IControl
{
public:
  explicit TransientTailGlyph(const IRECT& bounds) : IControl(bounds) {}
  void Draw(IGraphics& g) override
  {
    const float base=(mRECT.T+mRECT.B)*0.58f;
    const float top=mRECT.T+5.f,left=mRECT.L+5.f,right=mRECT.R-5.f;
    g.DrawLine(IColor(75,215,217,220),left,base,right,base,nullptr,0.7f);
    g.DrawLine(kMuted,left+2.f,base,left+17.f,base,nullptr,1.4f);
    g.DrawLine(kMuted,left+17.f,base,left+22.f,top,nullptr,1.4f);
    g.DrawLine(kMuted,left+22.f,top,left+27.f,base,nullptr,1.4f);
    g.DrawLine(kMuted,left+27.f,base,left+34.f,base,nullptr,1.4f);
    float px=left+34.f,py=base-9.f;
    for(int i=1;i<=20;++i) {
      const float t=static_cast<float>(i)/20.f;
      const float nx=left+34.f+(right-(left+34.f))*t;
      const float ny=base-9.f*std::exp(-3.0f*t);
      g.DrawLine(kOrange,px,py,nx,ny,nullptr,1.8f);
      px=nx; py=ny;
    }
  }
};


void AttachEditor(IGraphics& g,
                  RYDMReactor*& reactor,
                  const std::atomic<float>* inputWave,
                  const std::atomic<float>* outputWave,
                  const std::atomic<unsigned>* waveWrite,
                  const std::atomic<float>* curvePeakDb,
                  const std::atomic<float>* outputPeakDb,
                  const RYDMDiagnostics* diagnostics,
                  std::function<void()> savePresetCallback,
                  std::function<std::string()> presetLogProvider,
                  IControl*& diagnosticsControl,
                  std::vector<IControl*>& individualControls,
                  std::vector<IControl*>& fullTrackControls)
{
  // Load the bundled font before attaching any text controls. The previous build
  // referenced font IDs that were never registered, so much of the UI rendered blank.
  const bool fontLoaded = g.LoadFont("Roboto-Regular", ROBOTO_FN);
  (void) fontLoaded; // IText safely falls back to the platform font if unavailable.
  const IBitmap background = g.LoadBitmap(BACKGROUND_FN, 1, false);
  // AttachBackground() blindly constructs an IBitmapControl even when the
  // resource is missing. Guard the bitmap to avoid a null-backed draw control.
  if(background.IsValid())
    g.AttachControl(new IBitmapControl(0.f, 0.f, background, iplug::kNoParameter, EBlend::Default));

  // Branding uses iPlug's guaranteed default font until the bundled font assets
  // are registered as real resources. Unregistered font IDs made these labels vanish.
  g.AttachControl(new ITextControl(IRECT(58, 22, 245, 86), "RYDM", IText(49.f, kText, "Roboto-Regular")));
  g.AttachControl(new ITextControl(IRECT(58, 25, 1218, 84), "by waytoojayy",
                                   IText(22.f, kMuted, "Roboto-Regular", EAlign::Far)));
  // An abstract transient-to-tail glyph replaces descriptive UI copy.
  g.AttachControl(new TransientTailGlyph(IRECT(60, 99, 218, 133)));

  auto* mode = new IVTabSwitchControl(IRECT(930, 105, 1218, 145), 0,
                                      {"INDIVIDUAL", "FULL TRACK"}, "",
                                      TabStyle());
  g.AttachControl(mode);

  reactor = new RYDMReactor(IRECT(64, 174, 1216, 346),
                            inputWave, outputWave, waveWrite);
  g.AttachControl(reactor);
  g.AttachControl(new ITextControl(IRECT(65, 351, 265, 372),
                                  "INPUT  /  MUTED GREY", IText(9.f, kMuted, "Roboto-Regular")));
  g.AttachControl(new ITextControl(IRECT(265, 351, 490, 372),
                                  "OUTPUT  /  BURNT ORANGE", IText(9.f, kOrange, "Roboto-Regular")));

  auto addKnob = [&](int param, const char* label, const IRECT& r,
                     std::vector<IControl*>& group) {
    auto* c = new IVKnobControl(r, param, label, KnobStyle(), false, false);
    g.AttachControl(c);
    group.push_back(c);
  };
  auto addShape = [&](int param, const IRECT& r, std::vector<IControl*>& group) {
    auto* c = new IVTabSwitchControl(r, param, {"SHARP", "MID", "SLOW"},
                                     "", TabStyle());
    g.AttachControl(c);
    group.push_back(c);
  };

  // Individual mode: five primary knobs plus a direct-edit master transfer curve.
  const int individualParams[5]={kSauce,kBounce,kTail,kThreshold,kSaturation};
  const char* individualNames[5]={"SAUCE","BOUNCE","TAIL","SENSITIVITY","SATURATION"};
  for(int i=0;i<5;++i) {
    const float x=40.f+i*130.f;
    addKnob(individualParams[i],individualNames[i],IRECT(x,420,x+100.f,530),individualControls);
  }
  auto* individualCurve=new TransferCurveControl(
    IRECT(700,410,1218,665),kIndividualCurveP1X,kIndividualCurveP4X,kIndividualCurveType0,
    "COMPRESSOR TRANSFER  (-\u221E dB TO +18 dB)",&curvePeakDb[0],outputPeakDb);
  g.AttachControl(individualCurve);
  individualControls.push_back(individualCurve);
  addShape(kSauceShape, IRECT(40, 544, 140, 577), individualControls);
  addShape(kBounceShape, IRECT(240, 544, 340, 577), individualControls);
  addShape(kTailShape, IRECT(440, 544, 540, 577), individualControls);

  auto* freq = new IVTabSwitchControl(IRECT(40, 675, 660, 708), 7,
                                      {"LOW", "MID", "HIGH", "ALL"},
                                      "", TabStyle());
  g.AttachControl(freq);
  individualControls.push_back(freq);
  auto* individualLabel = new ITextControl(IRECT(62, 628, 300, 656),
                                           "INDIVIDUAL TRACK", IText(10.f, kMuted));
  g.AttachControl(individualLabel);
  individualControls.push_back(individualLabel);

  // Full Track keeps the shared envelope at nearly the same dimensions as
  // Individual Track. Band controls occupy the left column; the graph stays
  // on the right with independent LOW/MID/HIGH/MASTER parameter banks.
  const int starts[3]={kLowSauce,kMidSauce,kHighSauce};
  const char* names[3]={"LOW","MID","HIGH"};
  auto expanders=std::make_shared<std::array<BandExpander*,3>>();
  const char* primaryNames[3]={"SAUCE","BOUNCE","TAIL"};
  const int curveStarts[4]={kLowCurveP1X,kMidCurveP1X,kHighCurveP1X,kMasterCurveP1X};
  const int curveExtraStarts[4]={kLowCurveP4X,kMidCurveP4X,kHighCurveP4X,kMasterCurveP4X};
  const int curveTypeStarts[4]={kLowCurveType0,kMidCurveType0,kHighCurveType0,kMasterCurveType0};
  const char* curveLabels[4]={"LOW COMPRESSION","MID COMPRESSION","HIGH COMPRESSION","MASTER COMPRESSION"};
  std::array<IControl*,4> curveBanks{};
  for(int bank=0;bank<4;++bank) {
    auto* curve=new TransferCurveControl(
      IRECT(650,382,1218,637),curveStarts[bank],curveExtraStarts[bank],
      curveTypeStarts[bank],curveLabels[bank],&curvePeakDb[bank==3?1:bank+2],outputPeakDb);
    g.AttachControl(curve);
    curveBanks[static_cast<size_t>(bank)]=curve;
    fullTrackControls.push_back(curve);
    if(bank!=0) curve->Hide(true);
  }
  auto* bankSelector=new EnvelopeSelectorControl(IRECT(650,354,1218,378),curveBanks);
  g.AttachControl(bankSelector);
  fullTrackControls.push_back(bankSelector);

  addKnob(kSaturation,"SATURATION",IRECT(650.f,650.f,745.f,735.f),fullTrackControls);

  for(int band=0;band<3;++band) {
    const float x=28.f+band*202.f;
    auto* rangeControl=new BandRangeControl(IRECT(x+4.f,380.f,x+180.f,438.f),band);
    g.AttachControl(rangeControl);
    fullTrackControls.push_back(rangeControl);
    auto* title=new ITextControl(IRECT(x,540,x+184.f,562),names[band],
                                 IText(14.f,kText,"Roboto-Regular"));
    g.AttachControl(title);
    fullTrackControls.push_back(title);
    const int primaryParams[3]={starts[band],starts[band]+2,starts[band]+4};
    for(int k=0;k<3;++k) {
      const float left=x+4.f+k*59.f;
      addKnob(primaryParams[k],primaryNames[k],
              IRECT(left,565.f,left+54.f,642.f),fullTrackControls);
    }
    auto* expander = new BandExpander(
      IRECT(x+4.f,640.f,x+180.f,666.f),band,
      [expanders](int active) {
        for(int other=0;other<3;++other)
          if(other!=active && (*expanders)[other]) (*expanders)[other]->Collapse();
      });
    (*expanders)[band]=expander;
    g.AttachControl(expander);
    fullTrackControls.push_back(expander);

    auto addAdvancedShape = [&](int param,const IRECT& r,const char* label) {
      auto* control=new ResponseSelectorControl(r,param,label);
      g.AttachControl(control);
      expander->AddAdvancedControl(control,r);
    };
    const int attackParams[3]={kLowAttack,kMidAttack,kHighAttack};
    const int releaseParams[3]={kLowRelease,kMidRelease,kHighRelease};
    const int sustainParams[3]={kLowSustain,kMidSustain,kHighSustain};
    const int adsrParams[3]={attackParams[band],releaseParams[band],sustainParams[band]};
    // Keep ADSR parameters individually exposed per band. These controls are
    // opened with the clearly labelled "ADSR + SHAPES" row beneath each band.
    const char* adsrNames[3]={"ATTACK","RELEASE","SUSTAIN"};
    for(int a=0;a<3;++a) {
      const IRECT knobRect(x+2.f+a*59.f,670.f,x+56.f+a*59.f,706.f);
      auto* knob=new IVKnobControl(knobRect,adsrParams[a],adsrNames[a],KnobStyle(),false,false);
      g.AttachControl(knob);
      expander->AddAdvancedControl(knob,knobRect);
    }
    // Full-width, clearly separated response choices replace the cramped
    // three-way tabs. Each row names the control it belongs to.
    addAdvancedShape(starts[band]+1,IRECT(x+4.f,708.f,x+180.f,721.f),"SAUCE");
    addAdvancedShape(starts[band]+3,IRECT(x+4.f,723.f,x+180.f,736.f),"BOUNCE");
    addAdvancedShape(starts[band]+5,IRECT(x+4.f,738.f,x+180.f,751.f),"TAIL");
  }

  // Individual Track is the default parameter state; hide the inactive bank
  // immediately instead of waiting for the first idle callback.
  for(auto* control : fullTrackControls)
    if(control) control->Hide(true);

  // Diagnostics are a temporary overlay. They do not move or resize any
  // existing controls and remain hidden until the small LOG tab is clicked.
  auto* diagnosticsPanel=new DiagnosticsOverlayControl(IRECT(80.f,105.f,1200.f,710.f),diagnostics,std::move(presetLogProvider));
  diagnosticsControl=diagnosticsPanel;
  g.AttachControl(diagnosticsPanel);
  diagnosticsPanel->Hide(true);
  g.AttachControl(new SavePresetButtonControl(IRECT(1088.f,724.f,1214.f,752.f),std::move(savePresetCallback)));
  g.AttachControl(new DiagnosticsToggleControl(IRECT(1222.f,724.f,1272.f,752.f),diagnosticsPanel));
}
} // namespace rydm_ui
