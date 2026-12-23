// renders every sound scenario to shots/*.wav offline (never opens an audio device) and prints level stats
#include "audio.h"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>
void audio_render(float *out, int frames); void audio_synth_init(void);
static double now(){ return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static void dump(const char *name, float sec, std::function<void(AudioState&, float)> f){
  std::vector<float> b; const int N=480; int blocks=(int)(sec*100); b.resize((size_t)blocks*N*2);
  AudioState s={}; s.g=1; s.master=0.8f; double t0=now();
  for(int i=0;i<blocks;i++){ f(s,i*0.01f); audio_update(&s,0.01f); audio_render(&b[(size_t)i*N*2],N); }
  double cpu=(now()-t0)/sec*100; double sq=0; float pk=0,jump=0; int bad=0;
  for(size_t i=0;i<b.size();i++){ if(!std::isfinite(b[i])) bad++; pk=fmaxf(pk,fabsf(b[i])); sq+=b[i]*b[i]; if(i>=2) jump=fmaxf(jump,fabsf(b[i]-b[i-2])); }
  printf("%-14s peak %.3f rms %.3f maxstep %.3f nan %d cpu %.2f%%\n",name,pk,sqrt(sq/b.size()),jump,bad,cpu);
  std::string p=std::string("shots/a_")+name+".wav"; FILE *o=fopen(p.c_str(),"wb"); if(!o) return; uint32_t n=(uint32_t)b.size()*2; 
  auto u32=[&](uint32_t v){ fwrite(&v,4,1,o); }; auto u16=[&](uint16_t v){ fwrite(&v,2,1,o); };
  fwrite("RIFF",1,4,o); u32(36+n); fwrite("WAVEfmt ",1,8,o); u32(16); u16(1); u16(2); u32(48000); u32(192000); u16(4); u16(16); fwrite("data",1,4,o); u32(n);
  for(float v:b){ int16_t q=(int16_t)lrintf(v*32767); fwrite(&q,2,1,o); } fclose(o);
  AudioState q={}; q.master=0.8f; std::vector<float> z(N*2); for(int i=0;i<450;i++){ audio_update(&q,0.01f); audio_render(z.data(),N); } // drain between scenarios
}
int main(){
  double t=now(); audio_synth_init(); printf("init %.0f ms\n",(now()-t)*1000);
  dump("idle",3,[](AudioState&s,float){ s.in_game=true; s.throttle=0.1f; s.speed=60; });
  dump("cruise",4,[](AudioState&s,float){ s.in_game=true; s.throttle=0.7f; s.speed=250; });
  dump("burner",4,[](AudioState&s,float){ s.in_game=true; s.throttle=1; s.burner=1; s.speed=450; });
  dump("highg",4,[](AudioState&s,float){ s.in_game=true; s.throttle=0.8f; s.speed=300; s.g=9; });
  dump("gun",3,[](AudioState&s,float t){ s.in_game=true; s.throttle=0.6f; s.speed=250; s.gun=t>0.7f&&t<1.8f; });
  dump("lock",4,[](AudioState&s,float t){ s.in_game=true; s.throttle=0.5f; s.speed=250; s.lock=t<2?1:2; });
  dump("warn",4,[](AudioState&s,float t){ s.in_game=true; s.throttle=0.5f; s.speed=250; s.missile_warn=0.05f+t/4.3f; });
  dump("tones",4,[](AudioState&s,float t){ s.in_game=true; s.throttle=0.5f; s.speed=100; s.stall=t<2; s.pull_up=t>=2; });
  const char *nm[SFX_COUNT]={"launch","explode","explodebig","bullethit","hurt","flare","boom","flyby","uimove","uiselect","kill","wave","enemygun"};
  for(int k=0;k<SFX_COUNT;k++) dump(nm[k],4.4f,[k](AudioState&,float t){ if(t==0) audio_play(k,1,0,1); });
  dump("chaos",5,[](AudioState&s,float t){ s.in_game=true; s.throttle=1; s.burner=1; s.speed=500; s.g=9; s.gun=true; s.lock=2; s.missile_warn=0.9f; s.music=true; int i=(int)(t*100+0.5f); if(i%6==0) audio_play(i/6%SFX_COUNT,1,sinf(t*9),1); });
  dump("music",72,[](AudioState&s,float){ s.music=true; });
}
