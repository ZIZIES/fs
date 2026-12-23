// audio: one stereo stream, one mixer callback, everything synthesized.
//   main thread  -> atomics (continuous params) + spsc ring (one-shots) -> audio thread
//   audio_render() is the whole mixer and touches no device, so tools/audiodump.cpp can run it offline
#include "audio.h"
#include "raylib.h"
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>

#define SR 48000.0f
#define TAU 6.28318530718f

// ---------------------------------------------------------------- primitives
struct Rng { uint32_t s; float n(){ s^=s<<13; s^=s>>17; s^=s<<5; return (int32_t)s*(1.0f/2147483648.0f); } float u(){ return n()*0.5f+0.5f; } };
static inline float clampf(float x,float a,float b){ return x<a?a:x>b?b:x; }
static inline float sat(float x){ x=clampf(x,-3,3); return x*(27+x*x)/(27+9*x*x); } // tanh-ish
struct LP1 { float y=0; float operator()(float x,float a){ y+=(x-y)*a; return y; } };
static inline float lpa(float hz){ return 1-expf(-TAU*hz/SR); }
static inline float dec(float sec){ return expf(-1.0f/(sec*SR)); }  // per-sample decay to 1/e in `sec`
// topology-preserving state variable filter: stable under fast cutoff modulation
struct SVF { float a=0,b=0,lp=0,bp=0,hp=0;
  void run(float x,float g,float k){ float a1=1/(1+g*(g+k)),a2=g*a1,a3=g*a2; float v3=x-b,v1=a1*a+a2*v3,v2=b+a2*a+a3*v3; a=2*v1-a; b=2*v2-b; lp=v2; bp=v1; hp=x-k*v1-v2; } };
static inline float svg(float hz){ return tanf(3.14159265f*clampf(hz,15,20000)/SR); }
static inline float blep(float t,float dt){ if(t<dt){ t/=dt; return t+t-t*t-1; } if(t>1-dt){ t=(t-1)/dt; return t*t+t+t+1; } return 0; }
struct Osc { float p=0;
  void step(float dt){ p+=dt; if(p>=1)p-=1; }
  float saw(float hz){ float dt=hz/SR; step(dt); return 2*p-1-blep(p,dt); }
  float pulse(float hz,float w){ float dt=hz/SR; step(dt); float q=p+1-w; if(q>=1)q-=1; return (p<w?1.0f:-1.0f)+blep(p,dt)-blep(q,dt)-(2*w-1); }
  float sine(float hz){ step(hz/SR); return sinf(TAU*p); } };
static inline float midi(float n){ return 440.0f*exp2f((n-69)/12.0f); }

// ---------------------------------------------------------------- one-shots
static std::vector<float> sfx[SFX_COUNT];
static const float sfx_gain[SFX_COUNT]={0.75f,0.85f,1.0f,0.45f,0.75f,0.5f,0.95f,0.7f,0.3f,0.4f,0.5f,0.5f,0.5f};

static std::vector<float> &alloc(int id,float sec){ sfx[id].assign((size_t)(sec*SR),0); return sfx[id]; }
static void finish(std::vector<float>&b,float tail){ // normalize + fade so nothing clicks at the end
  float pk=1e-6f; for(float v:b) pk=fmaxf(pk,fabsf(v)); size_t n=b.size(),t=(size_t)(tail*SR); if(t>n)t=n;
  for(size_t i=0;i<n;i++){ b[i]*=0.95f/pk; if(i>=n-t) b[i]*=(float)(n-1-i)/t; } }
