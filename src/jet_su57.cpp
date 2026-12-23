// su-57 felon. everything is laid out by station s = meters behind the nose tip; z = s - S0.
#include "jet.h"
#include "mb.h"
static const float S0 = 10.3f;
static Vector3 V(float x, float y, float s){ return {x, y, s - S0}; }
static const Color SKIN={150,160,172,255}, METAL={122,121,120,150}, HOT={88,86,86,150}, DARK={22,23,26,60}, COCK={44,48,52,60};

// catmull-rom through a table of rows; column 0 is s
template<int N> static void row(const float (*t)[N], int n, float s, float *o){
  int i=0; while(i<n-2 && s>t[i+1][0]) i++;
  const float *p1=t[i], *p2=t[i+1], *p0=t[i?i-1:0], *p3=t[i+2<n?i+2:n-1];
  float h=p2[0]-p1[0], u=Clamp((s-p1[0])/h,0,1);
  for(int k=1;k<N;k++){
    float d=(p2[k]-p1[k])/h, d0=i?(p1[k]-p0[k])/(p1[0]-p0[0]):d, d1=i+2<n?(p3[k]-p2[k])/(p3[0]-p2[0]):d;
    float m1=d*d0>0?2*d*d0/(d+d0):0, m2=d*d1>0?2*d*d1/(d+d1):0; // harmonic mean = monotone, no overshoot
    if(!i) m1=d;
    float u2=u*u,u3=u2*u;
    o[k]=(2*u3-3*u2+1)*p1[k]+(u3-2*u2+u)*h*m1+(-2*u3+3*u2)*p2[k]+(u3-u2)*h*m2;
  }
}
// blended body:      s     W     edgeY  lens  spine ws    eng   bottom flat
static const float BODY[][9]={
  { 0.00f,0.03f,-0.16f,0.02f,0.00f,0.60f,0.00f,0.02f,2.0f},
  { 0.50f,0.21f,-0.14f,0.16f,0.00f,0.60f,0.00f,0.15f,2.0f},
  { 1.20f,0.41f,-0.11f,0.29f,0.00f,0.60f,0.00f,0.29f,2.0f},
  { 2.20f,0.62f,-0.07f,0.43f,0.00f,0.60f,0.00f,0.44f,2.0f},
  { 3.30f,0.80f,-0.02f,0.52f,0.00f,0.60f,0.00f,0.58f,2.1f},
  { 4.60f,0.94f, 0.00f,0.50f,0.02f,0.55f,0.00f,0.68f,2.3f},
  { 6.00f,1.02f, 0.02f,0.48f,0.18f,0.55f,0.00f,0.74f,2.6f},
  { 7.45f,1.08f, 0.03f,0.46f,0.34f,0.60f,0.00f,0.74f,3.0f},
  { 8.10f,1.90f, 0.03f,0.41f,0.40f,0.62f,0.04f,0.66f,4.0f},
  { 8.75f,2.66f, 0.03f,0.37f,0.42f,0.65f,0.10f,0.58f,5.0f},
  {10.00f,3.00f, 0.02f,0.31f,0.42f,0.65f,0.20f,0.50f,5.0f},
  {12.00f,3.05f, 0.00f,0.29f,0.36f,0.65f,0.29f,0.47f,5.0f},
  {14.00f,3.02f, 0.00f,0.26f,0.29f,0.60f,0.36f,0.43f,5.0f},
  {15.60f,2.92f, 0.00f,0.22f,0.24f,0.55f,0.38f,0.36f,5.0f},
  {16.50f,2.70f, 0.00f,0.17f,0.21f,0.50f,0.36f,0.30f,4.0f},
  {17.30f,1.05f, 0.00f,0.17f,0.17f,0.50f,0.12f,0.26f,3.0f},
  {18.50f,0.78f, 0.02f,0.16f,0.08f,0.40f,0.00f,0.18f,3.0f},
  {20.10f,0.40f, 0.05f,0.05f,0.00f,0.40f,0.00f,0.05f,3.0f}};
