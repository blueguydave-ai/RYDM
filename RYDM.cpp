#include "RYDM.h"
#include "IPlug_include_in_plug_src.h"
#include "IControls.h"
#include "config.h"
#include <algorithm>
#include <cmath>
#include <string>

namespace
{
class RYDMBackgroundControl final : public IControl
{
public:
  RYDMBackgroundControl(const IRECT& bounds, const IBitmap& bitmap)
  : IControl(bounds), mBitmap(bitmap) {}

  void Draw(IGraphics& g) override
  {
    if(mBitmap.IsValid()) {
      IBlend blend=GetBlend();
      g.DrawFittedBitmap(mBitmap, mRECT, &blend);
    }
  }

  void OnRescale() override
  {
    if(mBitmap.IsValid())
      mBitmap = GetUI()->GetScaledBitmap(mBitmap);
  }

private:
  IBitmap mBitmap;
};

inline double ClampValue(double x,double lo,double hi)
{
  return std::max(lo,std::min(hi,x));
}
inline double DbToGain(double db) { return std::pow(10.0,db/20.0); }
inline double Smooth(double current,double target,double coeff)
{
  return current+coeff*(target-current);
}

class RYDMBitmapKnob final : public IKnobControlBase, public IBitmapBase
{
public:
  RYDMBitmapKnob(const IRECT& bounds,const IBitmap& bitmap,int paramIdx,bool frequency=false)
  : IKnobControlBase(bounds,paramIdx),IBitmapBase(bitmap),mFrequency(frequency)
  { AttachIControl(this); }

