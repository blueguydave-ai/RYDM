#include "RYDM.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"
#include "config.h"
#include "RYDMLayout.h"
#include "RYDMEditor.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <chrono>
#include <iomanip>
#include <sstream>
#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
  #include <commdlg.h>
  #include <psapi.h>
  #include <cwchar>
  #pragma comment(lib, "Psapi.lib")
  #pragma comment(lib, "Comdlg32.lib")
#endif

namespace {
inline double ClampValue(double x,double lo,double hi) { return std::max(lo,std::min(hi,x)); }
inline double DbToGain(double db) { return std::pow(10.0,db/20.0); }
inline double Smooth(double current,double target,double coeff) { return current+coeff*(target-current); }
inline double FiniteSample(double value) { return std::isfinite(value) ? value : 0.0; }
}

RYDM::RYDM(const InstanceInfo& info)
: Plugin(info,MakeConfig(kNumParams,1))
{
  GetParam(kMode)->InitEnum("Track Mode",0,{"Individual Track","Full Track"});
  GetParam(kSauce)->InitDouble("Individual Sauce",0.0,-12.0,12.0,0.1,"dB");
  GetParam(kSauceShape)->InitEnum("Individual Sauce Response",0,{"Sharp","Medium","Slow"});
  GetParam(kBounce)->InitDouble("Individual Bounce",0.0,-100.0,100.0,0.1,"%");
  GetParam(kBounceShape)->InitEnum("Individual Bounce Response",1,{"Sharp","Medium","Slow"});
  GetParam(kTail)->InitDouble("Individual Tail",0.0,-100.0,100.0,0.1,"%");
  GetParam(kTailShape)->InitEnum("Individual Tail Response",1,{"Sharp","Medium","Slow"});
  GetParam(kFrequency)->InitEnum("Individual Frequency",3,{"Low","Mid","High","All"});
  GetParam(kSaturation)->InitPercentage("Saturation",0.0,0.0,100.0);
  GetParam(kThreshold)->InitDouble("Individual Threshold",-36.0,-60.0,0.0,0.1,"dB");
  GetParam(kTension)->InitDouble("Individual Tension",0.0,-100.0,100.0,0.1,"%");
  GetParam(kLowMidCrossover)->InitDouble("Low/Mid Crossover",
    std::log(250.0/20.0)/std::log(1000.0),0.0,1.0,0.001);
  GetParam(kMidHighCrossover)->InitDouble("Mid/High Crossover",
    std::log(4000.0/20.0)/std::log(1000.0),0.0,1.0,0.001);
  const int attackParams[3]={kLowAttack,kMidAttack,kHighAttack};
  const int releaseParams[3]={kLowRelease,kMidRelease,kHighRelease};
  const int sustainParams[3]={kLowSustain,kMidSustain,kHighSustain};
  const char* envBandNames[3]={"Low","Mid","High"};
  for(int b=0;b<3;++b) {
    const std::string prefix=std::string(envBandNames[b])+" ";
    GetParam(attackParams[b])->InitDouble((prefix+"Attack").c_str(),0.12,0.1,100.0,0.01,"ms");
    GetParam(releaseParams[b])->InitDouble((prefix+"Release").c_str(),25.0,5.0,2000.0,0.1,"ms");
    GetParam(sustainParams[b])->InitDouble((prefix+"Sustain").c_str(),0.0,-24.0,12.0,0.1,"dB");
  }

  const int bandStarts[3]={kLowSauce,kMidSauce,kHighSauce};
  const char* bands[3]={"Low","Mid","High"};
  for(int b=0;b<3;++b) {
    const int p=bandStarts[b];
    GetParam(p)->InitDouble((std::string(bands[b])+" Sauce").c_str(),0.0,-12.0,12.0,0.1,"dB");
    GetParam(p+1)->InitEnum((std::string(bands[b])+" Sauce Response").c_str(),0,{"Sharp","Medium","Slow"});
    GetParam(p+2)->InitDouble((std::string(bands[b])+" Bounce").c_str(),0.0,-100.0,100.0,0.1,"%");
    GetParam(p+3)->InitEnum((std::string(bands[b])+" Bounce Response").c_str(),1,{"Sharp","Medium","Slow"});
    GetParam(p+4)->InitDouble((std::string(bands[b])+" Tail").c_str(),0.0,-100.0,100.0,0.1,"%");
    GetParam(p+5)->InitEnum((std::string(bands[b])+" Tail Response").c_str(),1,{"Sharp","Medium","Slow"});
    const int thresholdParams[3]={kLowThreshold,kMidThreshold,kHighThreshold};
    GetParam(thresholdParams[b])->InitDouble((std::string(bands[b])+" Threshold").c_str(),-36.0,-60.0,0.0,0.1,"dB");
    const int tensionParams[3]={kLowTension,kMidTension,kHighTension};
    GetParam(tensionParams[b])->InitDouble((std::string(bands[b])+" Tension").c_str(),0.0,-100.0,100.0,0.1,"%");
  }
  const int curveStarts[5]={kIndividualCurveP1X,kMasterCurveP1X,kLowCurveP1X,kMidCurveP1X,kHighCurveP1X};
  const int curveExtraStarts[5]={kIndividualCurveP4X,kMasterCurveP4X,kLowCurveP4X,kMidCurveP4X,kHighCurveP4X};
  const int curveTypeStarts[5]={kIndividualCurveType0,kMasterCurveType0,kLowCurveType0,kMidCurveType0,kHighCurveType0};
  const char* curveNames[5]={"Individual Curve","Global Curve","Low Curve","Mid Curve","High Curve"};
  const char* curveFields[10]={"Point 1 Input","Point 1 Output","Point 2 Input","Point 2 Output",
                               "Point 3 Input","Point 3 Output","Bend 1","Bend 2","Bend 3","Bend 4"};
  const double defaultCurveThreshold=rydm::TransferCurve::DbToGraph(-36.0);
  const double curveDefaults[10]={0.0,0.0,defaultCurveThreshold,defaultCurveThreshold,1.0,1.0,0.50,0.50,0.50,0.50};
  for(int c=0;c<5;++c) {
    for(int p=0;p<10;++p) {
      const std::string name=std::string(curveNames[c])+" "+curveFields[p];
      GetParam(curveStarts[c]+p)->InitDouble(name.c_str(),curveDefaults[p],0.0,1.0,0.001);
    }
    GetParam(curveExtraStarts[c])->InitDouble((std::string(curveNames[c])+" Point 4 Input").c_str(),0.78,0.0,1.0,0.001);
    GetParam(curveExtraStarts[c]+1)->InitDouble((std::string(curveNames[c])+" Point 4 Output").c_str(),0.78,0.0,1.0,0.001);
    GetParam(curveExtraStarts[c]+2)->InitDouble((std::string(curveNames[c])+" Point 5 Input").c_str(),0.90,0.0,1.0,0.001);
    GetParam(curveExtraStarts[c]+3)->InitDouble((std::string(curveNames[c])+" Point 5 Output").c_str(),0.90,0.0,1.0,0.001);
    for(int segment=0;segment<4;++segment) {
      const std::string typeName=std::string(curveNames[c])+" Segment "+
        std::to_string(segment+1)+" Type";
      GetParam(curveTypeStarts[c]+segment)->InitEnum(typeName.c_str(),0,
        {"SINGLE","DOUBLE","HOLD","STAIRS","SMOOTH STAIRS"});
    }
  }

  for(int p=0;p<kNumParams;++p) mSmooth[p]=GetParam(p)->Value();

#if IPLUG_EDITOR
  mMakeGraphicsFunc = [&]() {
    return MakeGraphics(*this, rydm_ui::kWidth, rydm_ui::kHeight, 30,
                        GetScaleForScreen(rydm_ui::kWidth, rydm_ui::kHeight));
  };
  mLayoutFunc = [&](IGraphics* g) {
    // LayoutUI may run again after an editor recreation. Never retain controls
    // owned by a previous IGraphics instance.
    mReactorControl=nullptr;
    mDiagnosticsControl=nullptr;
    mIndividualControls.clear();
    mFullTrackControls.clear();
    rydm_ui::AttachEditor(*g, mReactorControl, mInputWave.data(), mOutputWave.data(),
                          &mWaveWrite, mCurvePeakDb.data(), &mOutputPeakDb, &mDiagnostics,
                          [this]() { SavePresetCapture(); },
                          [this]() { return ReadPresetCaptureLog(); },
                          mDiagnosticsControl, mIndividualControls, mFullTrackControls);
    mLastUIMode=-1;
  };
#endif
}