static const int NB=sizeof BODY/sizeof*BODY;
static const float ENG_X=1.68f;
static float top_y(const float*b,float x){ float u=fabsf(x)/b[1]; if(u>1)u=1; float e=1-u*u, g=(fabsf(x)-ENG_X)/0.62f;
  return b[2]+b[3]*e+b[4]*expf(-x*x/(b[5]*b[5]))*(1-u*u*u*u)+b[6]*expf(-g*g)*(1-powf(u,8)); }
static float bot_y(const float*b,float x){ float u=fabsf(x)/b[1]; if(u>1)u=1; return b[2]-b[7]*(1-powf(u,b[8])); }
static float body_top(float s,float x){ float b[9]; row(BODY,NB,s,b); return top_y(b,x); }
static float body_bot(float s,float x){ float b[9]; row(BODY,NB,s,b); return bot_y(b,x); }
static Ring body_ring(float s){ float b[9]; row(BODY,NB,s,b); Ring r; const int M=40;
  // hollow the belly out above the intakes so you look down a duct, not at the fuselage skin
  float duct=0.86f*Clamp((s-7.3f)/0.6f,0,1)*Clamp((11.8f-s)/1.6f,0,1);
  for(int i=0;i<=M;i++){ float x=b[1]*cosf(PI*i/M); r.push_back(V(x,top_y(b,x)+(i==0||i==M?0.012f:0),s)); }
  for(int i=0;i<=M;i++){ float x=-b[1]*cosf(PI*i/M); float q=(fabsf(x)-1.76f)/0.74f; float y=bot_y(b,x); y=Lerp(y,fmaxf(y,-0.02f),duct*expf(-powf(q*q,4))); r.push_back(V(x,y-(i==0||i==M?0.012f:0),s)); }
  return r; }

// lifting surface slice between chord fractions a..b of one airfoil, so control surfaces line up with the wing
static float foil_h(float x){ return x<0.35f?powf(x/0.35f,0.6f):1.0f-0.96f*powf((x-0.35f)/0.65f,1.4f); }
static void surf(MB&m,Vector3 rL,Vector3 rT,Vector3 tL,Vector3 tT,float t0,float t1,Vector3 up,float a,float b,int span=1){
  const int n=9; std::vector<Ring> rs;
  for(int k=0;k<=span;k++){ float w=(float)k/span; Vector3 L=Vector3Lerp(rL,tL,w),T=Vector3Lerp(rT,tT,w); float t=Lerp(t0,t1,w); Ring r;
    for(int i=0;i<=n;i++){ float q=(float)i/n; q=a==0?q*q:q; float x=a+(b-a)*q; r.push_back(Vector3Add(Vector3Lerp(L,T,x),Vector3Scale(up,foil_h(x)*t*0.5f+0.004f))); }
    for(int i=n;i>=0;i--){ float q=(float)i/n; q=a==0?q*q:q; float x=a+(b-a)*q; r.push_back(Vector3Add(Vector3Lerp(L,T,x),Vector3Scale(up,-foil_h(x)*t*0.5f-0.004f))); }
    rs.push_back(r); }
  m.loft(rs);
}
static void ball(MB&m,Vector3 c,float rx,float ry,float rz){ std::vector<Ring> r; for(int i=0;i<=10;i++){ float t=PI*i/10; float k=fmaxf(sinf(t),0.02f); r.push_back(ring(c.z-rz*cosf(t),c.x,c.y,rx*k,ry*k,ry*k,2,16)); } m.loft(r); }
static void box(MB&m,Vector3 c,Vector3 h){ m.loft({ring(c.z-h.z,c.x,c.y,h.x,h.y,h.y,12,16),ring(c.z+h.z,c.x,c.y,h.x,h.y,h.y,12,16)}); }

// canopy:           s     y0    hw    ht
static const float CAN[][4]={{3.35f,0.46f,0.05f,0.06f},{3.75f,0.42f,0.30f,0.32f},{4.25f,0.38f,0.44f,0.58f},{4.90f,0.38f,0.51f,0.76f},{5.55f,0.40f,0.52f,0.78f},{6.20f,0.44f,0.50f,0.68f},{7.00f,0.50f,0.42f,0.49f},{8.00f,0.55f,0.30f,0.27f},{9.20f,0.58f,0.14f,0.08f}};
static Ring can_ring(float s,float off,bool inner){ float c[4]; row(CAN,9,s,c); Ring r; const int M=20; float a=c[2]+off,h=c[3]+off;
  for(int i=0;i<=M;i++){ float t=PI*i/M; r.push_back(V(a*cosf(t),c[1]+h*powf(sinf(t),0.85f),s)); }
  if(inner) for(int i=M;i>=0;i--){ float t=PI*i/M; r.push_back(V((a-0.03f)*cosf(t),c[1]+(h-0.03f)*powf(sinf(t),0.85f),s)); }
  return r; }

