#include "RYDM.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"
#include "config.h"
#include "RYDMLayout.h"
#include "RYDMTheme.h"
#include "RYDMControls.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace {
inline double ClampValue(double x,double lo,double hi) { return std::max(lo,std::min(hi,x)); }
inline double DbToGain(double db) { return std::pow(10.0,db/20.0); }
inline double Smooth(double current,double target,double coeff) { return current+coeff*(target-current); }
}

RYDM::RYDM(const InstanceInfo& info)
: Plugin(info,MakeConfig(kNumParams,1))
{
  GetParam(kMode)->InitEnum("Track Mode",0,{"Individual Track","Full Track"});
  GetParam(kSauce)->InitDouble("Individual Sauce",0.0,-12.0,12.0,0.1,"dB");
  GetParam(kSauceShape)->InitEnum("Individual Sauce Response",1,{"Sharp","Medium","Slow"});
  GetParam(kBounce)->InitDouble("Individual Bounce",0.0,-100.0,100.0,0.1,"%");
  GetParam(kBounceShape)->InitEnum("Individual Bounce Response",1,{"Sharp","Medium","Slow"});
  GetParam(kTail)->InitDouble("Individual Tail",0.0,-100.0,100.0,0.1,"%");
  GetParam(kTailShape)->InitEnum("Individual Tail Response",1,{"Sharp","Medium","Slow"});
  GetParam(kFrequency)->InitEnum("Individual Frequency",3,{"Low","Mid","High","All"});
  GetParam(kSaturation)->InitPercentage("Saturation",0.0,0.0,100.0);

  const int bandStarts[3]={kLowSauce,kMidSauce,kHighSauce};
  const char* bands[3]={"Low","Mid","High"};
  for(int b=0;b<3;++b) {
    const int p=bandStarts[b];
    GetParam(p)->InitDouble((std::string(bands[b])+" Sauce").c_str(),0.0,-12.0,12.0,0.1,"dB");
    GetParam(p+1)->InitEnum((std::string(bands[b])+" Sauce Response").c_str(),1,{"Sharp","Medium","Slow"});
    GetParam(p+2)->InitDouble((std::string(bands[b])+" Bounce").c_str(),0.0,-100.0,100.0,0.1,"%");
    GetParam(p+3)->InitEnum((std::string(bands[b])+" Bounce Response").c_str(),1,{"Sharp","Medium","Slow"});
    GetParam(p+4)->InitDouble((std::string(bands[b])+" Tail").c_str(),0.0,-100.0,100.0,0.1,"%");
    GetParam(p+5)->InitEnum((std::string(bands[b])+" Tail Response").c_str(),1,{"Sharp","Medium","Slow"});
  }
  for(int p=0;p<kNumParams;++p) mSmooth[p]=GetParam(p)->Value();

#if IPLUG_EDITOR
  mMakeGraphicsFunc = [&]() {
    return MakeGraphics(*this, rydm_ui::kWidth, rydm_ui::kHeight, 30,
                        GetScaleForScreen(rydm_ui::kWidth, rydm_ui::kHeight));
  };
  mLayoutFunc = [&](IGraphics* g) {
    g->AttachPanelBackground(rydm_ui::kBackground);
    const IRECT b=g->GetBounds();
    g->AttachControl(new ITextControl(IRECT(58,28,360,86),"RYDM",IText(43,rydm_ui::kText,"Unbounded")));
    g->AttachControl(new ITextControl(IRECT(930,38,1218,82),"by waytoojayy",IText(23,rydm_ui::kMuted,"Indie Flower",EAlign::Far)));
    g->AttachControl(new ITextControl(IRECT(60,103,500,130),"TRANSIENT / TAIL SHAPING",IText(10,rydm_ui::kMuted)));
    g->AttachControl(new IVTabSwitchControl(IRECT(930,112,1218,150),kMode,{"INDIVIDUAL","FULL TRACK"},"",DEFAULT_STYLE));

    mReactorControl = new RYDMReactor(IRECT(64,180,1216,350),mInputWave.data(),mOutputWave.data(),&mWaveWrite);
    g->AttachControl(mReactorControl);
    g->AttachControl(new ITextControl(IRECT(65,355,250,378),"INPUT  /  MUTED GREY",IText(9,rydm_ui::kMuted)));
    g->AttachControl(new ITextControl(IRECT(250,355,470,378),"OUTPUT  /  BURNT ORANGE",IText(9,rydm_ui::kOrange)));

    auto addKnob=[&](int param,const char* label,const IRECT& r,std::vector<IControl*>& group) {
      auto* c=new IVKnobControl(r,param,label,rydm_ui::KnobStyle(),false,false);
      g->AttachControl(c); group.push_back(c);
    };
    auto addShape=[&](int param,const IRECT& r,std::vector<IControl*>& group) {
      auto* c=new IVTabSwitchControl(r,param,{"SHARP","MED","SLOW"},"",DEFAULT_STYLE);
      g->AttachControl(c); group.push_back(c);
    };

    // Individual Track: deliberately spacious, with the reactor retaining visual priority.
    addKnob(kSauce,"SAUCE",IRECT(190,438,330,578),mIndividualControls);
    addKnob(kBounce,"BOUNCE",IRECT(460,438,600,578),mIndividualControls);
    addKnob(kTail,"TAIL",IRECT(730,438,870,578),mIndividualControls);
    addKnob(kSaturation,"SATURATION",IRECT(1000,438,1140,578),mIndividualControls);
    addShape(kSauceShape,IRECT(185,594,335,626),mIndividualControls);
    addShape(kBounceShape,IRECT(455,594,605,626),mIndividualControls);
    addShape(kTailShape,IRECT(725,594,875,626),mIndividualControls);
    auto* freq=new IVTabSwitchControl(IRECT(460,668,870,704),kFrequency,{"LOW","MID","HIGH","ALL"},"FREQUENCY",DEFAULT_STYLE);
    g->AttachControl(freq); mIndividualControls.push_back(freq);
    g->AttachControl(new ITextControl(IRECT(60,672,300,700),"INDIVIDUAL TRACK",IText(11,rydm_ui::kMuted)));

    // Full Track: three independent vertical band columns, hidden until selected.
    const int starts[3]={kLowSauce,kMidSauce,kHighSauce};
    const char* names[3]={"LOW","MID","HIGH"};
    for(int band=0;band<3;++band) {
      const float x=70.f+band*390.f;
      auto* title=new ITextControl(IRECT(x,415,x+340,450),names[band],IText(16,rydm_ui::kText));
      g->AttachControl(title); mFullTrackControls.push_back(title);
      addKnob(starts[band],"SAUCE",IRECT(x+5,462,x+115,572),mFullTrackControls);
      addKnob(starts[band]+2,"BOUNCE",IRECT(x+120,462,x+230,572),mFullTrackControls);
      addKnob(starts[band]+4,"TAIL",IRECT(x+235,462,x+345,572),mFullTrackControls);
      addShape(starts[band]+1,IRECT(x+5,590,x+115,620),mFullTrackControls);
      addShape(starts[band]+3,IRECT(x+120,590,x+230,620),mFullTrackControls);
      addShape(starts[band]+5,IRECT(x+235,590,x+345,620),mFullTrackControls);
    }
    auto* fullLabel=new ITextControl(IRECT(70,674,350,704),"FULL TRACK  /  THREE-BAND CONTROL",IText(10,rydm_ui::kMuted));
    g->AttachControl(fullLabel); mFullTrackControls.push_back(fullLabel);
    mLastUIMode=-1;
  };
#endif
}

