#include "RYDMEditor.h"
#include "IControls.h"
#include "RYDMControls.h"
#include "RYDMLayout.h"
#include "RYDMTheme.h"

using namespace iplug::igraphics;

namespace rydm_ui {
void AttachEditor(IGraphics& g,
                  RYDMReactor*& reactor,
                  const std::atomic<float>* inputWave,
                  const std::atomic<float>* outputWave,
                  const std::atomic<unsigned>* waveWrite,
                  std::vector<IControl*>& individualControls,
                  std::vector<IControl*>& fullTrackControls)
{
  g.AttachPanelBackground(kBackground);
  g.AttachControl(new ITextControl(IRECT(58,28,360,86),"RYDM",IText(43,kText,"Unbounded")));
  g.AttachControl(new ITextControl(IRECT(930,38,1218,82),"by waytoojayy",IText(23,kMuted,"Indie Flower",EAlign::Far)));
  g.AttachControl(new ITextControl(IRECT(60,103,500,130),"TRANSIENT / TAIL SHAPING",IText(10,kMuted)));
  g.AttachControl(new IVTabSwitchControl(IRECT(930,112,1218,150),0,{"INDIVIDUAL","FULL TRACK"},"",DEFAULT_STYLE));

  reactor = new RYDMReactor(IRECT(64,180,1216,350),inputWave,outputWave,waveWrite);
  g.AttachControl(reactor);
  g.AttachControl(new ITextControl(IRECT(65,355,250,378),"INPUT  /  MUTED GREY",IText(9,kMuted)));
  g.AttachControl(new ITextControl(IRECT(250,355,470,378),"OUTPUT  /  BURNT ORANGE",IText(9,kOrange)));

  auto addKnob=[&](int param,const char* label,const IRECT& r,std::vector<IControl*>& group) {
    auto* c=new IVKnobControl(r,param,label,KnobStyle(),false,false);
    g.AttachControl(c); group.push_back(c);
  };
  auto addShape=[&](int param,const IRECT& r,std::vector<IControl*>& group) {
    auto* c=new IVTabSwitchControl(r,param,{"SHARP","MED","SLOW"},"",DEFAULT_STYLE);
    g.AttachControl(c); group.push_back(c);
  };

  addKnob(1,"SAUCE",IRECT(190,438,330,578),individualControls);
  addKnob(3,"BOUNCE",IRECT(460,438,600,578),individualControls);
  addKnob(5,"TAIL",IRECT(730,438,870,578),individualControls);
  addKnob(8,"SATURATION",IRECT(1000,438,1140,578),individualControls);
  addShape(2,IRECT(185,594,335,626),individualControls);
  addShape(4,IRECT(455,594,605,626),individualControls);
  addShape(6,IRECT(725,594,875,626),individualControls);
  auto* freq=new IVTabSwitchControl(IRECT(460,668,870,704),7,{"LOW","MID","HIGH","ALL"},"FREQUENCY",DEFAULT_STYLE);
  g.AttachControl(freq); individualControls.push_back(freq);
  g.AttachControl(new ITextControl(IRECT(60,672,300,700),"INDIVIDUAL TRACK",IText(11,kMuted)));

  const int starts[3]={9,15,21};
  const char* names[3]={"LOW","MID","HIGH"};
  for(int band=0;band<3;++band) {
    const float x=70.f+band*390.f;
    auto* title=new ITextControl(IRECT(x,415,x+340,450),names[band],IText(16,kText));
    g.AttachControl(title); fullTrackControls.push_back(title);
    addKnob(starts[band],"SAUCE",IRECT(x+5,462,x+115,572),fullTrackControls);
    addKnob(starts[band]+2,"BOUNCE",IRECT(x+120,462,x+230,572),fullTrackControls);
    addKnob(starts[band]+4,"TAIL",IRECT(x+235,462,x+345,572),fullTrackControls);
    addShape(starts[band]+1,IRECT(x+5,590,x+115,620),fullTrackControls);
    addShape(starts[band]+3,IRECT(x+120,590,x+230,620),fullTrackControls);
    addShape(starts[band]+5,IRECT(x+235,590,x+345,620),fullTrackControls);
  }
  auto* fullLabel=new ITextControl(IRECT(70,674,350,704),"FULL TRACK  /  THREE-BAND CONTROL",IText(10,kMuted));
  g.AttachControl(fullLabel); fullTrackControls.push_back(fullLabel);
}
}