static const Vector3 wRL={2.70f,0.02f,9.15f-S0}, wRT={2.70f,0.02f,16.55f-S0}, wTL={7.05f,-0.04f,14.02f-S0}, wTT={7.05f,-0.04f,15.45f-S0};
static Vector3 mir(Vector3 v){ v.x=-v.x; return v; }

static void nacelle(MB&m){
  //                   s     cx    cy     hw    ht    hb    e
  static const float N[][7]={{ 8.05f,1.72f,-0.62f,0.57f,0.55f,0.52f,7.0f},{ 9.0f,1.72f,-0.62f,0.62f,0.60f,0.57f,6.0f},{11.0f,1.71f,-0.57f,0.68f,0.64f,0.62f,4.2f},{13.5f,1.69f,-0.44f,0.72f,0.68f,0.66f,3.0f},{15.6f,ENG_X,-0.32f,0.72f,0.70f,0.68f,2.3f},{17.15f,ENG_X,-0.26f,0.66f,0.66f,0.66f,2.0f}};
  auto rk=[](Ring r,float cx,float cy,float k){ for(auto&v:r) v.z+=k*(-(v.y-cy)*0.85f+(v.x-cx)*0.45f); return r; }; // top + inboard lip forward
  auto at=[&](float s,float in){ float q[7]; row(N,6,s,q); float k=Clamp(1-(s-8.05f)/2.2f,0,1); return rk(ring(s-S0,q[1],q[2],q[3]-in,q[4]-in,q[5]-in,q[6],40),q[1],q[2],k); };
  std::vector<Ring> o; for(float s=8.05f;s<17.2f;s+=0.35f) o.push_back(at(s,0)); o.push_back(at(17.15f,0));
  m.cur=SKIN; m.loft(o,false,true);
  m.cur=DARK; { Ring a=at(8.05f,0),b=at(8.09f,0.045f); m.cur={120,126,134,255}; m.loft({a,b},false,false); m.cur={74,78,84,60}; Ring c=at(8.45f,0.06f); m.loft({b,c},false,false);
    m.cur={40,42,46,60}; Ring d=at(9.1f,0.09f); m.loft({c,d},false,false); m.cur={12,12,14,60}; Ring e=at(10.6f,0.14f); m.loft({d,e},false,true); }
}
static void nozzle(MB&m){ // long convergent-divergent petals with a sawtooth lip
  const float cx=ENG_X, cy=-0.26f; const int P=15,n=P*4;
  auto r=[&](float s,float rad,float saw,float rib){ Ring q; for(int i=0;i<n;i++){ float t=2*PI*i/n; int k=i%4; float a=k==0?0:(k==2?1:0.5f); float R=rad*(1-rib*(k==0)); q.push_back(V(cx+R*cosf(t),cy+R*sinf(t),s+saw*a)); } return q; };
  m.cur={104,106,110,150}; m.loft({r(17.10f,0.655f,0,0),r(17.45f,0.655f,0,0)},false,false);
  m.cur=METAL; m.loft({r(17.45f,0.655f,0,0.0f),r(17.50f,0.635f,0,0.03f),r(18.05f,0.61f,0,0.035f)},false,false);
  m.cur=HOT; m.loft({r(18.05f,0.61f,0,0.035f),r(18.09f,0.59f,0,0.03f),r(18.72f,0.50f,0.17f,0.02f)},false,false);
  m.cur={34,31,31,60}; m.loft({r(18.72f,0.50f,0.17f,0.02f),r(18.70f,0.475f,0.16f,0),r(18.0f,0.43f,0,0)},false,false);
  m.cur={17,16,16,60}; m.loft({r(18.0f,0.43f,0,0),r(17.3f,0.50f,0,0)},false,false); m.cur={34,28,26,60}; m.fan(r(17.35f,0.50f,0,0),false);
  m.cur={50,46,44,60}; m.cyl(V(cx,cy,17.35f),V(cx,cy,17.75f),0.17f,0.03f,14);
}