static void explosion(int id,float sec,float body,float cut0,uint32_t seed){
  auto&b=alloc(id,sec); Rng r{seed}; LP1 l1,l2,rum; float e=1,ce=1,cr=0,crk=0; float de=dec(sec*0.22f),dce=dec(sec*0.10f),dcr=dec(0.004f); Osc th; float te=1,dte=dec(body*0.35f);
  for(size_t i=0;i<b.size();i++){ float t=i/SR,w=r.n(); float a=lpa(90+cut0*ce); float x=l2(l1(w,a),a)*3.2f*e;
    if(r.u()<0.0022f*e) cr=0.5f+r.u(); crk=w*cr; cr*=dcr; x+=crk*0.55f*e;            // debris crackle
    x+=th.sine(28+95*te)*te*1.6f; x+=rum(w,lpa(45))*9*e*(1-expf(-t*9));                // thump + rolling rumble
    if(t<0.012f) x+=w*(1-t/0.012f)*1.4f;
    b[i]=sat(x*1.5f); e*=de; ce*=dce; te*=dte; }
  finish(b,sec*0.35f);
}
static void build_sfx(){
  explosion(SFX_EXPLODE,2.4f,0.5f,5200,0x1234567);
  explosion(SFX_EXPLODE_BIG,4.2f,1.1f,3400,0x7654321);
  { auto&b=alloc(SFX_LAUNCH,2.1f); Rng r{77}; SVF f,h; LP1 l; Osc o;            // ignition crack, then whoosh falling away
    for(size_t i=0;i<b.size();i++){ float t=i/SR,w=r.n(); float en=(1-expf(-t*60))*expf(-t*1.9f); float fc=500+3600*expf(-t*2.2f);
      if(!(i&15)) f.run(w,svg(fc),0.9f); else f.run(w,svg(fc),0.9f);
      float x=f.bp*1.5f*en+l(w,lpa(260))*3.5f*en; x+=o.sine(60+130*expf(-t*22))*expf(-t*9)*1.1f; h.run(w,0.6f,1.0f); x+=h.hp*expf(-t*45)*0.8f; b[i]=sat(x*1.6f); } finish(b,0.5f); }
  { auto&b=alloc(SFX_BULLET_HIT,0.22f); Rng r{99}; Osc a,c,d; for(size_t i=0;i<b.size();i++){ float t=i/SR; b[i]=r.n()*expf(-t*160)+0.5f*(a.sine(1870)+0.7f*c.sine(2790)+0.5f*d.sine(4310))*expf(-t*34)+a.sine(0)*0; } finish(b,0.05f); }
  { auto&b=alloc(SFX_HURT,0.75f); Rng r{101}; LP1 l; Osc a,c; for(size_t i=0;i<b.size();i++){ float t=i/SR,w=r.n(); b[i]=sat(1.8f*(l(w,lpa(1400))*2*expf(-t*13)+a.sine(55+90*expf(-t*25))*expf(-t*8)*1.2f+c.pulse(317,0.3f)*expf(-t*18)*0.2f+w*expf(-t*90)*0.7f)); } finish(b,0.2f); }
  { auto&b=alloc(SFX_FLARE,0.9f); Rng r{103}; SVF f; Osc o; for(size_t i=0;i<b.size();i++){ float t=i/SR,w=r.n(); f.run(w,svg(1500+4200*expf(-t*5)),0.8f); b[i]=o.sine(110+260*expf(-t*40))*expf(-t*30)*1.1f+f.bp*1.1f*(1-expf(-t*120))*expf(-t*5.5f)*(0.75f+0.25f*r.u()); } finish(b,0.3f); }
  { auto&b=alloc(SFX_BOOM,2.6f); Rng r{105}; LP1 l,m; Osc o; for(size_t i=0;i<b.size();i++){ float t=i/SR,w=r.n(),x=0; // N-wave: two cracks
      for(int k=0;k<2;k++){ float u=t-k*0.11f; if(u>0) x+=(w*expf(-u*130)*0.7f+m(w,lpa(300))*2.0f*expf(-u*16)+sinf(TAU*42*u)*expf(-u*7)*1.1f)*(k?0.8f:1.0f); }
      x+=l(w,lpa(70))*7*expf(-t*1.9f)*(1-expf(-t*12)); b[i]=sat(x*1.5f); } finish(b,0.9f); }
  { auto&b=alloc(SFX_FLYBY,2.4f); Rng r{107}; SVF f; LP1 l; Osc a,c; for(size_t i=0;i<b.size();i++){ float t=i/SR-0.75f,w=r.n(); float dop=1.0f-0.32f*tanhf(t*5.0f); float en=t<0?expf(t*5.5f):expf(-t*2.4f);
      f.run(w,svg(900*dop),0.7f); b[i]=sat(1.7f*en*(f.bp*1.3f+l(w,lpa(210*dop))*4+0.13f*a.saw(1240*dop)+0.09f*c.sine(1874*dop))); } finish(b,0.6f); }
  { auto&b=alloc(SFX_UI_MOVE,0.07f); Osc o; for(size_t i=0;i<b.size();i++){ float t=i/SR; b[i]=(o.pulse(1320,0.5f)*0.4f+0.6f*sinf(TAU*1320*t))*(1-expf(-t*2500))*expf(-t*70); } finish(b,0.02f); }
  { auto&b=alloc(SFX_UI_SELECT,0.4f); Osc o,q; for(size_t i=0;i<b.size();i++){ float t=i/SR,f=t<0.07f?880:1318.5f; float u=t<0.07f?t:t-0.07f; b[i]=(0.6f*o.sine(f)+0.3f*q.pulse(f,0.25f))*(1-expf(-u*2500))*expf(-u*(t<0.07f?18:12)); } finish(b,0.1f); }
  { auto&b=alloc(SFX_KILL,0.75f); const float n[3]={76,81,88}; Osc o[3],q[3]; for(size_t i=0;i<b.size();i++){ float t=i/SR,x=0; for(int k=0;k<3;k++){ float u=t-k*0.075f; if(u>0) x+=(0.6f*o[k].sine(midi(n[k]))+0.25f*q[k].saw(midi(n[k])))*(1-expf(-u*1500))*expf(-u*7); } b[i]=x; } finish(b,0.2f); }
  { auto&b=alloc(SFX_WAVE,2.0f); const float n[4]={45,57,64,69}; Osc o[4][2]; SVF f; Rng r{109}; LP1 l; for(size_t i=0;i<b.size();i++){ float t=i/SR,x=0; for(int k=0;k<4;k++) x+=o[k][0].saw(midi(n[k]+0.07f))+o[k][1].saw(midi(n[k]-0.07f));
      f.run(x*0.2f,svg(300+5200*expf(-t*2.8f)),0.8f); b[i]=sat(1.4f*(f.lp*(1-expf(-t*200))*expf(-t*1.8f)+l(r.n(),lpa(160))*3*expf(-t*8))); } finish(b,0.6f); }
  { auto&b=alloc(SFX_ENEMY_GUN,0.42f); Rng r{111}; LP1 l,m; float e=0,g=1; for(size_t i=0;i<b.size();i++){ float t=i/SR; if(t<0.32f&&i%800==0){ e=1; g=0.75f+0.25f*r.u(); } float w=r.n(); b[i]=sat(2.2f*(l(w,lpa(1500))*e*g*1.5f+m(w,lpa(220))*3*e)); e*=0.9955f; } finish(b,0.08f); }
}