void RYDM::OnIdle()
{
#if IPLUG_EDITOR
  const int mode=GetParam(kMode)->Int();
  if(mode!=mLastUIMode) {
    const bool full=(mode==1);
    for(auto* c:mIndividualControls) { c->Hide(full); c->SetDirty(false); }
    for(auto* c:mFullTrackControls) { c->Hide(!full); c->SetDirty(false); }
    mLastUIMode=mode;
  }
  if(mReactorControl) mReactorControl->SetDirty(false);
#endif
}

#if IPLUG_DSP
void RYDM::ProcessBlock(sample** inputs,sample** outputs,int nFrames)
{
  const int nChans=std::min(NOutChansConnected(),2);
  const double sr=GetSampleRate();
  if(sr<=0.0||nChans<=0) return;
  double target[kNumParams];
  for(int p=0;p<kNumParams;++p) target[p]=GetParam(p)->Value();
  const double paramCoeff=1.0-std::exp(-1.0/(0.012*sr));
  const double limiterRelease=1.0-std::exp(-1.0/(0.080*sr));
  const double ceiling=DbToGain(-1.0);
  const int bandStarts[3]={kLowSauce,kMidSauce,kHighSauce};
  double dry[2]={},wet[2]={},delayedWet[2]={},limited[2]={};
  double bandL[3]={},bandR[3]={};
  for(int s=0;s<nFrames;++s) {
    for(int p=0;p<kNumParams;++p) mSmooth[p]=Smooth(mSmooth[p],target[p],paramCoeff);
    const bool fullTrack=mSmooth[kMode]>=0.5;
    const int frequency=static_cast<int>(ClampValue(std::round(mSmooth[kFrequency]),0.0,3.0));
    const double saturation=ClampValue(mSmooth[kSaturation]/100.0,0.0,1.0);
    const double drive=1.0+9.0*saturation;
    for(int c=0;c<nChans;++c) dry[c]=static_cast<double>(inputs[c][s]);
    for(int c=0;c<nChans;++c) {
      double low=0.0,mid=0.0,high=0.0;
      mBandSplit[c].Process(dry[c],sr,low,mid,high);
      if(c==0) { bandL[0]=low;bandL[1]=mid;bandL[2]=high; }
      else { bandR[0]=low;bandR[1]=mid;bandR[2]=high; }
    }
    if(nChans==1) { bandR[0]=bandL[0];bandR[1]=bandL[1];bandR[2]=bandL[2]; }
    double linked[3]={};
    for(int b=0;b<3;++b) linked[b]=std::max(std::abs(bandL[b]),std::abs(bandR[b]));
    double gains[3]={1.0,1.0,1.0};
    for(int b=0;b<3;++b) {
      double sauce,bounce,tail; int sauceShape,bounceShape,tailShape;
      if(fullTrack) {
        const int p=bandStarts[b];
        sauce=mSmooth[p];sauceShape=static_cast<int>(std::round(mSmooth[p+1]));
        bounce=mSmooth[p+2];bounceShape=static_cast<int>(std::round(mSmooth[p+3]));
        tail=mSmooth[p+4];tailShape=static_cast<int>(std::round(mSmooth[p+5]));
      } else {
        sauce=mSmooth[kSauce];sauceShape=static_cast<int>(std::round(mSmooth[kSauceShape]));
        bounce=mSmooth[kBounce];bounceShape=static_cast<int>(std::round(mSmooth[kBounceShape]));
        tail=mSmooth[kTail];tailShape=static_cast<int>(std::round(mSmooth[kTailShape]));
      }
      const bool selected=fullTrack||frequency==3||frequency==b;
      const double bandGain=mBandDynamics[b].Process(1.0,linked[b],sr,sauce,sauceShape,bounce,bounceShape,tail,tailShape);
      gains[b]=selected?bandGain:1.0;
    }
    for(int c=0;c<nChans;++c) {
      const double low=(c==0?bandL[0]:bandR[0])*gains[0];
      const double mid=(c==0?bandL[1]:bandR[1])*gains[1];
      const double high=(c==0?bandL[2]:bandR[2])*gains[2];
      wet[c]=low+mid+high;
    }
    mOversampler.ProcessFrame(wet,nChans,drive,saturation>1.0e-5,delayedWet);
    mLimiter.ProcessFrame(delayedWet,nChans,ceiling,limiterRelease,limited);
    for(int c=0;c<nChans;++c) outputs[c][s]=static_cast<sample>(limited[c]);
    if((mWaveDecimator++ & 31u)==0u) {
      const unsigned wi=mWaveWrite.load(std::memory_order_relaxed)%RYDMReactor::kSamples;
      mInputWave[wi].store(static_cast<float>(dry[0]),std::memory_order_relaxed);
      mOutputWave[wi].store(static_cast<float>(limited[0]),std::memory_order_relaxed);
      mWaveWrite.store(wi+1,std::memory_order_relaxed);
    }
  }
}
#endif