static const char *PAINT = R"(
float sdStar5(vec2 p,float r,float rf){ const vec2 k1=vec2(0.809016994,-0.587785252); const vec2 k2=vec2(-0.809016994,-0.587785252);
  p.x=abs(p.x); p-=2.0*max(dot(k1,p),0.0)*k1; p-=2.0*max(dot(k2,p),0.0)*k2; p.x=abs(p.x); p.y-=r;
  vec2 ba=rf*vec2(-k1.y,k1.x)-vec2(0,1); float h=clamp(dot(p,ba)/dot(ba,ba),0.0,r); return length(p-ba*h)*sign(p.y*ba.x-p.x*ba.y); }
vec3 star(vec3 c,vec2 q,float r){ float d=sdStar5(q,r,0.40); float w=0.012;
  c=mix(c,vec3(0.10,0.18,0.45),1.0-smoothstep(r*0.20-w,r*0.20+w,d)); c=mix(c,vec3(0.93),1.0-smoothstep(r*0.12-w,r*0.12+w,d)); return mix(c,vec3(0.78,0.07,0.08),1.0-smoothstep(-w,w,d)); }
float box2(vec2 p,vec2 c,vec2 h){ vec2 d=abs(p-c)-h; return step(max(d.x,d.y),0.0); }
// seven segment digit in a 0.6x1 cell centred on 0
float digit(vec2 p,int n){ int m=n==0?63:n==5?109:n==2?91:n==7?7:6; float o=0.0; float t=0.075;
  if((m&1)!=0) o=max(o,box2(p,vec2(0,0.43),vec2(0.30,t))); if((m&2)!=0) o=max(o,box2(p,vec2(0.24,0.22),vec2(t,0.28)));
  if((m&4)!=0) o=max(o,box2(p,vec2(0.24,-0.22),vec2(t,0.28))); if((m&8)!=0) o=max(o,box2(p,vec2(0,-0.43),vec2(0.30,t)));
  if((m&16)!=0) o=max(o,box2(p,vec2(-0.24,-0.22),vec2(t,0.28))); if((m&32)!=0) o=max(o,box2(p,vec2(-0.24,0.22),vec2(t,0.28)));
  if((m&64)!=0) o=max(o,box2(p,vec2(0),vec2(0.30,t))); return o; }