// ---------------------------------------------------------------- shared state
static std::atomic<float> T_in{0},T_thr{0},T_burn{0},T_spd{0},T_g{1},T_gun{0},T_warn{0},T_mus{0},T_master{0.8f};
static std::atomic<int> T_lock{0},T_tone{0};
struct Play { int id; float vol,pan,pitch; };
static Play ring[64]; static std::atomic<unsigned> ring_w{0},ring_r{0};
struct Voice { const float *b; size_t n; double p; float step,l,r; };
static Voice vox[32]; static bool synth_ok=false,device_ok=false; static AudioStream stream;

// ---------------------------------------------------------------- music: 40 bars, 140 bpm, a minor
struct Seq {
  double pos=0; int step=-1; Rng r{0xBEEF};
  float kick=0,kt=9,sn=0,hat=0,hatd=0.99f,crash=0,tom=0,tomf=100,duck=0; Osc ok,os,ot;
  Osc b1,b2,b3; float bf=55,be=0,ba=0; SVF bflt;
  Osc a1; float af=440,ae=0; SVF aflt;
  Osc p[3][3]; float pf[3]={220,262,330}; SVF pl,pr; float pa=0;
  Osc l1,l2,l3; float lf=440,lt=440,le=0,lg=0,lvib=0; int lhold=0; SVF lflt; SVF snf; LP1 hh;
  float dl[32768]={},dr[32768]={}; int dp=0; float gain=0;
  void tick(int s);
  void sample(float &L,float &R);
};
static Seq mus;
// roots per bar and chord thirds/fifths as semitone offsets
static const int prog_root[8]={45,41,48,43, 45,41,38,40};
static const int prog_third[8]={3,4,4,4, 3,4,3,4};
// lead melodies, one entry per 8th note over 4 bars. 0 = rest, -1 = hold
static const signed char leadA[32]={76,-1,-1,74,72,-1,74,-1, 72,-1,69,-1,-1,-1,69,71, 72,-1,-1,71,67,-1,72,-1, 74,-1,-1,-1,71,-1,67,-1};
static const signed char leadB[32]={81,-1,-1,79,76,-1,79,-1, 77,-1,76,-1,72,-1,-1,-1, 74,-1,77,-1,81,-1,79,77, 76,-1,-1,-1,80,-1,83,-1};
void Seq::tick(int s){
  int bar=s/16,st=s%16,sec=bar/4,c=bar%8; int root=prog_root[c],th=prog_third[c];
  // sections (4 bars each): 0 intro, 1-2 groove, 3-4 lead A, 5 breakdown, 6 groove, 7-9 full lead
  bool drums=sec!=0&&sec!=5,full=sec>=7,lead=(sec==3||sec==4||full),fill=(bar%4==3&&st>=12);
  bool k=false;
  if(drums) k=(st%4==0)||(full&&st==14&&bar%2);
  else k=(sec==0)?(bar>=2&&st%4==0):(bar%4==3&&(st%4==0||(st>=8&&st%2==0)));
  if(k){ kick=1; kt=0; duck=1; ok.p=0; }
  if(drums&&(st==4||st==12)) sn=1;
  if(sec==5&&bar%4==3&&st>=8) sn=0.35f+0.05f*(st-8);
  if(fill&&drums){ tom=1; tomf=190-(st-12)*28; }
  if(drums||(sec==5&&bar%4>=2)){ if(st%4==2){ hat=0.8f; hatd=0.99965f; } else if(st%2==0||full||sec>=3){ hat=st%2?0.22f:0.42f; hatd=0.9984f; } }
  if(st==0&&bar%8==4) crash=1; 
  if(st==0&&(bar==12||bar==28)) crash=1;
  if(sec!=5&&!(sec==0&&bar<2)){ static const char pat[17]="x.xxx.xxx.xxx.xo"; if(pat[st]!='.'){ bf=midi(root-12+(pat[st]=='o'||(st%4==3&&full)?12:0)); be=1; ba=1; } }
  { static const int ar[16]={0,1,2,3,2,1,3,2,0,2,1,3,2,3,1,2}; int off[4]={0,th,7,12}; af=midi(root+24+off[ar[st]]+(root<43?12:0)); ae=(sec==0&&bar<2)?0.6f:1; }
  if(st==0){ pf[0]=midi(root+12); pf[1]=midi(root+12+th); pf[2]=midi(root+19); }
  pa=(sec==5)?1.0f:(sec==0?0.55f:(full?0.6f:0.4f));
  if(lead&&st%2==0){ const signed char *m=(sec==4||sec==8)?leadB:leadA; int root4=bar%8>=4; if(sec==3||sec==7) m=root4?leadB:leadA; else if(sec==9) m=root4?leadB:leadA; 
    int n=m[(bar%4)*8+st/2]; if(n>0){ lt=midi(n); if(lg<0.05f) lf=lt; lg=1; le=1; } else if(n==0) lg=0; }
  if(!lead) lg=0;
}
void Seq::sample(float &L,float &R){
  const double spt=SR*60.0/140.0/4.0; int s=(int)(pos/spt); if(s!=step){ step=s; tick(s%640); }
  pos+=1; if(pos>=spt*640){ pos-=spt*640; step=-1; }
  float w=r.n(),x=0;
  // drums
  float kd=ok.sine(46+190*expf(-kt*38)+700*expf(-kt*420))*kick; kt+=1/SR; if(kt>0.09f) kick*=0.99972f; x+=sat(kd*1.6f)*0.44f;
  snf.run(w,0.13f,0.9f); x+=(snf.bp*0.9f+snf.hp*0.35f+os.sine(188)*0.5f*sn)*sn*0.48f; sn*=0.99978f;
  float hx=w-hh(w,0.62f); float H=hx*hat*0.42f; hat*=hatd; float C=hx*crash*0.22f; crash*=0.99997f;
  x+=ot.sine(tomf*(0.7f+0.5f*tom))*tom*0.42f; tom*=0.99968f;
  duck*=0.99983f; float sc=1-0.72f*duck;
  // bass
  float bo=b1.saw(bf*1.003f)+b2.saw(bf*0.997f)+b3.pulse(bf*0.5f,0.5f)*0.8f; bflt.run(bo*0.33f,svg(190+2900*be*be),0.55f); float bs=sat(bflt.lp*2.1f)*0.27f*ba*sc; be*=0.99972f; ba*=0.99990f; x+=bs;
  // arp into ping-pong delay
  aflt.run(a1.pulse(af,0.28f),svg(700+3400*ae),0.7f); float ar=aflt.lp*ae*0.19f; ae*=0.99974f;
  // pad
  float pL=0,pR=0; for(int i=0;i<3;i++){ float a=p[i][0].saw(pf[i]*1.006f),b=p[i][1].saw(pf[i]*0.9945f),c=p[i][2].saw(pf[i]); pL+=a+c*0.6f; pR+=b+c*0.6f; }
  float pg=svg(900+700*pa); pl.run(pL,pg,1.1f); pr.run(pR,pg,1.1f);
  // lead
  lf+=(lt-lf)*0.0016f; lvib+=5.4f/SR; if(lvib>=1)lvib-=1; float lh=lf*(1+0.0045f*sinf(TAU*lvib)*(1-le)); le*=0.99992f;
  static float lamp=0; lamp+=((lg>0?0.62f+0.38f*le:0)-lamp)*0.0025f; lg=lg>0?lg:0;
  float lo=l1.saw(lh*1.004f)+l2.saw(lh*0.996f)+0.6f*l3.pulse(lh*0.5f,0.4f); lflt.run(lo*0.3f,svg(1500+2300*le),0.75f); float ld=lflt.lp*lamp*0.46f;
  int d3=(int)(spt*3),d2=(int)(spt*2); float eL=dl[(dp-d3)&32767],eR=dr[(dp-d2)&32767]; dl[dp]=ar*0.75f+ld*0.45f+eR*0.38f; dr[dp]=ar*0.35f+ld*0.35f+eL*0.38f; dp=(dp+1)&32767;
  float es=0.35f+0.65f*sc;
  L=x+H*0.8f+C+(ar*0.75f+eL*0.7f)*es+pl.lp*0.10f*pa*sc+ld*0.95f;
  R=x+H*1.1f+C*0.9f+(ar*0.95f+eR*0.7f)*es+pr.lp*0.10f*pa*sc+ld*0.95f;
}