void RYDM::OnReset()
{
  Plugin::OnReset();
  for(auto& split : mBandSplit) split = RYDMThreeBandSplitter{};
  for(auto& band : mBandDynamics) band = rydm::BandDynamics{};
  for(auto& curve : mBandCurve) curve.Reset();
  mIndividualCurve.Reset();
  mMasterCurve.Reset();
  mSaturator = RYDMChilliSaturator{};
  mLimiter = RYDMLookaheadLimiter{};
  for(auto& v : mInputWave) v.store(0.0f,std::memory_order_relaxed);
  for(auto& v : mOutputWave) v.store(0.0f,std::memory_order_relaxed);
  for(auto& v : mCurvePeakDb) v.store(-96.0f,std::memory_order_relaxed);
  mOutputPeakDb.store(-96.0f,std::memory_order_relaxed);
  mWaveWrite.store(0,std::memory_order_relaxed);
  mWaveDecimator=0;
  mProfileDecimator=0;
}

void RYDM::OnIdle()
{
#if IPLUG_EDITOR
  // Host-process memory is sampled on the UI thread only (never in the audio callback).
  const auto memoryNow=std::chrono::steady_clock::now();
  if(mLastMemorySample.time_since_epoch().count()==0 ||
     memoryNow-mLastMemorySample>=std::chrono::seconds(1)) {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX memoryInfo{};
    memoryInfo.cb=sizeof(memoryInfo);
    if(GetProcessMemoryInfo(GetCurrentProcess(),
       reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&memoryInfo),sizeof(memoryInfo))) {
      constexpr double kBytesPerMB=1024.0*1024.0;
      mDiagnostics.workingSetMB.store(
        static_cast<float>(static_cast<double>(memoryInfo.WorkingSetSize)/kBytesPerMB),
        std::memory_order_relaxed);
      mDiagnostics.privateMB.store(
        static_cast<float>(static_cast<double>(memoryInfo.PrivateUsage)/kBytesPerMB),
        std::memory_order_relaxed);
    }
#endif
    mLastMemorySample=memoryNow;
  }
  // IGraphics owns the controls. Once its window closes, all stored control
  // pointers are invalid and must never be dereferenced.
  if(!GetUI()) {
    mReactorControl=nullptr;
    mDiagnosticsControl=nullptr;
    mIndividualControls.clear();
    mFullTrackControls.clear();
    mLastUIMode=-1;
    return;
  }
  const int mode=GetParam(kMode)->Int();
  if(mode!=mLastUIMode) {
    const bool full=(mode==1);
    for(auto* c:mIndividualControls) if(c) { c->Hide(full); c->SetDirty(false); }
    for(auto* c:mFullTrackControls) if(c) { c->Hide(!full); c->SetDirty(false); }
    mLastUIMode=mode;
  }
  // Audio meters and waveforms are fed by atomics on the audio thread.
  // Redraw every idle tick so they animate continuously without knob input.
  for(auto* c:mIndividualControls) if(c) c->SetDirty(false);
  for(auto* c:mFullTrackControls) if(c) c->SetDirty(false);
  if(mReactorControl) mReactorControl->SetDirty(false);
  if(mDiagnosticsControl) mDiagnosticsControl->SetDirty(false);
#endif
}