float ln1(float x,float w){ float f=fwidth(x)+1e-4; return 1.0-smoothstep(w,w+f,abs(x)); }
vec3 paint(vec3 p,vec3 n,vec3 base){
  n=-n; // mb lofts here wind inward
  float s=p.z+10.3, ax=abs(p.x);
  bool fin=p.y>0.42 && ax>2.2 && s>14.3;
  // blocky camo, two pixel sizes so the edges look properly digital
  vec2 q=fin?vec2(p.z,p.y*1.2+7.0):vec2(p.z,p.x);
  vec2 g=floor(q/0.17)*0.17, G=floor(q/0.51)*0.51;
  float v=0.68*fbm(G*vec2(0.36,0.62)+3.7)+0.32*fbm(g*vec2(0.55,0.9)+9.1);
  v+=(hash21(g+0.5)-0.5)*0.045;
  vec3 lt=vec3(0.60,0.66,0.72), md=vec3(0.40,0.47,0.55), dk=vec3(0.215,0.265,0.335);
  vec3 c=v>0.525?dk:(v>0.44?md:lt);
  vec3 under=vec3(0.68,0.74,0.79);
  if(!fin){ float e=(hash21(floor(p.zy/0.17)+2.0)-0.5)*0.22; float lo=s<8.0?-0.10:-0.42; if(ax<0.6&&s>8.0&&p.y<-0.15) c=under; if(n.y<-0.25||p.y<lo+e) c=under; }
  // radome, dielectric leading edges and tips
  vec3 pale=vec3(0.76,0.79,0.81);
  if(s<2.15) c=mix(pale,c,0.0);
  if(ax>2.95&&s<16.7&&!fin){ float le=9.42+(ax-2.95)*1.12; float d=s-le; if(d<0.34) c=mix(pale,under,0.3); c*=1.0-0.45*ln1(d-0.34,0.008); }
  if(fin){ float d=s-(14.95+(p.y-0.25)*1.10); if(d<0.22||p.y>2.22) c=pale*0.95; }
  if(ax>2.8&&s>15.7&&p.y<0.35){ float d=s-(15.95+(ax-2.75)*1.12); if(d<0.24&&d>-0.5&&ax>3.0+0.0*s&&s>16.75-0.2) c=pale*0.93; }
  // panel lines
  float L=0.0; bool flat_=abs(n.y)>0.45;
  if(s<8.0){ L=max(L,ln1(s-2.15,0.012)); L=max(L,ln1(s-3.15,0.006)); L=max(L,ln1(s-7.3,0.007)); if(n.y<0.0) L=max(L,ln1(s-5.2,0.006)); }
  else if(!fin){ float saw=abs(fract(p.x*1.25)-0.5)*0.24;
    if(ax<3.0){ L=max(L,ln1(s-10.2-saw,0.006)); L=max(L,ln1(s-12.4-saw,0.007)); L=max(L,ln1(s-14.6+saw,0.007)); L=max(L,ln1(s-16.4,0.007)); if(flat_){ L=max(L,ln1(ax-0.92,0.007)); L=max(L,ln1(ax-2.45,0.007)); } }
    else if(s<16.7){ L=max(L,ln1(ax-4.35,0.006)*step(s,16.0)); L=max(L,ln1(ax-5.8,0.006)); L=max(L,ln1(s-(13.2+ax*0.36),0.006)); L=max(L,ln1(s-(10.9+ax*0.65),0.005)); } }
  c*=1.0-0.42*L;
  vec2 cell=floor(vec2(p.x,p.z)*vec2(1.25,0.8)); c*=0.965+0.07*hash21(cell+11.0);
  c*=0.93+0.14*fbm(vec2(p.x*3.0+p.y*2.0,p.z*0.7));
  c*=1.0-0.30*smoothstep(15.6,17.1,s)*exp(-pow((ax-1.68)/0.7,2.0))*fbm(vec2(p.x*7.0,p.z*1.3))*1.4;
  // insignia
  if(!fin&&abs(n.y)>0.5) c=star(c,vec2(ax-5.05,-(s-13.75)),0.44);
  if(fin) c=star(c,vec2(s-17.05,p.y-1.42),0.30);
  // bort number under the cockpit, blue with a white edge
  if(s>3.9&&s<5.9&&abs(n.x)>0.3&&p.y>-0.45&&p.y<0.35){ float u=(p.x>0.0?-1.0:1.0)*(s-4.85); vec2 t=vec2(u,p.y+0.10+(s-4.85)*0.0)/0.36; float d=0.0,o=0.0;
    for(int i=0;i<3;i++){ int k=i==0?0:(i==1?5:7); vec2 tp=t-vec2((float(i)-1.0)*0.85,0.0); d=max(d,digit(tp,k)); o=max(o,digit(tp*0.90,k)); }
    c=mix(c,vec3(0.90),o*0.8); c=mix(c,vec3(0.10,0.17,0.42),d); }
  return c;
}
)";