// ---------------------------------------------------------------- mixer
static struct {
  float in,thr,burn,spd,g,gun,mus,master=0.8f; Rng r{0xC0FFEE},q{0xFACADE};
  LP1 roarL,roarR,roar2L,roar2R,sub,sub2,midL,midR,windL,windR,buf,buf2,crkL; SVF hissL,hissR,gb,gt; float crk=0,crg=0,wob=0,wobT=0;
  Osc w[4]; float gphase=0,ge=0,gj=1; Osc gth; LP1 glow; float gtail=0;
  Osc lock1,warnO,toneO; float lt=0,wt=0,tt=0,la=0,wa=0,ta=0; float env=0;
} M;

static void pull_plays(){
  unsigned r=ring_r.load(std::memory_order_relaxed),w=ring_w.load(std::memory_order_acquire);
  for(;r!=w;r++){ Play p=ring[r&63]; if(p.id<0||p.id>=SFX_COUNT||p.vol<=0.001f) continue;
    int slot=0; float best=-1; for(int i=0;i<32;i++){ if(!vox[i].b){ slot=i; break; } float prog=(float)(vox[i].p/vox[i].n)+1.0f/(1+20*(vox[i].l+vox[i].r)); if(prog>best){ best=prog; slot=i; } }
    float a=(clampf(p.pan,-1,1)+1)*0.25f*3.14159265f,g=clampf(p.vol,0,1.5f)*sfx_gain[p.id];
    vox[slot]={sfx[p.id].data(),sfx[p.id].size(),0,clampf(p.pitch,0.25f,4),cosf(a)*1.2f*g,sinf(a)*1.2f*g}; }
  ring_r.store(r,std::memory_order_release);
}