  void Draw(IGraphics& g) override
  {
    double angle=-135.0+GetValue()*270.0;
    if(mFrequency) {
      static constexpr double angles[4]={-130.0,-43.0,43.0,0.0};
      angle=angles[static_cast<int>(ClampValue(std::round(GetValue()*3.0),0.0,3.0))];
    }
    IBlend blend=GetBlend();
    g.PathTransformSave();
    g.PathTransformTranslate(mRECT.MW(),mRECT.MH());
    g.PathTransformRotate(static_cast<float>(angle));
    const IRECT fitted(-mRECT.W()*0.5f,-mRECT.H()*0.5f,mRECT.W()*0.5f,mRECT.H()*0.5f);
    g.DrawBitmap(mBitmap,fitted,0,0,&blend);
    g.PathTransformRestore();
  }
  void OnRescale() override { mBitmap=GetUI()->GetScaledBitmap(mBitmap); }
private:
  bool mFrequency=false;
};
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
  mMakeGraphicsFunc=[&]() {
    return MakeGraphics(*this,PLUG_WIDTH,PLUG_HEIGHT,PLUG_FPS,
                        GetScaleForScreen(PLUG_WIDTH,PLUG_HEIGHT));
  };
  mLayoutFunc=[&](IGraphics* g) {
    g->AttachCornerResizer(EUIResizerMode::Scale,false);
    g->EnableTooltips(true);
    g->EnableMouseOver(true);
    // Always establish a visible panel first. DrawFittedBitmap is important:
    // IBitmapBase::DrawBitmap centres at native pixel dimensions and does not
    // scale a large faceplate image into the plugin window.
    g->AttachPanelBackground(IColor(255,18,20,26));
    const IBitmap background=g->LoadBitmap(RYDM_BACKGROUND_FN);
    const IBitmap knob=g->LoadBitmap(RYDM_KNOB_FN);
    if(background.IsValid())
      g->AttachControl(new RYDMBackgroundControl(g->GetBounds(),background));
    else {
      const IText warning(15.f,IColor(255,255,166,80),"Arial",EAlign::Center,EVAlign::Middle);
      g->AttachControl(new ITextControl(IRECT(20.f,18.f,620.f,48.f),
        "RYDM BACKGROUND RESOURCE NOT FOUND - CHECK WINDOWS RESOURCE EMBEDDING",warning));
    }

    const IColor textColor(245,236,240,245);
    const IText label(11.f,textColor,"Arial",EAlign::Center,EVAlign::Middle);
    const IVStyle optionStyle=DEFAULT_STYLE
      .WithColor(kFG,textColor)
      .WithColor(kBG,IColor(190,18,23,31))
      .WithColor(kFR,IColor(170,205,145,91))
      .WithDrawFrame(false)
      .WithValueText(IText(9.f,textColor,"Arial",EAlign::Center,EVAlign::Middle));

    // Mode is available on the faceplate and in the host parameter list.
    auto* modeSwitch=new IVTabSwitchControl(
      IRECT(188.f,470.f,452.f,500.f),kMode,
      {"INDIVIDUAL","FULL TRACK"},"",optionStyle,EVShape::EndsRounded,EDirection::Horizontal);
    g->AttachControl(modeSwitch);
    modeSwitch->SetActionFunction([g](IControl* caller) {
      const bool full=caller->GetValue()>0.5;
      g->ForControlInGroup("individual",[full](IControl* c){ c->Hide(full); });
      g->ForControlInGroup("full",[full](IControl* c){ c->Hide(!full); });
    });

    struct Slot { float x; int param; const char* name; bool frequency; const char* tip; };
    const Slot individual[]={
      {72.f,kSauce,"SAUCE",false,"Transient level / attack"},
      {196.f,kBounce,"BOUNCE",false,"Tail duration"},
      {320.f,kTail,"TAIL",false,"Release contour"},
      {444.f,kSaturation,"SATURATION",false,"Harmonic saturation"},
      {568.f,kFrequency,"FREQUENCY",true,"LOW / MID / HIGH / ALL"}
    };
    const float size=58.f, y=624.f;
    for(const auto& s:individual) {
      const IRECT r(s.x-size*.5f,y-size*.5f,s.x+size*.5f,y+size*.5f);
      if(knob.IsValid()) {
        auto* c=new RYDMBitmapKnob(r,knob,s.param,s.frequency);
        c->SetTooltip(s.tip);
        g->AttachControl(c,kNoTag,"individual");
      } else {
        auto* c=new IVKnobControl(r,s.param,s.name,DEFAULT_STYLE,true,false);
        c->SetTooltip(s.tip);
        g->AttachControl(c,kNoTag,"individual");
      }
      g->AttachControl(new ITextControl(IRECT(s.x-58.f,r.B+5.f,s.x+58.f,r.B+26.f),s.name,label),kNoTag,"individual");
    }
    g->AttachControl(new IVTabSwitchControl(
      IRECT(16.f,697.f,128.f,724.f),kSauceShape,{"SHARP","MED","SLOW"},"",
      optionStyle,EVShape::EndsRounded,EDirection::Horizontal),kNoTag,"individual");
    g->AttachControl(new IVTabSwitchControl(
      IRECT(140.f,697.f,252.f,724.f),kBounceShape,{"SHARP","MED","SLOW"},"",
      optionStyle,EVShape::EndsRounded,EDirection::Horizontal),kNoTag,"individual");
    g->AttachControl(new IVTabSwitchControl(
      IRECT(264.f,697.f,376.f,724.f),kTailShape,{"SHARP","MED","SLOW"},"",
      optionStyle,EVShape::EndsRounded,EDirection::Horizontal),kNoTag,"individual");

    // Full Track: independent LOW / MID / HIGH columns. Each control gets
    // its own response selector; all controls are hidden in Individual mode.
    const int starts[3]={kLowSauce,kMidSauce,kHighSauce};
    const char* bandNames[3]={"LOW","MID","HIGH"};
    const float centers[3]={108.f,320.f,532.f};
    const char* controlNames[3]={"SAUCE","BOUNCE","TAIL"};
    for(int b=0;b<3;++b) {
      const float x=centers[b];
      g->AttachControl(new ITextControl(IRECT(x-70.f,500.f,x+70.f,520.f),bandNames[b],label),kNoTag,"full");
      for(int k=0;k<3;++k) {
        const int p=starts[b]+k*2;
        const float cy=566.f+static_cast<float>(k)*88.f;
        const IRECT r(x-23.f,cy-23.f,x+23.f,cy+23.f);
        if(knob.IsValid()) {
          auto* c=new RYDMBitmapKnob(r,knob,p,false);
          c->SetTooltip((std::string(bandNames[b])+" "+controlNames[k]).c_str());
          g->AttachControl(c,kNoTag,"full");
        } else {
          auto* c=new IVKnobControl(r,p,controlNames[k],DEFAULT_STYLE,true,false);
          g->AttachControl(c,kNoTag,"full");
        }
        g->AttachControl(new ITextControl(IRECT(x-58.f,cy-39.f,x+58.f,cy-26.f),controlNames[k],label),kNoTag,"full");
        g->AttachControl(new IVTabSwitchControl(
          IRECT(x-62.f,cy+27.f,x+62.f,cy+48.f),p+1,{"SHARP","MED","SLOW"},"",
          optionStyle,EVShape::EndsRounded,EDirection::Horizontal),kNoTag,"full");
      }
    }
    const bool fullInitially=GetParam(kMode)->Int()>0;
    g->ForControlInGroup("individual",[fullInitially](IControl* c){c->Hide(fullInitially);});
    g->ForControlInGroup("full",[fullInitially](IControl* c){c->Hide(!fullInitially);});
  };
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
    double linked[3]={};
    for(int c=0;c<nChans;++c) {
      double low=0.0,mid=0.0,high=0.0;
      mBandSplit[c].Process(dry[c],sr,low,mid,high);
      if(c==0) { bandL[0]=low;bandL[1]=mid;bandL[2]=high; }
      else { bandR[0]=low;bandR[1]=mid;bandR[2]=high; }
    }
    if(nChans==1) { bandR[0]=bandL[0];bandR[1]=bandL[1];bandR[2]=bandL[2]; }
    for(int b=0;b<3;++b) linked[b]=std::max(std::abs(bandL[b]),std::abs(bandR[b]));

    double gains[3]={1.0,1.0,1.0};
    for(int b=0;b<3;++b) {
      double sauce,bounce,tail;
      int sauceShape,bounceShape,tailShape;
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
      const bool selected=fullTrack || frequency==3 || frequency==b;
      const double bandGain=mBandDynamics[b].Process(
        1.0,linked[b],sr,sauce,sauceShape,bounce,bounceShape,tail,tailShape);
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
  }
}
#endif

void RYDM::OnParamChange(int paramIdx)
{
#if IPLUG_EDITOR
  if(paramIdx==kMode) {
    if(auto* g=GetUI()) {
      const bool full=GetParam(kMode)->Int()>0;
      g->ForControlInGroup("individual",[full](IControl* c){c->Hide(full);});
      g->ForControlInGroup("full",[full](IControl* c){c->Hide(!full);});
    }
  }
#endif
}