void RYDM::SavePresetCapture()
{
#ifdef _WIN32
  wchar_t appData[MAX_PATH]{};
  const DWORD appDataLength=GetEnvironmentVariableW(L"APPDATA",appData,MAX_PATH);
  if(appDataLength==0 || appDataLength>=MAX_PATH) {
    MessageBoxW(nullptr,L"RYDM could not locate your Windows AppData folder.",L"RYDM Preset Capture",MB_OK|MB_ICONERROR);
    return;
  }

  wchar_t folder[MAX_PATH]{};
  if(swprintf_s(folder,MAX_PATH,L"%s\\RYDM\\PresetCaptures",appData)<0) {
    MessageBoxW(nullptr,L"RYDM could not prepare the preset folder.",L"RYDM Preset Capture",MB_OK|MB_ICONERROR);
    return;
  }
  wchar_t root[MAX_PATH]{};
  swprintf_s(root,MAX_PATH,L"%s\\RYDM",appData);
  CreateDirectoryW(root,nullptr);
  CreateDirectoryW(folder,nullptr);

  wchar_t selectedPath[MAX_PATH]=L"New Preset.ryp";
  OPENFILENAMEW dialog{};
  dialog.lStructSize=sizeof(dialog);
  dialog.hwndOwner=nullptr;
  dialog.lpstrFilter=L"RYDM Preset Capture (*.ryp)\0*.ryp\0All Files (*.*)\0*.*\0\0";
  dialog.lpstrFile=selectedPath;
  dialog.nMaxFile=MAX_PATH;
  dialog.lpstrInitialDir=folder;
  dialog.lpstrTitle=L"Name this RYDM preset capture";
  dialog.lpstrDefExt=L"ryp";
  dialog.Flags=OFN_PATHMUSTEXIST|OFN_OVERWRITEPROMPT|OFN_NOCHANGEDIR;
  if(!GetSaveFileNameW(&dialog)) return;

  wchar_t presetName[MAX_PATH]{};
  const wchar_t* base=std::wcsrchr(selectedPath,L'\\');
  base=base?base+1:selectedPath;
  wcsncpy_s(presetName,MAX_PATH,base,_TRUNCATE);
  wchar_t* extension=std::wcsrchr(presetName,L'.');
  if(extension) *extension=L'\0';

  const int utf8Length=WideCharToMultiByte(CP_UTF8,0,presetName,-1,nullptr,0,nullptr,nullptr);
  std::string utf8Name;
  if(utf8Length>1) {
    utf8Name.resize(static_cast<size_t>(utf8Length));
    WideCharToMultiByte(CP_UTF8,0,presetName,-1,utf8Name.data(),utf8Length,nullptr,nullptr);
    utf8Name.resize(static_cast<size_t>(utf8Length-1));
  }
  if(utf8Name.empty()) utf8Name="Unnamed Preset";

  SYSTEMTIME now{};
  GetLocalTime(&now);
  std::ostringstream capture;
  capture << "RYDM PRESET CAPTURE\r\n"
          << "Name: " << utf8Name << "\r\n"
          << "Captured: " << now.wYear << "-"
          << std::setfill('0') << std::setw(2) << now.wMonth << "-"
          << std::setw(2) << now.wDay << " "
          << std::setw(2) << now.wHour << ":"
          << std::setw(2) << now.wMinute << ":"
          << std::setw(2) << now.wSecond << "\r\n"
          << "Plugin version: " << PLUG_VERSION_STR << "\r\n"
          << "Parameter count: " << kNumParams << "\r\n"
          << "All values below are the exact host parameter values at capture time.\r\n"
          << "PARAMETERS (index | parameter name | raw value | displayed value)\r\n";
  capture << std::setprecision(12);
  for(int p=0;p<kNumParams;++p) {
    WDL_String display;
    GetParam(p)->GetDisplayWithLabel(display);
    capture << "PARAM[" << p << "] | " << GetParam(p)->GetName()
            << " | " << GetParam(p)->Value()
            << " | " << display.Get() << "\r\n";
  }
  capture << "END PRESET CAPTURE\r\n\r\n";
  const std::string data=capture.str();

  HANDLE presetFile=CreateFileW(selectedPath,GENERIC_WRITE,FILE_SHARE_READ,nullptr,
                                CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(presetFile==INVALID_HANDLE_VALUE) {
    MessageBoxW(nullptr,L"RYDM could not write this preset capture file.",L"RYDM Preset Capture",MB_OK|MB_ICONERROR);
    return;
  }
  DWORD written=0;
  const BOOL presetWritten=WriteFile(presetFile,data.data(),static_cast<DWORD>(data.size()),&written,nullptr);
  CloseHandle(presetFile);
  if(!presetWritten || written!=data.size()) {
    MessageBoxW(nullptr,L"The preset file could not be written completely.",L"RYDM Preset Capture",MB_OK|MB_ICONERROR);
    return;
  }

  wchar_t logPath[MAX_PATH]{};
  swprintf_s(logPath,MAX_PATH,L"%s\\Preset Captures.log",folder);
  HANDLE logFile=CreateFileW(logPath,FILE_APPEND_DATA,FILE_SHARE_READ,nullptr,
                             OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(logFile==INVALID_HANDLE_VALUE) {
    MessageBoxW(nullptr,L"The preset file was saved, but RYDM could not update the combined capture log.",L"RYDM Preset Capture",MB_OK|MB_ICONWARNING);
    return;
  }
  written=0;
  const BOOL logWritten=WriteFile(logFile,data.data(),static_cast<DWORD>(data.size()),&written,nullptr);
  CloseHandle(logFile);
  if(!logWritten || written!=data.size()) {
    MessageBoxW(nullptr,L"The preset file was saved, but the combined capture log could not be completed.",L"RYDM Preset Capture",MB_OK|MB_ICONWARNING);
    return;
  }
  MessageBoxW(nullptr,L"Preset settings captured successfully. You can save more presets, then use LOG > COPY LOG to copy the complete collection.",L"RYDM Preset Capture",MB_OK|MB_ICONINFORMATION);
#endif
}

std::string RYDM::ReadPresetCaptureLog() const
{
#ifdef _WIN32
  wchar_t appData[MAX_PATH]{};
  const DWORD length=GetEnvironmentVariableW(L"APPDATA",appData,MAX_PATH);
  if(length==0 || length>=MAX_PATH) return {};
  wchar_t path[MAX_PATH]{};
  wchar_t folder[MAX_PATH]{};
  if(swprintf_s(folder,MAX_PATH,L"%s\\RYDM\\PresetCaptures",appData)<0) return {};
  if(swprintf_s(path,MAX_PATH,L"%s\\Preset Captures.log",folder)<0) return {};
  HANDLE file=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,
                          OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
  if(file==INVALID_HANDLE_VALUE) return {};
  LARGE_INTEGER size{};
  if(!GetFileSizeEx(file,&size) || size.QuadPart<=0 || size.QuadPart>64LL*1024LL*1024LL) {
    CloseHandle(file);
    return {};
  }
  std::string contents(static_cast<size_t>(size.QuadPart),'\0');
  DWORD read=0;
  const BOOL ok=ReadFile(file,contents.data(),static_cast<DWORD>(contents.size()),&read,nullptr);
  CloseHandle(file);
  if(!ok) return {};
  contents.resize(read);
  return contents;
#else
  return {};
#endif
}

#if IPLUG_DSP
void RYDM::ProcessBlock(sample** inputs,sample** outputs,int nFrames)
{
  const auto blockStart=std::chrono::steady_clock::now();
  const int nInChans=std::min(NInChansConnected(),2);
  const int nOutChans=std::min(NOutChansConnected(),2);
  const double sr=GetSampleRate();
  if(nFrames<=0||nOutChans<=0) return;
  if(!std::isfinite(sr)||sr<=0.0||nInChans<=0) {
    for(int c=0;c<nOutChans;++c)
      std::fill(outputs[c],outputs[c]+nFrames,static_cast<sample>(0));
    return;
  }

  double target[kNumParams];
  for(int p=0;p<kNumParams;++p) {
    const double value=GetParam(p)->Value();
    target[p]=std::isfinite(value)?value:mSmooth[p];
  }
  const double paramBlockCoeff=1.0-std::exp(-static_cast<double>(nFrames)/(0.012*sr));
  const double limiterRelease=1.0-std::exp(-1.0/(0.080*sr));
  // Keep the output path transparent below digital full scale. The
  // previous fixed -1 dB ceiling shaved every peak above -1 dBFS even when
  // the user had not asked for limiting.
  const double ceiling=DbToGain(0.0);
  const unsigned waveStride=static_cast<unsigned>(std::max(1.0,std::round(sr/1500.0)));
  // Crossover movement is smoothed once per block; coefficient calculation
  // stays out of the per-sample loop.
  const double crossoverCoeff=paramBlockCoeff;
  // Smooth host parameters once per callback using the mathematically
  // equivalent block coefficient, rather than iterating every parameter for
  // every audio sample. This materially reduces tiny-block CPU overhead.
  for(int p=0;p<kNumParams;++p) {
    if(p==kLowMidCrossover || p==kMidHighCrossover) continue;
    const bool discrete=p==kMode || p==kSauceShape || p==kBounceShape ||
      p==kTailShape || p==kFrequency ||
      p==kLowSauceShape || p==kLowBounceShape || p==kLowTailShape ||
      p==kMidSauceShape || p==kMidBounceShape || p==kMidTailShape ||
      p==kHighSauceShape || p==kHighBounceShape || p==kHighTailShape ||
      (p>=kIndividualCurveType0 && p<=kHighCurveType3);
    if(discrete) mSmooth[p]=target[p];
    else mSmooth[p]=Smooth(mSmooth[p],target[p],paramBlockCoeff);
  }
  mSmooth[kLowMidCrossover]=Smooth(mSmooth[kLowMidCrossover],target[kLowMidCrossover],crossoverCoeff);
  mSmooth[kMidHighCrossover]=Smooth(mSmooth[kMidHighCrossover],target[kMidHighCrossover],crossoverCoeff);
  double lowMidHz=20.0*std::pow(1000.0,mSmooth[kLowMidCrossover]);
  double midHighHz=20.0*std::pow(1000.0,mSmooth[kMidHighCrossover]);
  lowMidHz=ClampValue(lowMidHz,25.0,7000.0);
  midHighHz=ClampValue(midHighHz,std::max(80.0,lowMidHz*1.35),18000.0);
  for(auto& splitter:mBandSplit) splitter.SetCutoffs(sr,lowMidHz,midHighHz);
  const int bandStarts[3]={kLowSauce,kMidSauce,kHighSauce};
  const int curveStarts[5]={kIndividualCurveP1X,kMasterCurveP1X,kLowCurveP1X,kMidCurveP1X,kHighCurveP1X};
  const int curveExtraStarts[5]={kIndividualCurveP4X,kMasterCurveP4X,kLowCurveP4X,kMidCurveP4X,kHighCurveP4X};
  const int curveTypeStarts[5]={kIndividualCurveType0,kMasterCurveType0,kLowCurveType0,kMidCurveType0,kHighCurveType0};
  auto readCurveControls=[&](int bank,double* values) {
    for(int i=0;i<6;++i) values[i]=mSmooth[curveStarts[bank]+i];
    for(int i=0;i<4;++i) values[6+i]=mSmooth[curveStarts[bank]+6+i];
    for(int i=0;i<4;++i) values[10+i]=mSmooth[curveExtraStarts[bank]+i];
    for(int i=0;i<4;++i) values[14+i]=mSmooth[curveTypeStarts[bank]+i];
  };
  auto readCurve=[&](int bank,double* values) {
    double controls[rydm::TransferCurve::kParameterCount]{};
    readCurveControls(bank,controls);
    rydm::TransferCurve::PackControlValues(controls,values);
  };

  // The IIR crossover bank is magnitude-complementary but has a spread
  // impulse response. Keep the original waveform untouched whenever every
  // active band stage is mathematically neutral; still run the splitters and
  // detectors below so their state is warm if the user enables processing.
  const bool fullTrackMode=mSmooth[kMode]>=0.5;
  bool bypassNeutralBandPath=true;
  if(!fullTrackMode) {
    bypassNeutralBandPath=
      std::abs(mSmooth[kSauce])<1.0e-9 &&
      std::abs(mSmooth[kBounce])<1.0e-9 &&
      std::abs(mSmooth[kTail])<1.0e-9;
  } else {
    const int sustainParams[3]={kLowSustain,kMidSustain,kHighSustain};
    for(int b=0;b<3 && bypassNeutralBandPath;++b) {
      const int p=bandStarts[b];
      if(std::abs(mSmooth[p])>1.0e-9 ||
         std::abs(mSmooth[p+2])>1.0e-9 ||
         std::abs(mSmooth[p+4])>1.0e-9 ||
         std::abs(mSmooth[sustainParams[b]])>1.0e-9) {
        bypassNeutralBandPath=false;
        break;
      }
      double curveParams[rydm::TransferCurve::kParameterCount]{};
      readCurve(2+b,curveParams);
      if(!rydm::TransferCurve::IsIdentity(curveParams))
        bypassNeutralBandPath=false;
    }
  }
  double dry[2]={},wet[2]={},delayedWet[2]={},limited[2]={};
  double bandL[3]={},bandR[3]={},bandInputPeak[3]={},bandOutputPeak[3]={};
  double bandPostEnvelopePeak[3]={},bandEnvelopeGainLast[3]={1.0,1.0,1.0};
  double bandCurveGainLast[3]={1.0,1.0,1.0};
  double blockInputPeak=0.0,blockOutputPeak=0.0,blockLimiterMinGain=1.0;
  double saturationInputPeak=0.0,saturationOutputPeak=0.0,preLimiterPeak=0.0;
  uint64_t blockNonFinite=0,blockOverCeiling=0;
  double stageNs[4]={}; uint64_t profiledSamples=0;
  mDiagnostics.sampleRate.store(static_cast<float>(sr),std::memory_order_relaxed);
  mDiagnostics.blockFrames.store(static_cast<unsigned>(nFrames),std::memory_order_relaxed);
  mDiagnostics.inputChannels.store(static_cast<unsigned>(nInChans),std::memory_order_relaxed);
  mDiagnostics.outputChannels.store(static_cast<unsigned>(nOutChans),std::memory_order_relaxed);

  // Meter ballistics are display-only: smooth both attack and release so
  // the graph marker reads as a stable level envelope, never as audio roughness.
  const float meterAttack=static_cast<float>(1.0-std::exp(-1.0/(0.035*sr)));
  const float meterRelease=static_cast<float>(1.0-std::exp(-1.0/(0.180*sr)));
  auto updatePeak=[&](int index,double magnitude) {
    const float targetDb=static_cast<float>(20.0*std::log10(std::max(magnitude,1.0e-12)));
    float displayed=mCurvePeakDb[static_cast<size_t>(index)].load(std::memory_order_relaxed);
    const float coeff=targetDb>displayed?meterAttack:meterRelease;
    displayed+=coeff*(targetDb-displayed);
    mCurvePeakDb[static_cast<size_t>(index)].store(displayed,std::memory_order_relaxed);
  };

  for(int s=0;s<nFrames;++s) {
    // Persistent decimation samples one frame across callback boundaries,
    // including hosts that deliver unusually small audio blocks.
    const bool profileSample=(mProfileDecimator++ & 1023u)==0u;
    auto stageStart=std::chrono::steady_clock::time_point{};
    if(profileSample) stageStart=std::chrono::steady_clock::now();
    const bool fullTrack=mSmooth[kMode]>=0.5;
    const int frequency=static_cast<int>(ClampValue(std::round(mSmooth[kFrequency]),0.0,3.0));
    const double saturation=ClampValue(mSmooth[kSaturation]/100.0,0.0,1.0);
    const double drive=1.0+9.0*saturation;

    // Explicit channel mapping: mono is duplicated to stereo; stereo-to-mono
    // is averaged defensively even though it is not a declared primary layout.
    if(nInChans==1 && nOutChans==2) {
      const double raw=static_cast<double>(inputs[0][s]);
      if(!std::isfinite(raw)) ++blockNonFinite;
      dry[0]=dry[1]=FiniteSample(raw);
    } else if(nInChans==2 && nOutChans==1) {
      const double rawL=static_cast<double>(inputs[0][s]);
      const double rawR=static_cast<double>(inputs[1][s]);
      if(!std::isfinite(rawL)) ++blockNonFinite;
      if(!std::isfinite(rawR)) ++blockNonFinite;
      dry[0]=0.5*(FiniteSample(rawL)+FiniteSample(rawR));
      dry[1]=dry[0];
    } else {
      for(int c=0;c<nOutChans;++c) {
        const double raw=static_cast<double>(inputs[std::min(c,nInChans-1)][s]);
        if(!std::isfinite(raw)) ++blockNonFinite;
        dry[c]=FiniteSample(raw);
      }
    }

    for(int c=0;c<nOutChans;++c) {
      blockInputPeak=std::max(blockInputPeak,std::abs(dry[c]));
      double low=0.0,mid=0.0,high=0.0;
      mBandSplit[c].Process(dry[c],sr,low,mid,high);
      if(c==0) { bandL[0]=low;bandL[1]=mid;bandL[2]=high; }
      else { bandR[0]=low;bandR[1]=mid;bandR[2]=high; }
    }
    if(nOutChans==1) { bandR[0]=bandL[0];bandR[1]=bandL[1];bandR[2]=bandL[2]; }
    if(profileSample) { const auto t=std::chrono::steady_clock::now(); stageNs[0]+=std::chrono::duration<double,std::nano>(t-stageStart).count(); stageStart=t; }

    double linked[3]={};
    for(int b=0;b<3;++b) { linked[b]=std::max(std::abs(bandL[b]),std::abs(bandR[b])); bandInputPeak[b]=std::max(bandInputPeak[b],linked[b]); }
    double gains[3]={1.0,1.0,1.0};
    bool transientActiveAny=false;
    const int compressorAttackParams[3]={kLowAttack,kMidAttack,kHighAttack};
    const int compressorReleaseParams[3]={kLowRelease,kMidRelease,kHighRelease};
    double compressorAttackMs=0.12,compressorReleaseMs=25.0;
    if(fullTrack || frequency==3) {
      compressorAttackMs=(mSmooth[kLowAttack]+mSmooth[kMidAttack]+mSmooth[kHighAttack])/3.0;
      compressorReleaseMs=(mSmooth[kLowRelease]+mSmooth[kMidRelease]+mSmooth[kHighRelease])/3.0;
    } else {
      compressorAttackMs=mSmooth[compressorAttackParams[frequency]];
      compressorReleaseMs=mSmooth[compressorReleaseParams[frequency]];
    }
    for(int b=0;b<3;++b) {
      double sauce,bounce,tail,thresholdDb; int sauceShape,bounceShape,tailShape;
      if(fullTrack) {
        const int p=bandStarts[b];
        sauce=mSmooth[p];sauceShape=static_cast<int>(std::round(mSmooth[p+1]));
        bounce=mSmooth[p+2];bounceShape=static_cast<int>(std::round(mSmooth[p+3]));
        tail=mSmooth[p+4];tailShape=static_cast<int>(std::round(mSmooth[p+5]));
        const int thresholdParams[3]={kLowThreshold,kMidThreshold,kHighThreshold};
        thresholdDb=mSmooth[thresholdParams[b]];
      } else {
        sauce=mSmooth[kSauce];sauceShape=static_cast<int>(std::round(mSmooth[kSauceShape]));
        bounce=mSmooth[kBounce];bounceShape=static_cast<int>(std::round(mSmooth[kBounceShape]));
        tail=mSmooth[kTail];tailShape=static_cast<int>(std::round(mSmooth[kTailShape]));
        thresholdDb=mSmooth[kThreshold];
      }
      const bool selected=fullTrack||frequency==3||frequency==b;
      const int attackParams[3]={kLowAttack,kMidAttack,kHighAttack};
      const int releaseParams[3]={kLowRelease,kMidRelease,kHighRelease};
      const int sustainParams[3]={kLowSustain,kMidSustain,kHighSustain};
      const double envelopeAttack=fullTrack?mSmooth[attackParams[b]]:0.12;
      const double envelopeRelease=fullTrack?mSmooth[releaseParams[b]]:25.0;
      const double curveAttack=mSmooth[attackParams[b]];
      const double curveRelease=mSmooth[releaseParams[b]];
      const double envelopeSustain=fullTrack?mSmooth[sustainParams[b]]:0.0;
      const double bandGain=mBandDynamics[b].Process(1.0,linked[b],sr,sauce,sauceShape,bounce,bounceShape,tail,tailShape,
        thresholdDb,envelopeAttack,envelopeRelease,envelopeSustain);
      const bool bandTransientActive=mBandDynamics[b].TransientActive();
      if(selected && bandTransientActive) transientActiveAny=true;
      gains[b]=selected?bandGain:1.0;
      bandEnvelopeGainLast[b]=gains[b];

      // Keep every band curve's detector warm even while its mode is hidden.
      // This prevents stale envelope/gain state when switching track modes.
      const double processedL=bandL[b]*gains[b];
      const double processedR=bandR[b]*gains[b];
      const double processedLinked=std::max(std::abs(processedL),std::abs(processedR));
      bandPostEnvelopePeak[b]=std::max(bandPostEnvelopePeak[b],processedLinked);
      double curveParams[rydm::TransferCurve::kParameterCount]{};
      readCurve(2+b,curveParams);
      const double curveGain=mBandCurve[b].Process(processedLinked,sr,curveParams,
        curveAttack,curveRelease,bandTransientActive);
      bandCurveGainLast[b]=curveGain;
      bandOutputPeak[b]=std::max(bandOutputPeak[b],processedLinked*curveGain);

      if(fullTrack && selected) {
        updatePeak(2+b,processedLinked);
        bandL[b]=processedL*curveGain;
        bandR[b]=processedR*curveGain;
        gains[b]=1.0;
      }
    }
    if(profileSample) { const auto t=std::chrono::steady_clock::now(); stageNs[1]+=std::chrono::duration<double,std::nano>(t-stageStart).count(); stageStart=t; }
    for(int c=0;c<nOutChans;++c) {
      const double low=(c==0?bandL[0]:bandR[0])*gains[0];
      const double mid=(c==0?bandL[1]:bandR[1])*gains[1];
      const double high=(c==0?bandL[2]:bandR[2])*gains[2];
      wet[c]=bypassNeutralBandPath?dry[c]:(low+mid+high);
    }
    // The master curve follows the summed, saturated signal. In Individual
    // mode it shapes the selected-frequency result; in Full Track mode it is
    // the final stage after the three independent band curves.
    for(int c=0;c<nOutChans;++c)
      saturationInputPeak=std::max(saturationInputPeak,std::abs(wet[c]));
    mSaturator.ProcessFrame(wet,nOutChans,drive,saturation>1.0e-5,delayedWet);
    for(int c=0;c<nOutChans;++c)
      saturationOutputPeak=std::max(saturationOutputPeak,std::abs(delayedWet[c]));
    const double linkedWet=std::max(std::abs(delayedWet[0]),
                                    nOutChans>1?std::abs(delayedWet[1]):0.0);
    updatePeak(fullTrack?1:0,linkedWet);
    double individualCurve[rydm::TransferCurve::kParameterCount]{};
    double masterCurve[rydm::TransferCurve::kParameterCount]{};
    readCurve(0,individualCurve);
    readCurve(1,masterCurve);

    // Both envelope banks follow the live signal continuously. The selected
    // mode only chooses which already-current gain is applied to the audio.
    const double individualGain=mIndividualCurve.Process(linkedWet,sr,individualCurve,
      compressorAttackMs,compressorReleaseMs,transientActiveAny);
    const double masterGain=mMasterCurve.Process(linkedWet,sr,masterCurve,
      compressorAttackMs,compressorReleaseMs,transientActiveAny);
    const double overallGain=fullTrack?masterGain:individualGain;
    for(int c=0;c<nOutChans;++c) {
      delayedWet[c]*=overallGain;
      preLimiterPeak=std::max(preLimiterPeak,std::abs(delayedWet[c]));
    }
    if(profileSample) { const auto t=std::chrono::steady_clock::now(); stageNs[2]+=std::chrono::duration<double,std::nano>(t-stageStart).count(); stageStart=t; }
    mLimiter.ProcessFrame(delayedWet,nOutChans,ceiling,limiterRelease,limited);
    blockLimiterMinGain=std::min(blockLimiterMinGain,mLimiter.Gain());
    // Measure the exact sample values handed to the host (after conversion
    // to the plugin's output sample type), not the higher-precision temporary.
    double actualOutputPeak=0.0;
    for(int c=0;c<nOutChans;++c) {
      if(!std::isfinite(limited[c])) ++blockNonFinite;
      outputs[c][s]=static_cast<sample>(limited[c]);
      const double actualSample=static_cast<double>(outputs[c][s]);
      if(std::abs(actualSample)>=0.9999) ++blockOverCeiling;
      blockOutputPeak=std::max(blockOutputPeak,std::abs(actualSample));
      actualOutputPeak=std::max(actualOutputPeak,
        std::abs(static_cast<double>(outputs[c][s])));
    }
    const float actualOutputDb=static_cast<float>(20.0*std::log10(std::max(actualOutputPeak,1.0e-12)));
    float displayedOutputDb=mOutputPeakDb.load(std::memory_order_relaxed);
    const float outputMeterCoeff=actualOutputDb>displayedOutputDb?meterAttack:meterRelease;
    displayedOutputDb+=outputMeterCoeff*(actualOutputDb-displayedOutputDb);
    mOutputPeakDb.store(displayedOutputDb,std::memory_order_relaxed);

    if((mWaveDecimator++ % waveStride)==0u) {
      const unsigned wi=mWaveWrite.load(std::memory_order_relaxed)%RYDMReactor::kSamples;
      mInputWave[wi].store(static_cast<float>(dry[0]),std::memory_order_relaxed);
      mOutputWave[wi].store(static_cast<float>(limited[0]),std::memory_order_relaxed);
      mWaveWrite.store(wi+1,std::memory_order_relaxed);
    }
    if(profileSample) { const auto t=std::chrono::steady_clock::now(); stageNs[3]+=std::chrono::duration<double,std::nano>(t-stageStart).count(); ++profiledSamples; }
  }

  if(profiledSamples>0) for(int stage=0;stage<4;++stage) {
    const float us=static_cast<float>(stageNs[stage]/static_cast<double>(profiledSamples)/1000.0);
    mDiagnostics.stageUsPerSample[stage].store(us,std::memory_order_relaxed);
    mDiagnostics.stageRealtimePercent[stage].store(static_cast<float>(100.0*us*sr/1000000.0),std::memory_order_relaxed);
  }
  mDiagnostics.mode.store(mSmooth[kMode]>=0.5?1u:0u,std::memory_order_relaxed);
  mDiagnostics.lowMidCrossoverHz.store(static_cast<float>(lowMidHz),std::memory_order_relaxed);
  mDiagnostics.midHighCrossoverHz.store(static_cast<float>(midHighHz),std::memory_order_relaxed);
  mDiagnostics.saturationPercent.store(static_cast<float>(mSmooth[kSaturation]),std::memory_order_relaxed);
  mDiagnostics.sauceSettingDb.store(static_cast<float>(mSmooth[kSauce]),std::memory_order_relaxed);
  mDiagnostics.bounceSetting.store(static_cast<float>(mSmooth[kBounce]),std::memory_order_relaxed);
  mDiagnostics.tailSetting.store(static_cast<float>(mSmooth[kTail]),std::memory_order_relaxed);
  const int individualInputParams[7]={kSauce,kSauceShape,kBounce,kBounceShape,kTail,kTailShape,kThreshold};
  for(int v=0;v<7;++v) mDiagnostics.individualControlInputs[v].store(
    static_cast<float>(mSmooth[individualInputParams[v]]),std::memory_order_relaxed);
  const int thresholdInputParams[3]={kLowThreshold,kMidThreshold,kHighThreshold};
  for(int b=0;b<3;++b) {
    const int p=bandStarts[b];
    const int attackParams[3]={kLowAttack,kMidAttack,kHighAttack};
    const int releaseParams[3]={kLowRelease,kMidRelease,kHighRelease};
    const int sustainParams[3]={kLowSustain,kMidSustain,kHighSustain};
    const int indices[10]={p,p+1,p+2,p+3,p+4,p+5,thresholdInputParams[b],attackParams[b],releaseParams[b],sustainParams[b]};
    for(int v=0;v<10;++v) mDiagnostics.bandControlInputs[b][v].store(
      static_cast<float>(mSmooth[indices[v]]),std::memory_order_relaxed);
  }
  for(int bank=0;bank<5;++bank) {
    double curveValues[18]{};
    readCurveControls(bank,curveValues);
    for(int v=0;v<18;++v) mDiagnostics.curveControlInputs[bank][v].store(
      static_cast<float>(curveValues[v]),std::memory_order_relaxed);
  }
  for(int b=0;b<3;++b) {
    const auto& d=mBandDynamics[b]; const auto& c=mBandCurve[b];
    mDiagnostics.bandInputPeak[b].store(static_cast<float>(bandInputPeak[b]),std::memory_order_relaxed);
    mDiagnostics.bandPostEnvelopePeak[b].store(static_cast<float>(bandPostEnvelopePeak[b]),std::memory_order_relaxed);
    mDiagnostics.bandOutputPeak[b].store(static_cast<float>(bandOutputPeak[b]),std::memory_order_relaxed);
    mDiagnostics.bandEnvelopeGain[b].store(static_cast<float>(bandEnvelopeGainLast[b]),std::memory_order_relaxed);
    mDiagnostics.bandCurveGain[b].store(static_cast<float>(bandCurveGainLast[b]),std::memory_order_relaxed);
    mDiagnostics.bandCombinedGain[b].store(static_cast<float>(bandEnvelopeGainLast[b]*bandCurveGainLast[b]),std::memory_order_relaxed);
    mDiagnostics.bandFastEnv[b].store(static_cast<float>(d.FastEnvelope()),std::memory_order_relaxed);
    mDiagnostics.bandSlowEnv[b].store(static_cast<float>(d.SlowEnvelope()),std::memory_order_relaxed);
    mDiagnostics.bandDetectedPeak[b].store(static_cast<float>(d.DetectedPeak()),std::memory_order_relaxed);
    mDiagnostics.bandTransientMask[b].store(static_cast<float>(d.TransientMask()),std::memory_order_relaxed);
    mDiagnostics.bandThresholdWeight[b].store(static_cast<float>(d.ThresholdWeight()),std::memory_order_relaxed);
    mDiagnostics.bandSauceGain[b].store(static_cast<float>(d.SauceGain()),std::memory_order_relaxed);
    mDiagnostics.bandReleaseGain[b].store(static_cast<float>(d.TailGain()),std::memory_order_relaxed);
    mDiagnostics.bandSustainGain[b].store(static_cast<float>(d.SustainGain()),std::memory_order_relaxed);
    mDiagnostics.bandSustainWeight[b].store(static_cast<float>(d.SustainWeight()),std::memory_order_relaxed);
    mDiagnostics.bandTailMask[b].store(static_cast<float>(d.TailMask()),std::memory_order_relaxed);
    mDiagnostics.bandTailAgeMs[b].store(static_cast<float>(1000.0*d.TailAgeSamples()/sr),std::memory_order_relaxed);
    mDiagnostics.bandCurveDetectorDb[b].store(static_cast<float>(c.DetectorLevelDb()),std::memory_order_relaxed);
    mDiagnostics.bandCurveInputDb[b].store(static_cast<float>(rydm::TransferCurve::GraphToDb(c.CurveInputPosition())),std::memory_order_relaxed);
    mDiagnostics.bandCurveOutputDb[b].store(static_cast<float>(rydm::TransferCurve::GraphToDb(c.CurveOutputPosition())),std::memory_order_relaxed);
    mDiagnostics.bandCurveRequestedGainDb[b].store(static_cast<float>(c.RequestedGainDb()),std::memory_order_relaxed);
    mDiagnostics.bandCurveAppliedGainDb[b].store(static_cast<float>(c.AppliedGainDb()),std::memory_order_relaxed);
    mDiagnostics.bandTransientCount[b].store(d.TransientCount(),std::memory_order_relaxed);
    mDiagnostics.bandTailActive[b].store(d.TailActive()?1u:0u,std::memory_order_relaxed);
    mDiagnostics.bandGateActive[b].store(c.GateActive()?1u:0u,std::memory_order_relaxed);
  }
  auto storeCurve=[&](const rydm::DynamicTransferCurve& c,std::atomic<float>& detector,
    std::atomic<float>& input,std::atomic<float>& output,std::atomic<float>& requested,std::atomic<float>& applied) {
    detector.store(static_cast<float>(c.DetectorLevelDb()),std::memory_order_relaxed);
    input.store(static_cast<float>(rydm::TransferCurve::GraphToDb(c.CurveInputPosition())),std::memory_order_relaxed);
    output.store(static_cast<float>(rydm::TransferCurve::GraphToDb(c.CurveOutputPosition())),std::memory_order_relaxed);
    requested.store(static_cast<float>(c.RequestedGainDb()),std::memory_order_relaxed);
    applied.store(static_cast<float>(c.AppliedGainDb()),std::memory_order_relaxed);
  };
  storeCurve(mIndividualCurve,mDiagnostics.individualDetectorDb,mDiagnostics.individualCurveInputDb,
    mDiagnostics.individualCurveOutputDb,mDiagnostics.individualRequestedGainDb,mDiagnostics.individualAppliedGainDb);
  storeCurve(mMasterCurve,mDiagnostics.masterDetectorDb,mDiagnostics.masterCurveInputDb,
    mDiagnostics.masterCurveOutputDb,mDiagnostics.masterRequestedGainDb,mDiagnostics.masterAppliedGainDb);
  mDiagnostics.inputPeakDb.store(static_cast<float>(
    20.0*std::log10(std::max(blockInputPeak,1.0e-12))),std::memory_order_relaxed);
  mDiagnostics.outputPeakDb.store(static_cast<float>(
    20.0*std::log10(std::max(blockOutputPeak,1.0e-12))),std::memory_order_relaxed);
  auto peakDb=[](double peak) { return static_cast<float>(20.0*std::log10(std::max(peak,1.0e-12))); };
  mDiagnostics.saturationInputPeakDb.store(peakDb(saturationInputPeak),std::memory_order_relaxed);
  mDiagnostics.saturationOutputPeakDb.store(peakDb(saturationOutputPeak),std::memory_order_relaxed);
  mDiagnostics.preLimiterPeakDb.store(peakDb(preLimiterPeak),std::memory_order_relaxed);
  mDiagnostics.limiterMinGain.store(static_cast<float>(blockLimiterMinGain),std::memory_order_relaxed);
  mDiagnostics.limiterGainReductionDb.store(static_cast<float>(
    20.0*std::log10(std::max(blockLimiterMinGain,1.0e-12))),std::memory_order_relaxed);
  mDiagnostics.postLimiterPeakDb.store(peakDb(blockOutputPeak),std::memory_order_relaxed);
  mDiagnostics.blockPeakDeltaDb.store(peakDb(blockOutputPeak)-peakDb(blockInputPeak),std::memory_order_relaxed);
  mDiagnostics.nonFiniteSamples.fetch_add(blockNonFinite,std::memory_order_relaxed);
  mDiagnostics.overCeilingSamples.fetch_add(blockOverCeiling,std::memory_order_relaxed);
  mDiagnostics.audioBlocks.fetch_add(1,std::memory_order_relaxed);
  const double elapsedMs=std::chrono::duration<double,std::milli>(
    std::chrono::steady_clock::now()-blockStart).count();
  const double realtimeMs=1000.0*static_cast<double>(nFrames)/sr;
  const float cpu=static_cast<float>(100.0*elapsedMs/std::max(0.001,realtimeMs));
  const float callbackUs=static_cast<float>(elapsedMs*1000.0);
  mDiagnostics.callbackDurationUs.store(callbackUs,std::memory_order_relaxed);
  float previousDuration=mDiagnostics.callbackPeakDurationUs.load(std::memory_order_relaxed);
  while(callbackUs>previousDuration && !mDiagnostics.callbackPeakDurationUs.compare_exchange_weak(
      previousDuration,callbackUs,std::memory_order_relaxed)) {}
  if(cpu>100.0f) mDiagnostics.overBudgetBlocks.fetch_add(1,std::memory_order_relaxed);
  mDiagnostics.cpuPercent.store(cpu,std::memory_order_relaxed);
  float previousPeak=mDiagnostics.cpuPeakPercent.load(std::memory_order_relaxed);
  if(cpu>previousPeak && mDiagnostics.cpuPeakPercent.compare_exchange_strong(
      previousPeak,cpu,std::memory_order_relaxed)) {
    mDiagnostics.cpuPeakBlockFrames.store(static_cast<unsigned>(nFrames),std::memory_order_relaxed);
    mDiagnostics.cpuPeakSampleRate.store(static_cast<float>(sr),std::memory_order_relaxed);
  }
}
#endif