void audio_render(float *out,int frames){
  if(!synth_ok){ for(int i=0;i<frames*2;i++)out[i]=0; return; }
  pull_plays();
  const float t_in=T_in,t_thr=T_thr,t_burn=T_burn,t_spd=T_spd,t_g=T_g,t_gun=T_gun,warn=T_warn,t_mus=T_mus,t_master=T_master; const int lock=T_lock,tone=T_tone;
  const float A=lpa(3.0f),Af=lpa(25.0f),kc=dec(0.0035f),ga=lpa(1100);
  // filter coefficients only move slowly: recompute per block chunk of 32
  float a1=0,a2=0,ahis=0,awind=0;
  for(int i=0;i<frames;i++){
    M.in+=(t_in-M.in)*A*1.5f; M.thr+=(t_thr-M.thr)*A*0.5f; M.burn+=(t_burn-M.burn)*A; M.spd+=(t_spd-M.spd)*A; M.g+=(t_g-M.g)*A*2; M.gun+=(t_gun-M.gun)*Af*4; M.mus+=(t_mus-M.mus)*A*0.6f; M.master+=(t_master-M.master)*A*2;
    float sp=clampf(M.spd/500,0,1.6f);
    if((i&31)==0){ a1=lpa(170+520*M.thr+200*M.burn); a2=lpa(900+2200*M.thr); ahis=svg(1800+2600*M.thr); awind=lpa(350+2300*sp); if(M.q.u()<0.004f) M.wobT=M.q.n(); }
    float L=0,R=0,nL=M.r.n(),nR=M.q.n(),nC=(nL+nR)*0.7f;
    if(M.in>0.0005f){
      M.wob+=(M.wobT-M.wob)*0.00006f; float am=(0.18f+0.24f*M.thr)*(1+0.18f*M.wob);
      float mono=nC*0.75f;
      float rl=M.roar2L(M.roarL(mono+nL*0.5f,a1),a1),rr=M.roar2R(M.roarR(mono+nR*0.5f,a1),a1);
      float su=M.sub2(M.sub(nC,lpa(75)),lpa(75))*9.0f;
      float eL=rl*2.6f*am,eR=rr*2.6f*am;
      eL+=M.midL(nL,a2)*0.17f*am; eR+=M.midR(nR,a2)*0.17f*am;
      M.hissL.run(nL,ahis,1.2f); M.hissR.run(nR,ahis,1.2f); eL+=M.hissL.bp*0.05f*am; eR+=M.hissR.bp*0.05f*am;
      // turbine partials, slightly inharmonic, spool with rpm
      float f=620+1750*M.thr+25*M.wob; float wh=M.w[0].sine(f)*0.5f+M.w[1].sine(f*1.503f)*0.28f+M.w[2].sine(f*2.017f)*0.2f+M.w[3].sine(f*3.31f)*0.08f; wh*=(0.018f+0.018f*M.thr)*(1-0.5f*M.burn); eL+=wh; eR+=wh*0.9f;
      // afterburner: sub rumble + random pressure spikes = crackle
      if(M.r.u()<0.0045f*M.burn) M.crg=0.4f+M.r.u(); M.crg*=kc; M.crk=M.crkL(nC*M.crg,lpa(1500))*2.4f;
      float ab=0.75f*M.burn*(su*0.19f+M.crk*0.36f+rl*0.75f); eL+=ab; eR+=0.75f*M.burn*(su*0.19f+M.crk*0.30f+rr*0.75f);
      // wind + airframe buffet
      float wg=0.16f*sp*sp+0.02f*sp; eL+=M.windL(nL,awind)*wg; eR+=M.windR(nR,awind)*wg;
      float bg=clampf((fabsf(M.g)-4.5f)/5.0f,0,1); float bf=M.buf2(M.buf(M.q.n(),lpa(38)),lpa(60))*10*bg*bg; bf*=0.75f+0.25f*sinf(TAU*13*(M.tt)); eL+=bf*0.4f; eR+=bf*0.4f;
      // cannon: 100 discrete shots/s, noise crack over a pitched thump, then an echo tail
      M.gphase+=100/SR; if(M.gphase>=1){ M.gphase-=1; M.ge=M.gun; M.gj=0.7f+0.45f*M.r.u(); }
      float gu=0; if(M.ge>0.0005f||M.gtail>0.0005f){ M.gb.run(nC,0.085f,0.8f); M.gt.run(nC,0.32f,1.0f); float body=M.glow(nC,ga);
        gu=M.ge*M.gj*(body*2.0f+M.gb.bp*2.4f+M.gt.bp*1.3f)+M.gth.sine(100)*0.20f*M.gun; M.ge*=0.9925f;
        if(M.gun>M.gtail) M.gtail=M.gun; M.gtail*=0.99991f; gu+=M.gb.bp*M.gtail*(1-M.gun)*0.35f; gu=sat(gu*2.0f)*0.55f; }
      eL+=gu; eR+=gu*0.93f;
      // cockpit tones. envelopes are smoothed so gating never clicks
      M.lt+=1/SR; if(M.lt>=0.24f)M.lt-=0.24f; float lg=lock==2?1:(lock==1?(M.lt<0.07f?1:0):0); M.la+=(lg-M.la)*0.006f;
      float lo=M.lock1.sine(lock==2?1480:1050); float tn=(lo+0.25f*lo*lo*lo)*M.la*0.085f;
      float per=0.42f-0.35f*clampf(warn,0,1); M.wt+=1/SR; if(M.wt>=per)M.wt=0; M.wa+=((warn>0.001f&&M.wt<per*0.5f?1:0)-M.wa)*0.008f; tn+=sat(M.warnO.pulse(1900,0.5f)*0.8f)*M.wa*(0.085f+0.05f*warn);
      M.tt+=1/SR; if(M.tt>=1)M.tt-=1; float tf=700,tg=0; if(tone&2){ float u=fmodf(M.tt,0.5f); tg=u<0.40f; tf=u<0.2f?620+1400*u:900; } else if(tone&1){ float u=fmodf(M.tt,0.2f); tg=u<0.13f; tf=430; }
      M.ta+=(tg-M.ta)*0.006f; float to=M.toneO.pulse(tf,0.5f); tn+=to*M.ta*0.095f;
      L+=(eL+tn)*M.in; R+=(eR+tn)*M.in;
    }
    for(int v=0;v<32;v++){ Voice&V=vox[v]; if(!V.b)continue; size_t k=(size_t)V.p; if(k+1>=V.n){ V.b=nullptr; continue; } float fr=(float)(V.p-k),s=V.b[k]+(V.b[k+1]-V.b[k])*fr; L+=s*V.l; R+=s*V.r; V.p+=V.step; }
    if(M.mus>0.0005f){ float ml,mr; mus.sample(ml,mr); float g=M.mus*(0.72f-0.24f*M.in); L+=ml*g; R+=mr*g; }
    else if(t_mus<0.5f){ mus.pos=0; mus.step=-1; } // next toggle starts from the top
    L*=M.master; R*=M.master;
    // limiter: instant attack, 150ms release, then a soft knee as a safety net
    float pk=fmaxf(fabsf(L),fabsf(R)); M.env=pk>M.env?M.env+(pk-M.env)*0.12f:M.env*0.99986f; float g=M.env>0.75f?0.75f/M.env:1; L*=g; R*=g;
    auto knee=[](float x){ float a=fabsf(x); if(a<=0.75f) return x; a=0.75f+0.22f*(1-expf(-(a-0.75f)/0.22f)); return x<0?-a:a; };
    out[i*2]=knee(L); out[i*2+1]=knee(R);
  }
}