void jet_build_su57(JetModel *j){
  *j={}; j->name="SU-57 FELON"; j->length=20.1f; j->paint_glsl=PAINT; j->ext_stores=false;
  MB m; m.cur=SKIN;
  { std::vector<Ring> r; for(float s=0;s<20.05f;s+=(s<1.5f?0.12f:(s>7.2f&&s<9.2f)||(s>16.2f&&s<17.6f)?0.1f:0.22f)) r.push_back(body_ring(s)); r.push_back(body_ring(20.1f)); m.loft(r); }
  // everything on the right side first, then mirrored
  size_t k=m.mark();
  nacelle(m); m.cur=SKIN;
  surf(m,wRL,wRT,wTL,wTT,0.36f,0.07f,{0,1,0},0,0.80f,6);
  auto wp=[&](float w,bool te){ return te?Vector3Lerp(wRT,wTT,w):Vector3Lerp(wRL,wTL,w); };
  const float a0=0.52f,a1=0.95f;
  auto wt=[&](float w){ return Lerp(0.36f,0.07f,w); };
  surf(m,wp(0.05f,0),wp(0.05f,1),wp(a0-0.006f,0),wp(a0-0.006f,1),wt(0.05f),wt(a0),{0,1,0},0.806f,1); // inboard flaperon, fixed
  surf(m,wp(a1+0.005f,0),wp(a1+0.005f,1),wp(1,0),wp(1,1),wt(a1),wt(1),{0,1,0},0.80f,1);
  // stabilator boom outboard of the engine
  { std::vector<Ring> r; const float B[][4]={{12.6f,0.02f,0.02f,0},{13.6f,0.16f,0.15f,0},{15.2f,0.25f,0.25f,0},{16.8f,0.25f,0.25f,0},{17.9f,0.16f,0.18f,0},{18.5f,0.04f,0.05f,0}};
    for(float s=12.6f;s<18.51f;s+=0.295f){ float b[4]; row(B,6,s,b); r.push_back(ring(s-S0,2.56f,0.02f,b[1],b[2],b[2],2.6f,20)); } m.loft(r); }
  // fin pedestal
  { std::vector<Ring> r; for(int i=0;i<=12;i++){ float t=i/12.0f,w=fmaxf(sinf(PI*powf(t,0.8f)),0.03f); r.push_back(ring(14.1f+3.9f*t-S0,2.36f,0.10f,0.16f*w,0.27f*w,0.1f,2,16)); } m.loft(r); }
  // side weapon bay blister under the wing root
  { std::vector<Ring> r; for(int i=0;i<=14;i++){ float t=i/14.0f,w=fmaxf(powf(sinf(PI*t),0.7f),0.03f); r.push_back(ring(10.2f+4.6f*t-S0,2.78f,-0.06f,0.30f*w,0.05f,0.34f*w,1.5f,20)); } m.loft(r); }
  m.mirror(k);
  // irst ball + housing, offset to starboard, second (rear) sensor on the spine
  m.cur={60,64,70,60}; m.cyl(V(0.16f,body_top(3.0f,0.16f)-0.10f,3.02f),V(0.16f,body_top(3.0f,0.16f)+0.055f,3.02f),0.150f,0.140f,18);
  m.cur={36,30,44,150}; ball(m,V(0.16f,body_top(3.0f,0.16f)+0.07f,3.02f),0.125f,0.125f,0.125f);
  m.cur=DARK; ball(m,V(0,body_top(9.4f,0)+0.02f,9.4f),0.07f,0.07f,0.10f);
  m.cur={110,112,116,150}; m.cyl(V(0,-0.16f,-0.45f),V(0,-0.15f,0.10f),0.006f,0.018f,8);
  m.cur=DARK; m.cyl(V(0.66f,0.20f,4.55f),V(0.60f,0.22f,5.35f),0.05f,0.05f,10); // gun port
  // cockpit: dark tub skin, coaming, seat, pilot
  { m.cur=COCK; std::vector<Ring> r; for(float s=3.6f;s<6.45f;s+=0.2f){ float c[4]; row(CAN,9,s,c); Ring q; for(int i=0;i<=8;i++){ float x=(c[2]-0.03f)*(1-i/4.0f); q.push_back(V(x,body_top(s,x)+0.012f,s)); } for(int i=8;i>=0;i--){ float x=(c[2]-0.03f)*(1-i/4.0f); q.push_back(V(x,body_top(s,x)-0.03f,s)); } r.push_back(q); } m.loft(r);
    m.cur={30,32,35,60}; m.loft({ring(3.95f-S0,0,0.50f,0.24f,0.14f,0.1f,2.5f),ring(4.35f-S0,0,0.52f,0.36f,0.26f,0.1f,3),ring(4.52f-S0,0,0.52f,0.34f,0.23f,0.1f,3)});
    m.cur={34,58,50,60}; m.quad(V(-0.13f,0.80f,4.40f),V(0.13f,0.80f,4.40f),V(0.12f,0.98f,4.50f),V(-0.12f,0.98f,4.50f)); // hud glass
    m.cur={58,62,60,60}; box(m,V(0,0.68f,5.66f),{0.22f,0.26f,0.09f}); m.cur={36,38,40,60}; box(m,V(0,0.98f,5.62f),{0.15f,0.10f,0.08f});
    m.cur={86,96,78,60}; ball(m,V(0,0.62f,5.38f),0.23f,0.26f,0.17f); ball(m,V(0.22f,0.60f,5.18f),0.07f,0.07f,0.22f); ball(m,V(-0.22f,0.60f,5.18f),0.07f,0.07f,0.22f);
    m.cur={210,212,214,60}; ball(m,V(0,0.955f,5.36f),0.125f,0.135f,0.15f); m.cur={16,18,22,150}; ball(m,V(0,0.945f,5.28f),0.105f,0.085f,0.115f); m.cur={40,42,40,60}; ball(m,V(0,0.85f,5.24f),0.055f,0.075f,0.07f); }
  // canopy frames + the opaque fairing behind the glass
  m.cur={96,104,114,255};
  auto strip=[&](float s0,float s1,float off){ m.loft({can_ring(s0,off,true),can_ring((s0+s1)/2,off,true),can_ring(s1,off,true)}); };
  strip(4.18f,4.28f,0.014f); strip(6.18f,6.30f,0.014f);
  { std::vector<Ring> r; for(float s=6.26f;s<9.21f;s+=0.18f) r.push_back(can_ring(s,0.004f,false)); m.cur=SKIN; m.loft(r); }
  for(int sd=-1;sd<=1;sd+=2){ std::vector<Ring> r; m.cur={96,104,114,255}; for(float s=3.42f;s<6.3f;s+=0.18f){ float c[4]; row(CAN,9,s,c); float x=c[2]*sd,y=body_top(s,c[2]); r.push_back({V(x*1.04f,y-0.03f,s),V(x*1.03f,y+0.035f,s),V(x*0.95f,y+0.045f,s),V(x*0.94f,y-0.03f,s)}); } m.loft(r); }
  // ventral bays: dark wells with stores, revealed by the doors
  const float bay[2][2]={{8.75f,11.95f},{12.35f,15.55f}};
  for(auto&b:bay){ m.cur=DARK; float y0=body_bot(b[0],0)-0.006f,y1=body_bot(b[1],0)-0.006f; m.quad(V(-0.50f,y0,b[0]),V(0.50f,y0,b[0]),V(0.50f,y1,b[1]),V(-0.50f,y1,b[1])); }
  j->body=m.build(38);

  auto part=[&](MB&p,Vector3 piv,Vector3 ax,int ch,float deg){ JetPart q; q.mesh=p.build(38); q.pivot=piv; q.axis=Vector3Normalize(ax); q.ch=ch; q.max_deg=deg; j->part[j->nparts++]=q; };
  for(int sd=1;sd>=-1;sd-=2){ bool R=sd>0; auto M=[&](Vector3 v){ return R?v:mir(v); };
    auto flip=[&](MB&p){ if(!R){ for(auto&v:p.p) v.x=-v.x; for(size_t i=0;i+2<p.p.size();i+=3) std::swap(p.p[i],p.p[i+2]); } };
    { MB p; p.cur=SKIN; surf(p,wp(a0,0),wp(a0,1),wp(a1,0),wp(a1,1),wt(a0),wt(a1),{0,1,0},0.806f,1); flip(p); // aileron
      Vector3 h0=Vector3Lerp(wp(a0,0),wp(a0,1),0.80f),h1=Vector3Lerp(wp(a1,0),wp(a1,1),0.80f); part(p,M(h0),R?Vector3Subtract(h0,h1):Vector3Subtract(mir(h1),mir(h0)),R?CH_AIL_R:CH_AIL_L,22); }
    { MB p; p.cur=SKIN; surf(p,V(2.76f,0,15.95f),V(2.76f,0,19.05f),V(5.45f,-0.03f,18.75f),V(5.45f,-0.03f,19.55f),0.20f,0.05f,{0,1,0},0,1,4); flip(p);
      p.cur={100,104,110,255}; part(p,M(V(2.76f,0,17.75f)),{-1,0,0},R?CH_STAB_R:CH_STAB_L,24); }
    { MB p; p.cur=SKIN; float c=26*DEG2RAD; Vector3 up={cosf(c),-sinf(c),0}; float H=2.15f; Vector3 b={2.40f,0.28f,0}; auto F=[&](float h,float s){ return Vector3{b.x+h*tanf(c),b.y+h,s-S0}; };
      surf(p,F(0,14.98f),F(0,17.75f),F(H,17.28f),F(H,18.45f),0.19f,0.05f,up,0,1,4); flip(p); part(p,M(F(0,16.7f)),{(R?1:-1)*sinf(c),cosf(c),0},CH_RUD,20); }
    { MB p; p.cur=SKIN; Vector3 A=V(1.0f,0.03f,5.35f),B=V(2.72f,0.03f,8.36f),C=V(2.62f,0.03f,8.72f),D=V(1.02f,0.05f,7.50f); // levcon: knife edge outside, thick at the hinge
      std::vector<Ring> r; for(int i=0;i<=8;i++){ float w=i/8.0f; Vector3 e=Vector3Lerp(A,B,w),h=Vector3Lerp(D,C,w); float t=0.11f; Ring q; for(int n=0;n<=5;n++){ float x=n/5.0f; q.push_back(Vector3Add(Vector3Lerp(e,h,x),{0,0.006f+t*sqrtf(x)*(1-0.35f*w),0})); } for(int n=5;n>=0;n--){ float x=n/5.0f; q.push_back(Vector3Add(Vector3Lerp(e,h,x),{0,-0.006f-t*sqrtf(x)*(1-0.35f*w),0})); } r.push_back(q); }
      p.loft(r); flip(p); part(p,M(D),R?Vector3Subtract(C,D):Vector3Subtract(mir(D),mir(C)),CH_LEVCON,18); }
    { MB p; nozzle(p); flip(p); part(p,M(V(ENG_X,-0.26f,17.2f)),{-1,0,0},CH_TVC,14); }
    for(auto&b:bay){ MB p; p.cur=SKIN; float y0=body_bot(b[0],0)-0.018f,y1=body_bot(b[1],0)-0.018f; // sawtooth ends, stealth style
      p.plate({V(0.51f,y0,b[0]),V(0.25f,y0,b[0]-0.12f),V(0.006f,y0,b[0]),V(0.006f,y1,b[1]),V(0.25f,y1,b[1]+0.12f),V(0.51f,y1,b[1])},0.022f,{0,1,0}); flip(p); part(p,M(V(0.51f,(y0+y1)/2,0)),{0,0,(float)sd},CH_BAY,92); }
  }
  { MB c; c.cur=WHITE; std::vector<Ring> r; for(float s=3.35f;s<6.25f;s+=0.12f) r.push_back(can_ring(s,0,false)); r.push_back(can_ring(6.24f,0,false));
    for(size_t i=0;i+1<r.size();i++) for(size_t n=0;n+1<r[i].size();n++) c.quad(r[i][n],r[i+1][n],r[i+1][n+1],r[i][n+1]); // open bottom
    j->canopy=c.build(80); j->canopy_tint={150,138,96,70}; }
  j->nozzle[0]=V(-ENG_X,-0.26f,18.80f); j->nozzle[1]=V(ENG_X,-0.26f,18.80f); j->nozzle_r=0.47f;
  j->gun=V(0.68f,0.20f,4.45f);
  const Vector3 st[]={V(-0.27f,-0.72f,10.3f),V(0.27f,-0.72f,10.3f),V(-0.27f,-0.68f,13.9f),V(0.27f,-0.68f,13.9f),V(-2.78f,-0.52f,12.4f),V(2.78f,-0.52f,12.4f)};
  j->nstations=6; for(int i=0;i<6;i++) j->station[i]=st[i];
  j->tip[0]=mir(Vector3Lerp(wTL,wTT,0.7f)); j->tip[1]=Vector3Lerp(wTL,wTT,0.7f); j->eye=V(0,1.0f,5.10f);
}
