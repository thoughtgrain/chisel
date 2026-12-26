// Long random sessions. Every time the screen, page, track or slot moves, there has to be a reason for it.
#include "ui/app.hpp"
#include "engine/files.hpp"
#include <cstdio>
#include <map>
#include <memory>
#include <random>
#include <filesystem>
using namespace magpie; using surface::Button; using V=std::vector<uint8_t>;
int main(int argc,char**argv){ std::string id=argc>1?argv[1]:"strike"; int n=argc>2?atoi(argv[2]):60000; bool hands=argc>3, shaky=hands&&std::string(argv[3])=="shaky"; std::string root="/tmp/walk-"+id+(shaky?"s":hands?"h":""); setenv("MAGPIE_ROOT",root.c_str(),1); std::filesystem::remove_all(root); std::filesystem::create_directories(files::projects_dir()); std::filesystem::create_directories(files::samples_dir());
 auto ep=std::make_unique<engine::Engine>(); auto&e=*ep; surface::LoopbackPort port; App app{e,port}; std::mt19937 rng(7+n+id.size()*31); auto R=[&](int k){return (int)(rng()%(unsigned)k);};
 const char* all[]={"strike","lattice","wavetable","swarm","sampler","stretch","looper","stream"}; {auto g=e.lock(); e.replace(0,0,id); for(int t=1;t<4;t++)e.replace(t,0,all[(t*3+(int)id.size())%8]); for(int t=0;t<4;t++)if(auto*s=e.track(t).source();s->uses_sample()){auto a=std::make_shared<dsp::Sample>();a->l.assign(8000,.2f);a->r=a->l;s->set_sample(a);} e.store_scene(1); e.play();}
 app.start(); int64_t t=10000; std::array<bool,24> held{}; std::array<int,16> pads{}; std::array<bool,16> job{};  /* job: pressed with SHIFT, so it runs when let go */ std::array<int,3> k{64,64,64}; int64_t kt=-9999; std::vector<float> l(dsp::kBlock),r(dsp::kBlock);
 surface::Event last{}; bool had=false; midi::Parser p([&](const midi::Message&m){ if(auto ev=surface::decode(m)){last=*ev;had=true;app.handle(*ev,t);}},false);
 struct W{std::string s;int scene;bool empty;}; W before{}; auto where=[&]{ auto m=app.model(); auto g=e.lock(); if(m.view=="GO TO A SCENE")return before; /* SEQ held: the scenes show over wherever I am, until it's let go */ std::string v=m.view; if(v.rfind("MAP",0)==0)v=app.view()==View::Sound?"SOUND":"EFFECTS"; if(app.view()==View::Step&&m.vis!=screen::Model::Vis::List&&v!="GEN")v="STEP"; /* STEP 5, STEP EDIT, VALUES */ /* the title while B2 or a modulator's pad is held */ const bool lock=v=="LOCK"; if(lock)v="STEP"; /* a held step, once a knob turns */ return before=W{v+" p"+(m.vis==screen::Model::Vis::List||lock||v=="STEP"||v=="GEN"?"-":m.page)+" T"+std::to_string(app.track()+1)+(m.vis==screen::Model::Vis::List?" list":"")+(app.view()==View::Effects?" slot"+std::to_string(app.pos()):""),e.playing_scene(),e.track(app.track()).source()->id()=="empty"}; };
 std::map<std::string,int> bad; long moves=0; auto b=[&](Button x){return held[(size_t)x];}; auto w=where(); V trail;
 for(int i=0;i<n;i++){ if(shaky&&i%400==399){ /* a real press now and then, so every screen gets shaken */ static const Button to[]={Button::Sample,Button::Seq,Button::KnobFx,Button::PadFx,Button::Mute,Button::SampleRecord,Button::Levels16,Button::NoteRepeat,Button::B2,Button::SampleSelect,Button::B1,Button::B3};
   for(int q=0;q<24;q++)if(held[q]){held[q]=false; p.feed(V{0x80,surface::info((Button)q).note,0});} for(int q=0;q<16;q++)if(pads[q]){pads[q]=0; p.feed(V{0x89,surface::kPadNotes[q],0});} t+=5000; const uint8_t nn=surface::info(to[R(12)]).note; p.feed(V{0x90,nn,127}); t+=60; p.feed(V{0x80,nn,0}); t+=5000; app.tick(t); w=where(); }
  if(R(12)==0)for(int q=0;q<24;q++)if(held[q]){held[q]=false; p.feed(V{0x80,surface::info((Button)q).note,0}); app.tick(t); w=where();} V v; int what=R(100); t+=R(10)<7?R(60):R(900); bool pad_held=false; for(int x:pads)pad_held|=x; 
  if(what<45){int c=R(3); int run=1; k[c]=std::clamp(k[c]+(R(2)?1:-1)*(1+R(4)),0,127); (void)run; v={0xB0,(uint8_t)(16+c),(uint8_t)k[c]};}
  else if(what<60){int q=R(16); pads[q]=!pads[q]; if(pads[q])job[q]=b(Button::Shift); uint8_t nn=surface::kPadNotes[q]; v=pads[q]?V{0x99,nn,(uint8_t)(40+R(88))}:V{0x89,nn,0};}
  else if(what<68){int q=R(16); if(pads[q])v={0xA9,surface::kPadNotes[q],(uint8_t)R(128)};}
  else if(what<71)v={0xB0,20,(uint8_t)R(128)};
  else if(hands){ Button x=R(2)?Button::Shift:Button::Erase; if(R(4)==0)x=Button::Play; else held[(size_t)x]=!held[(size_t)x]; v={(uint8_t)(x==Button::Play?0x90:held[(size_t)x]?0x90:0x80),surface::info(x).note,127}; }
  else if(what<78)v={0xB0,100,(uint8_t)(R(2)?1:127)};
  else { int q=R(24); auto x=(Button)q; if(x==Button::Stop&&!held[q]&&b(Button::Shift))continue; held[q]=!held[q]; v={(uint8_t)(held[q]?0x90:0x80),surface::info(x).note,(uint8_t)(held[q]?127:0)}; }
  app.tick(t); {auto z=where(); if(z.s!=w.s&&z.scene==w.scene)bad["by itself, with nothing pressed: "+w.s+" -> "+z.s]++; w=z;}
  if(v.empty())continue; static std::array<bool,16> soft{}; bool doubt=false; if(v[0]==0x99||v[0]==0xA9)for(size_t q=0;q<16;q++)if(surface::kPadNotes[q]==v[1]){ if(v[0]==0x99)soft[q]=v[2]<50; else if(v[2]>=12){doubt=soft[q]; soft[q]=false;} } bool was_empty=w.empty; auto vw=app.view(); bool in_list=w.s.find("list")!=std::string::npos; had=false; p.feed(v); auto z=where(); 
  bool K=v[0]==0xB0&&v[1]>=16&&v[1]<=18; static std::array<std::array<int,2>,3> seen{{{-1,-1},{-1,-1},{-1,-1}}}; if(K){auto&q=seen[v[1]-16]; if(v[2]!=q[0]&&v[2]!=q[1]){if(q[0]>=0)kt=t; q={q[0]<0?v[2]:q[1],v[2]};}} bool knob_live=t-kt<290&&!K;
  if(z.s!=w.s){ moves++; std::string why; using T=surface::Event::Type; bool sceneish=z.scene!=w.scene; 
   if(had)switch(last.type){ case T::Absolute: if(!(w.s.rfind("STEP",0)==0||w.s.rfind("GEN",0)==0))why=last.control==surface::Control::Fader?"the fader":"a knob"; break; case T::PadPressure: if(!doubt)why="pressure"; break; /* a hit that looked like the panel shaking, and then a finger pressing: that's when it counts */ case T::PadUp: if(w.s.rfind("STEP",0)!=0&&!job[last.pad-1])why="a pad let go"; break; /* a held step's LOCK goes back to STEPS or GEN */
    case T::PadDown: if(!(b(Button::Shift)||b(Button::PadBank)||b(Button::KnobFx)||vw==View::Record||vw==View::Scene||was_empty||in_list||(w.s.rfind("STEP",0)==0&&z.s.rfind("STEP",0)==0)||app.help()))why="a pad"; break;
    case T::Encoder: if(b(Button::Shift)&&!b(Button::KnobFx)&&!in_list&&!b(Button::TapTempo))why="the ENCODER with SHIFT"; break; default: break; }
   if(why.empty()&&knob_live&&had&&!(last.button==Button::NoteRepeat&&last.type==T::ButtonUp)&&(last.type==T::Encoder||last.type==T::ButtonDown||last.type==T::ButtonUp)&&last.button!=Button::Shift)why=std::string("while a knob was turning: ")+(last.type==T::Encoder?"ENCODER":std::string(surface::info(last.button).name)+(last.type==T::ButtonUp?" up":" down"));
   if(!why.empty()&&!sceneish)bad[why+": "+w.s+" -> "+z.s]++; }
  w=z;
  // "shaky": the panel as others describe it. A knob or a pad sets off buttons and light pads that nobody touched; none of them may do a thing. A knob that only flickers between two values isn't turning, and shakes nothing
  const bool turn=K&&kt==t; if(shaky&&(turn||v[0]==0x99)&&R(2)){ static const Button near[]={Button::B1,Button::B2,Button::B3,Button::EncoderPush,Button::Minus,Button::Plus,Button::KnobFx,Button::PadFx,Button::Mute,Button::Levels16,Button::Loop,Button::Chop,Button::SampleSelect,Button::Seq,Button::SampleRecord,Button::PadBank};
   const bool after_knob=turn; Button x=near[R(16)]; if(!after_knob&&(x==Button::EncoderPush||x==Button::Minus||x==Button::Plus))x=Button::KnobFx; const uint8_t nn=surface::info(x).note; int kind=R(4); t+=R(20); V g;
   if(!held[(size_t)x]){ if(kind==0)g={0x90,nn,127}; else if(kind==1)g={0x80,nn,0}; else if(kind==2)g={0x90,nn,127,0x80,nn,0}; }
   if(kind==3&&after_knob){int q=R(16); if(!pads[q])g={0x99,surface::kPadNotes[q],(uint8_t)(1+R(45)),0x89,surface::kPadNotes[q],0};}
   if(!g.empty()){ p.feed(g); app.tick(t); auto y=where(); if(y.s!=w.s&&y.scene==w.scene)bad["the panel shaking, "+(kind==3?std::string("a pad"):std::string(surface::info(x).name)+(kind==0?" down":kind==1?" up":" down and up"))+": "+w.s+" -> "+y.s]++; w=y; } }
  if(i%4==0)e.render(l.data(),r.data(),nullptr,nullptr,dsp::kBlock); }
 int s=0; for(auto&x:bad)s+=x.second; printf("%-9s %s: %d events, the screen moved %ld times, %d without a reason\n",id.c_str(),shaky?"a shaky panel":hands?"knobs and pads":"everything",n,moves,s); int q=0; for(auto&x:bad)if(q++<8)printf("     %s x%d\n",x.first.c_str(),x.second); return s?1:0; }