// ---------------------------------------------------------------- public api
void audio_synth_init(void){ if(synth_ok)return; build_sfx(); synth_ok=true; }
static void callback(void *buf,unsigned int frames){ audio_render((float*)buf,(int)frames); }
void audio_init(void){
  audio_synth_init(); InitAudioDevice(); if(!IsAudioDeviceReady()) return;
  SetAudioStreamBufferSizeDefault(1024); stream=LoadAudioStream(48000,32,2); if(!stream.buffer) return;
  SetAudioStreamCallback(stream,callback); PlayAudioStream(stream); device_ok=true;
}
void audio_update(const AudioState *s,float dt){
  (void)dt; auto ok=[](float v,float d){ return std::isfinite(v)?v:d; };
  T_in=s->in_game?1:0; T_thr=clampf(ok(s->throttle,0),0,1); T_burn=clampf(ok(s->burner,0),0,1); T_spd=clampf(ok(s->speed,0),0,1500); T_g=clampf(ok(s->g,1),-15,15);
  T_gun=s->gun&&s->in_game?1:0; T_lock=s->lock; T_warn=clampf(ok(s->missile_warn,0),0,1); T_tone=(s->stall?1:0)|(s->pull_up?2:0); T_mus=s->music?1:0; T_master=clampf(ok(s->master,0.8f),0,1);
}
void audio_play(int id,float vol,float pan,float pitch){
  if(!synth_ok||id<0||id>=SFX_COUNT||!std::isfinite(vol)||!std::isfinite(pan)||!std::isfinite(pitch)) return;
  unsigned w=ring_w.load(std::memory_order_relaxed); if(w-ring_r.load(std::memory_order_acquire)>=64) return; // full (or no device): drop
  ring[w&63]={id,vol,pan,pitch}; ring_w.store(w+1,std::memory_order_release);
}
void audio_close(void){ if(device_ok){ device_ok=false; StopAudioStream(stream); UnloadAudioStream(stream); } if(IsAudioDeviceReady()) CloseAudioDevice(); }
