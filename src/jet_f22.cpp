// F-22A Raptor. 18.9m long, 13.56m span. stations: z = station - 9.4
#include "jet.h"
#include "mb.h"
#define V Vector3
// MB::loft winds inward for rings that run +Z / +X. paint() needs true outward normals, so flip those here
struct MBx : MB {
  void loft(const std::vector<Ring>&r,bool a=true,bool b=true){ size_t k=mark(); MB::loft(r,a,b); for(size_t i=k;i<p.size();i+=3) std::swap(p[i+1],p[i+2]); }
  // flat outline with a zigzag edge: fan around an explicit center instead of the first corner
  void door(V c0,const std::vector<V>&o,float t,V up){ V h=Vector3Scale(up,t*0.5f); size_t n=o.size(); auto A=[&](V v){return Vector3Add(v,h);}; auto B=[&](V v){return Vector3Subtract(v,h);};
    for(size_t i=0;i<n;i++){ V a=o[i],b=o[(i+1)%n]; Color k=cur; tri(A(c0),A(a),A(b)); tri(B(c0),B(b),B(a)); cur=k; quad(A(a),B(a),B(b),A(b)); } }
};
static const Color SKIN={128,128,128,255}, LITE={148,148,150,255}, METAL={106,101,97,150}, HOT={66,61,58,150}, BLACKM={14,14,16,60}, DARK={34,35,38,60}, WHT={215,215,215,60};

// thickness profile: thin biconvex-ish, x in 0..1
static float prof(float x){ return x<0.35f ? sqrtf(1-powf(1-x/0.35f,2))*0.75f+0.25f*(x/0.35f) : 1-powf((x-0.35f)/0.65f,1.5f)*0.95f; }
// slice of an airfoil section between chord fractions f0..f1
static Ring sec(V le,V te,float t,V up,float f0,float f1){
  Ring r; const int N=9; float x[N];
  for(int i=0;i<N;i++){ float k=(float)i/(N-1); if(f0<=0) k=k*k*0.6f+k*0.4f; x[i]=f0+(f1-f0)*k; }
  auto at=[&](float q,float s){ return Vector3Add(Vector3Lerp(le,te,q),Vector3Scale(up,s*prof(q)*t*0.5f)); };
  for(int i=0;i<N;i++) r.push_back(at(x[i],1));
  for(int i=N-1;i>=0;i--) r.push_back(at(x[i],-1));
  return r;
}
struct Surf { V rLE,rTE,tLE,tTE,up; float t0,t1;
  Ring at(float s,float f0,float f1) const { return sec(Vector3Lerp(rLE,tLE,s),Vector3Lerp(rTE,tTE,s),t0+(t1-t0)*s,up,f0,f1); }
  V pt(float s,float f) const { return Vector3Lerp(Vector3Lerp(rLE,tLE,s),Vector3Lerp(rTE,tTE,s),f); } };

// fuselage section with a hard chine at (+-w,yc). at/ab shape the top/bottom curve (1 = straight diamond, big = boxy)
static Ring chine(float z,float w,float yc,float ht,float hb,float at,float ab){
  Ring r; const int N=14;
  for(int i=0;i<N;i++){ float u=cosf(PI*i/N); r.push_back({u*w,yc+ht*(1-powf(fabsf(u),at)),z}); }
  for(int i=0;i<N;i++){ float u=-cosf(PI*i/N); r.push_back({u*w,yc-hb*(1-powf(fabsf(u),ab)),z}); }
  return r;
}
struct FS { float z,w,yc,ht,hb,at,ab; };
static const FS fus[]={
  {-9.42f,0.015f,-0.13f,0.012f,0.012f,1.6f,1.5f},{-9.1f,0.13f,-0.13f,0.105f,0.105f,1.7f,1.5f},{-8.6f,0.29f,-0.12f,0.225f,0.23f,1.7f,1.5f},
  {-7.9f,0.47f,-0.10f,0.355f,0.37f,1.7f,1.5f},{-7.2f,0.63f,-0.07f,0.455f,0.49f,1.7f,1.5f},{-6.4f,0.77f,-0.03f,0.54f,0.60f,1.75f,1.5f},
  {-5.5f,0.89f,0.02f,0.57f,0.70f,1.8f,1.6f},{-4.5f,0.98f,0.09f,0.52f,0.80f,1.8f,1.8f},{-3.6f,1.03f,0.17f,0.53f,0.92f,1.8f,2.2f},
  {-3.0f,1.05f,0.23f,0.73f,1.02f,1.7f,2.6f},{-2.3f,1.05f,0.30f,0.72f,1.12f,1.7f,3.2f},{-1.6f,1.04f,0.38f,0.62f,1.20f,1.7f,4.0f},
  {0,0.98f,0.45f,0.49f,0.9f,1.8f,4},{2,0.90f,0.45f,0.37f,0.8f,1.9f,4},{4,0.80f,0.40f,0.26f,0.7f,2,4},{6.0f,0.5f,0.30f,0.13f,0.5f,2,4}};

// nacelle/body half: 4 corners -> rounded polygon, with a notch in the belly for the main bay
struct NS { float z[4]; V ti,to,bo,bi; float r; bool bay; };
static void nac_ring(const NS &s,Ring &r){
  V c[4]={s.ti,s.to,s.bo,s.bi}; for(int i=0;i<4;i++) c[i].z=s.z[i];
  auto P=[&](V v){ r.push_back(v); };
  auto corner=[&](int i){ V a=c[(i+3)%4],b=c[i],d=c[(i+1)%4]; V e=Vector3Add(b,Vector3Scale(Vector3Normalize(Vector3Subtract(a,b)),s.r)),g=Vector3Add(b,Vector3Scale(Vector3Normalize(Vector3Subtract(d,b)),s.r));
    for(int k=0;k<=3;k++){ float t=k/3.0f; P(Vector3Lerp(Vector3Lerp(e,b,t),Vector3Lerp(b,g,t),t)); } };
  P(c[0]); P(Vector3Lerp(c[0],c[1],0.33f)); P(Vector3Lerp(c[0],c[1],0.66f)); corner(1); P(Vector3Lerp(c[1],c[2],0.5f)); corner(2);
  auto belly=[&](float x){ float t=(x-c[2].x)/(c[3].x-c[2].x); return Vector3Lerp(c[2],c[3],Clamp(t,0.1f,0.98f)); };
  V a=belly(0.98f),b=belly(0.07f); float up=s.bay?0.55f:0; V a2=a,b2=b; a2.y+=up; b2.y+=up; P(a);P(a2);P(b2);P(b); P(c[3]);
}
static void box(MBx&m,V c,V h){ Ring a={{c.x+h.x,c.y+h.y,c.z-h.z},{c.x-h.x,c.y+h.y,c.z-h.z},{c.x-h.x,c.y-h.y,c.z-h.z},{c.x+h.x,c.y-h.y,c.z-h.z}},b=a; for(auto&v:b)v.z=c.z+h.z; m.loft({a,b}); }
static void ball(MBx&m,V c,float rx,float ry,float rz){ std::vector<Ring> r; for(int i=0;i<=8;i++){ float t=PI*i/8; r.push_back(ring(c.z-rz*cosf(t),c.x,c.y,rx*sinf(t)+0.002f,ry*sinf(t)+0.002f,ry*sinf(t)+0.002f,2,14)); } m.loft(r); }

static JetPart part(MBx &m,V pivot,V axis,int ch,float deg,float crease=35){ JetPart p; p.mesh=m.build(crease); p.pivot=pivot; p.axis=Vector3Normalize(axis); p.ch=ch; p.max_deg=deg; return p; }
static V mx(V v){ v.x=-v.x; return v; }
// adds part + its mirror. axis is mirrored as a rotation axis so both sides deflect the same way vertically
static void both(JetModel*j,MBx &m,V piv,V ax,int chR,int chL,float deg){
  j->part[j->nparts++]=part(m,piv,ax,chR,deg);
  MBx l; size_t n=m.p.size(); for(size_t i=0;i<n;i+=3) for(int k=2;k>=0;k--){ l.p.push_back(mx(m.p[i+k])); l.c.push_back(m.c[i+k]); }
  j->part[j->nparts++]=part(l,mx(piv),{ax.x,-ax.y,-ax.z},chL,deg);
}

static const char *PAINT=R"(
float seg(float x,float w){ return 1.0-smoothstep(w,w+max(fwidth(x),1e-4)*1.2,abs(x)); }
float saw(float x,float per,float amp){ return abs(fract(x/per)-0.5)*2.0*amp; }
float starf(vec2 q,float r){ float a=atan(q.x,q.y); float k=6.2831853/5.0; a=abs(mod(a+k*0.5,k)-k*0.5); vec2 c=length(q)*vec2(sin(a),cos(a));
  vec2 A=vec2(0.0,r),B=0.382*r*vec2(sin(k*0.5),cos(k*0.5)); vec2 e=B-A,w=c-A; return e.x*w.y-e.y*w.x; }
float insignia(vec2 q,float r){ // 1 where ink
  float w=fwidth(length(q))+1e-4; float ring=1.0-smoothstep(r-w,r+w,length(q));
  float st=smoothstep(-w*r,w*r,-starf(q,r*0.97)); vec2 b=abs(q)-vec2(r*2.0,r*0.27); float bar=(1.0-smoothstep(-w,w,max(b.x,b.y)));
  vec2 b2=abs(q)-vec2(r*1.9,r*0.09); float inn=1.0-smoothstep(-w,w,max(b2.x,b2.y));
  return max(ring*(1.0-st), bar*(1.0-ring)*(1.0-inn)); }
float bx(vec2 q,vec2 c,vec2 h){ vec2 d=abs(q-c)-h; return step(max(d.x,d.y),0.0); }
float F(vec2 q){ return max(max(bx(q,vec2(0.05,0.3),vec2(0.05,0.3)),bx(q,vec2(0.2,0.55),vec2(0.2,0.05))),bx(q,vec2(0.15,0.32),vec2(0.15,0.05))); }
vec3 paint(vec3 p,vec3 n,vec3 b){
  float ax=abs(p.x); float up=n.y;
  vec3 light=vec3(0.445,0.475,0.505), dark=vec3(0.265,0.292,0.325);
  // big soft blotches, warped so both wings differ
  vec2 q=p.xz*vec2(0.36,0.27)+vec2(3.7,1.9); float f=vnoise(q*1.3)+0.45*vnoise(q*2.9+7.0);
  float m=smoothstep(0.60,0.86,f);
  bool fin=ax>1.9&&p.y>0.38&&abs(n.y)<0.7;
  if(fin) m=smoothstep(-0.25,0.25,p.y-1.75-0.45*sin(p.z*1.6));
  float belly=(1.0-smoothstep(-0.35,0.15,up)); m*=1.0-belly*(fin?0.0:0.85);
  vec3 c=mix(light,dark,m);
  // radome with sawtooth joint
  float rz=p.z+7.35+saw(p.x+p.y*0.6,0.55,0.22); c=mix(c,vec3(0.37,0.395,0.42),(1.0-smoothstep(-0.02,0.02,rz))*0.85);
  // edge treatment
  if(ax>2.05&&!fin){ float le=p.z-(-3.7+0.9004*ax); float te=(6.15-0.305*ax)-p.z; bool stab=p.z>5.45&&p.z>6.2-0.305*ax;
    if(!stab){ c=mix(c,vec3(0.55,0.575,0.59),(1.0-smoothstep(0.17,0.19,le))*0.8); c=mix(c,vec3(0.53,0.55,0.565),(1.0-smoothstep(0.10,0.12,te))*0.6); }
    else { float l2=p.z-(5.65+0.9004*(ax-2.1)); c=mix(c,vec3(0.55,0.575,0.59),(1.0-smoothstep(0.13,0.15,l2))*0.8); } }
  // panel lines
  float L=0.0;
  if(!fin){
    L=max(L,seg(rz,0.008));
    L=max(L,seg(p.z+2.55+saw(p.x,0.7,0.25),0.008)*step(ax,2.3));
    L=max(L,seg(p.z-0.4+saw(p.x,0.7,0.25),0.008)*step(ax,2.3)*step(0.0,up));
    L=max(L,seg(p.z-3.1-saw(p.x,0.7,0.25),0.008)*step(ax,2.3));
    L=max(L,seg(p.z-4.9-saw(p.x,0.5,0.18),0.008)*step(ax,2.3));
    L=max(L,seg(ax-1.35,0.006)*step(-1.8,p.z)*step(p.z,5.6)*step(0.3,up));
    if(ax>2.2&&p.z<5.6){ L=max(L,seg(ax-2.75,0.007)); L=max(L,seg(ax-4.35,0.007)); float ch=(p.z+3.7-0.9004*ax)/(9.85-1.2054*ax); L=max(L,seg((ch-0.13)*6.0,0.005)); L=max(L,seg((ch-0.45)*6.0,0.005)*0.6); L=max(L,seg((ch-0.755)*6.0,0.006)); }
    // main bay centre + side bay outlines are real geometry; add zigzag door ends
  } else { L=max(L,seg(p.y-1.15,0.006)); L=max(L,seg(p.z-4.0,0.006)*0.7); }
  c*=1.0-0.42*L;
  // fine faceted tone per panel + grime streaks along the airflow
  c*=0.965+0.07*hash21(floor(p.xz*vec2(1.4,0.9)+vec2(20.0)));
  c*=0.95+0.10*fbm(vec2(p.x*5.0+p.y*4.0,p.z*0.6));
  vec3 ink=vec3(0.19,0.205,0.225);
  if(ax>2.6&&!fin&&p.z<5.3){ vec2 s=vec2(p.x+4.3*(p.x<0.0?1.0:-1.0),-(p.z-2.55)); bool show=(p.x<0.0&&up>0.0)||(p.x>0.0&&up<0.0); if(show) c=mix(c,ink,0.75*insignia(s,0.42)); }
  if(!fin&&ax>1.4&&ax<2.3&&p.z<0.5&&abs(n.x)>0.6) c=mix(c,ink,0.75*insignia(vec2(p.z+2.05,p.y+0.18),0.20));
  if(fin&&n.x*p.x>0.0){ float s=p.x>0.0?-1.0:1.0; vec2 t=vec2((p.z-4.55)*s*-1.0,p.y-1.75); if(p.x<0.0) t.x=(p.z-4.55); else t.x=(4.55-p.z);
    c=mix(c,ink,0.85*max(F((t+vec2(0.50,0.0))*1.0),F(t-vec2(0.04,0.0)))); c=mix(c,ink,0.6*bx(vec2(p.z,p.y),vec2(4.6,3.05),vec2(2.0,0.07))); }
  // low-voltage formation strips
  if(!fin&&abs(n.x)>0.25&&ax<1.0&&p.z<-6.5) c=mix(c,vec3(0.56,0.59,0.50),bx(vec2(p.z,p.y),vec2(-6.85,0.08),vec2(0.30,0.022)));
  return c*(b/0.502);
}
)";

void jet_build_f22(JetModel *j){
  *j=JetModel{}; j->name="F-22A RAPTOR"; j->length=18.9f; j->paint_glsl=PAINT;
  MBx m; m.cur=SKIN;
  // --- forward fuselage + spine
  { std::vector<Ring> r; for(auto&s:fus) r.push_back(chine(s.z,s.w,s.yc,s.ht,s.hb,s.at,s.ab)); m.loft(r); }
  // --- nacelle / centre body (right half, mirrored)
  size_t k=m.mark();
  { const NS ns[]={ // corners: top-inner, top-outer, bottom-outer, bottom-inner. each has its own z for the caret lip
      {{-4.15f,-3.25f,-2.75f,-3.55f},{1.17f,0.40f},{2.00f,0.38f},{1.66f,-0.74f},{0.86f,-0.80f},0.03f,false},
      {{-3.2f,-2.7f,-2.3f,-2.8f},{1.10f,0.50f},{2.06f,0.38f},{1.74f,-0.82f},{0.70f,-0.86f},0.06f,false},
      {{-1.9f,-1.9f,-1.9f,-1.9f},{0.60f,0.66f},{2.12f,0.37f},{1.80f,-0.87f},{0.0f,-0.90f},0.08f,false},
      {{-1.5f,-1.5f,-1.5f,-1.5f},{0.45f,0.69f},{2.14f,0.37f},{1.80f,-0.88f},{0,-0.90f},0.08f,false},
      {{-1.49f,-1.49f,-1.49f,-1.49f},{0.45f,0.69f},{2.14f,0.37f},{1.80f,-0.88f},{0,-0.90f},0.08f,true},
      {{0.4f,0.4f,0.4f,0.4f},{0,0.73f},{2.16f,0.36f},{1.80f,-0.88f},{0,-0.90f},0.08f,true},
      {{2.39f,2.39f,2.39f,2.39f},{0,0.70f},{2.16f,0.34f},{1.76f,-0.86f},{0,-0.90f},0.08f,true},
      {{2.4f,2.4f,2.4f,2.4f},{0,0.70f},{2.16f,0.34f},{1.76f,-0.86f},{0,-0.90f},0.08f,false},
      {{4.0f,4.0f,4.0f,4.0f},{0,0.60f},{2.12f,0.32f},{1.62f,-0.72f},{0,-0.78f},0.09f,false},
      {{5.4f,5.4f,5.4f,5.4f},{0.03f,0.52f},{1.75f,0.42f},{1.48f,-0.54f},{0.03f,-0.58f},0.07f,false},
      {{6.25f,6.25f,6.25f,6.25f},{0.10f,0.46f},{1.40f,0.45f},{1.40f,-0.46f},{0.10f,-0.46f},0.03f,false}};
    std::vector<Ring> r; for(auto&s:ns){ Ring q; nac_ring(s,q); r.push_back(q); }
    size_t n=r[0].size(); 
    for(size_t i=0;i+1<r.size();i++) for(size_t a=0;a<n;a++){ size_t b=(a+1)%n; bool notch=a>=n-5&&a<=n-3;
      m.cur=(notch&&i>=3&&i<=6)?DARK:SKIN; m.quad(r[i][a],r[i+1][a],r[i+1][b],r[i][b]); }
    m.cur=LITE; // lip band: short sleeve just proud of the lip, plus the dark duct going in
    Ring o=r[0],in1=r[0],in2=r[1]; V c={0,0,0}; for(auto&v:o)c=Vector3Add(c,v); c=Vector3Scale(c,1.0f/n); 
    for(size_t a=0;a<n;a++){ in1[a]=Vector3Add(Vector3Lerp(o[a],c,0.07f),{0,0,o[a].z-Vector3Lerp(o[a],c,0.07f).z+0.05f}); V d=Vector3Lerp(o[a],c,0.12f); in2[a]={d.x-0.05f,d.y,-1.7f}; }
    Ring in3; for(size_t a=0;a<n;a++) in3.push_back({in2[a].x*0.8f,in2[a].y,-1.0f});
    m.loft({in1,o},false,false); m.cur={70,72,75,60}; Ring mid; for(size_t a=0;a<n;a++) mid.push_back(Vector3Lerp(in1[a],in2[a],0.45f)); m.loft({mid,in1},false,false); m.cur=BLACKM; m.loft({in2,mid},true,false); }
  // diverter wall between intake and nose
  m.cur=DARK; m.quad({0.93f,0.36f,-3.75f},{1.22f,0.36f,-3.75f},{1.0f,-0.7f,-3.1f},{0.75f,-0.7f,-3.1f});
  // --- tail booms carrying the stabs
  m.cur=SKIN;
  m.loft({ring(2.2f,1.78f,0.02f,0.34f,0.30f,0.5f,3,16),ring(4.0f,1.80f,0.02f,0.36f,0.29f,0.46f,3.5f,16),ring(5.6f,1.80f,0.02f,0.34f,0.27f,0.34f,4,16),ring(7.2f,1.82f,0.02f,0.27f,0.19f,0.22f,4,16),ring(8.55f,1.86f,0.02f,0.15f,0.05f,0.06f,3,16)});
  // --- wing. root line at x=1.6 is buried in the body
  const float zc=-3.7f, tl=0.9004f, tt=-0.305f; auto wle=[&](float x){ return V{x,0.34f-(x-1.6f)*0.050f,zc+tl*x}; }; auto wte=[&](float x){ return V{x,0.30f-(x-1.6f)*0.042f,zc+9.85f+tt*x}; };
  Surf w={wle(1.6f),wte(1.6f),wle(6.62f),wte(6.62f),{0,1,0},0.40f,0.10f}; auto S=[&](float x){ return (x-1.6f)/(6.62f-1.6f); };
  const float hf=0.79f, f0=S(2.35f),f1=S(4.32f),f2=S(4.38f),f3=S(6.35f);
  m.loft({w.at(0,0,1),w.at(f0,0,1)}); m.loft({w.at(f0,0,hf),w.at(f1,0,hf)}); m.loft({w.at(f1,0,1),w.at(f2,0,1)}); m.loft({w.at(f2,0,hf),w.at(f3,0,hf)}); 
  { Ring tip=sec({6.78f,wle(6.78f).y,zc+tl*6.78f+0.12f},{6.78f,wte(6.78f).y,zc+9.85f+tt*6.78f-0.05f},0.03f,{0,1,0},0,1); m.loft({w.at(f3,0,1),w.at(1,0,1),tip}); }
  // --- vertical tails, 28 deg cant
  const float ca=28*DEG2RAD; V fu={sinf(ca),cosf(ca),0}, fn={cosf(ca),-sinf(ca),0}; V fo={1.93f,0.12f,0};
  auto fp=[&](float h,float z){ V v=Vector3Add(fo,Vector3Scale(fu,h)); v.z=z; return v; };
  Surf fin={fp(0,2.05f),fp(0,7.05f),fp(3.35f,3.62f),fp(3.35f,5.45f),fn,0.26f,0.09f};
  const float hr=0.70f; m.MB::loft({fin.at(0,0,1),fin.at(0.17f,0,1)}); m.MB::loft({fin.at(0.17f,0,hr),fin.at(0.93f,0,hr)}); m.MB::loft({fin.at(0.93f,0,1),fin.at(1,0,1)});
  // --- nozzle: side walls + dark box interior
  m.cur=METAL; for(float x:{0.13f,1.37f}) m.plate({{x,0.44f,6.2f},{x,0.44f,6.7f},{x,0.10f,7.75f},{x,-0.10f,7.75f},{x,-0.44f,6.7f},{x,-0.44f,6.2f}},0.06f,{1,0,0});
  m.cur=HOT; m.quad({0.14f,-0.42f,6.27f},{1.36f,-0.42f,6.27f},{1.36f,0.42f,6.27f},{0.14f,0.42f,6.27f}); m.cur=BLACKM; m.quad({0.24f,-0.30f,6.285f},{1.26f,-0.30f,6.285f},{1.26f,0.30f,6.285f},{0.24f,0.30f,6.285f});
  // beavertail between the engines
  m.cur=SKIN; m.loft({ring(4.8f,0.0f,0.0f,0.16f,0.47f,0.52f,4,12),ring(6.2f,0.0f,0.0f,0.135f,0.43f,0.44f,4,12),ring(7.0f,0,0,0.10f,0.16f,0.16f,3,12),ring(7.45f,0,0,0.05f,0.02f,0.02f,2,12)});
  // --- missiles in the bay
  for(int i=0;i<3;i++){ float x=0.22f+i*0.29f,y=-0.60f-(i==1?0.05f:0),z=i==1?0.25f:0.0f; m.cur=WHT; m.loft({ring(-1.4f+z,x,y,0.01f,0.01f,0.01f,2,10),ring(-1.05f+z,x,y,0.085f,0.085f,0.085f,2,10),ring(1.95f+z,x,y,0.085f,0.085f,0.085f,2,10)}); m.cur={150,152,155,60}; for(float zf:{0.2f,1.7f}) for(int s=-1;s<=1;s+=2) m.plate({{x,y,zf+z-0.18f},{x+s*0.13f,y+0.13f,zf+z+0.1f},{x+s*0.13f,y+0.13f,zf+z+0.2f},{x,y,zf+z+0.2f}},0.012f,{0.7f,-0.7f*s,0}); }
  // side bay recess (dark skin under the door)
  auto side=[&](float t,float z,float o){ V a={2.135f,0.36f,z},b={1.795f,-0.87f,z}; V p=Vector3Lerp(a,b,t); V nn=Vector3Normalize({1.23f,-0.34f,0}); return Vector3Add(p,Vector3Scale(nn,o)); };
  m.cur=BLACKM; m.quad(side(0.24f,-1.15f,0.040f),side(0.24f,1.55f,0.040f),side(0.80f,1.55f,0.040f),side(0.80f,-1.15f,0.040f));
  m.mirror(k);
  // --- cockpit: tub, panel, seat, pilot
  m.cur=BLACKM; { Ring o; for(int i=0;i<20;i++){ float a=2*PI*i/20; o.push_back({cosf(a)*0.40f,0.640f+0.05f*(sinf(a)>0),-4.75f+sinf(a)*1.25f}); } Ring o2=o; for(auto&v:o2){v.y-=0.3f;} m.loft({o,o2}); }
  m.cur=DARK; box(m,{0,0.74f,-5.72f},{0.26f,0.12f,0.16f}); box(m,{0,0.80f,-3.92f},{0.17f,0.24f,0.09f}); box(m,{0,1.0f,-3.90f},{0.12f,0.10f,0.07f}); m.cur={60,90,70,60}; m.quad({-0.09f,0.86f,-5.60f},{0.09f,0.86f,-5.60f},{0.08f,1.0f,-5.52f},{-0.08f,1.0f,-5.52f});
  m.cur={78,84,62,60}; ball(m,{0,0.72f,-4.22f},0.23f,0.17f,0.16f); ball(m,{-0.21f,0.68f,-4.4f},0.07f,0.07f,0.2f); ball(m,{0.21f,0.68f,-4.4f},0.07f,0.07f,0.2f);
  m.cur={190,190,186,60}; ball(m,{0,0.985f,-4.26f},0.125f,0.135f,0.145f); m.cur=BLACKM; ball(m,{0,0.975f,-4.34f},0.10f,0.075f,0.085f); 
  // air data probe stubs + aft canopy hump sensor
  j->body=m.build(32);

  // --- moving parts
  { MBx a; a.cur=SKIN; a.loft({w.at(f0+0.003f,hf+0.006f,1),w.at(f1-0.003f,hf+0.006f,1)}); both(j,a,w.pt(f0,hf),Vector3Subtract(w.pt(f0,hf),w.pt(f1,hf)),CH_AIL_R,CH_AIL_L,14); }
  { MBx a; a.cur=SKIN; a.loft({w.at(f2+0.003f,hf+0.006f,1),w.at(f3-0.003f,hf+0.006f,1)}); both(j,a,w.pt(f2,hf),Vector3Subtract(w.pt(f2,hf),w.pt(f3,hf)),CH_AIL_R,CH_AIL_L,25); }
  { MBx a; a.cur=SKIN; Ring s0=sec({2.02f,0.02f,5.62f},{2.02f,0.02f,9.0f},0.20f,{0,1,0},0,1),s1=sec({2.35f,0.01f,5.90f},{2.35f,0.01f,9.48f},0.19f,{0,1,0},0,1),s2=sec({4.42f,-0.05f,7.74f},{4.42f,-0.05f,8.92f},0.06f,{0,1,0},0,1); a.loft({s0,s1,s2}); both(j,a,{2.0f,0.02f,7.2f},{-1,0,0},CH_STAB_R,CH_STAB_L,25); }
  { MBx a; a.cur=SKIN; a.MB::loft({fin.at(0.175f,hr+0.006f,1),fin.at(0.925f,hr+0.006f,1)}); V p0=fin.pt(0.175f,hr),p1=fin.pt(0.925f,hr); V ax=Vector3Subtract(p1,p0);
    j->part[j->nparts++]=part(a,p0,ax,CH_RUD,25); MBx l; for(size_t i=0;i<a.p.size();i+=3) for(int q=2;q>=0;q--){ l.p.push_back(mx(a.p[i+q])); l.c.push_back(a.c[i+q]); } j->part[j->nparts++]=part(l,mx(p0),mx(ax),CH_RUD,25); }
  // 2D nozzle flaps: upper and lower wedges with chevron tips. both rotate together
  for(int s=1;s>=-1;s-=2){ MBx a; auto q=[&](float x,float y,float z){ return V{x,y*s,z}; };
    const float x0=0.17f,x1=1.33f,xm=0.75f; V A=q(x0,0.465f,6.24f),B=q(x1,0.465f,6.24f),C=q(x1,0.27f,7.55f),D=q(xm,0.20f,8.0f),E=q(x0,0.27f,7.55f);
    V a2=q(x0,0.40f,6.24f),b2=q(x1,0.40f,6.24f),c2=q(x1,0.235f,7.55f),d2=q(xm,0.185f,8.0f),e2=q(x0,0.235f,7.55f);
    V AM=q(xm,0.465f,6.24f),am=q(xm,0.40f,6.24f);
    a.cur=METAL; a.quad(A,AM,D,E); a.quad(AM,B,C,D); a.cur=HOT; a.quad(a2,e2,d2,am); a.quad(am,d2,c2,b2); a.cur=METAL; a.quad(E,D,d2,e2); a.quad(D,C,c2,d2); a.quad(A,E,e2,a2); a.quad(C,B,b2,c2);
    a.cur=HOT; for(int i=1;i<6;i++){ float x=x0+(x1-x0)*i/6.0f; a.plate({q(x,0.47f,6.3f),q(x,0.285f,7.5f),q(x,0.27f,7.5f),q(x,0.45f,6.3f)},0.018f,{1,0,0}); }
    both(j,a,{0.75f,0,6.24f},{-1,0,0},CH_TVC,CH_TVC,18); }
  // main bay doors, hinged on the outer edge, opening down/out. sawtooth ends
  { MBx a; a.cur=SKIN; float y=-0.905f; V o={0.99f,y+0.012f,-1.52f}; a.door({0.50f,y,0.45f},{{0.99f,y+0.012f,-1.5f},{0.62f,y,-1.72f},{0.30f,y,-1.5f},{0.02f,y,-1.72f},{0.02f,y,2.62f},{0.30f,y,2.40f},{0.62f,y,2.62f},{0.99f,y+0.012f,2.40f}},0.022f,{0,1,0}); both(j,a,o,{0,0,1},CH_BAY,CH_BAY,95); }
  // side bay doors, hinged at the top
  { MBx a; a.cur=SKIN; a.door(side(0.5f,0.2f,0.062f),{side(0.22f,-1.2f,0.062f),side(0.36f,-1.38f,0.062f),side(0.54f,-1.2f,0.062f),side(0.68f,-1.38f,0.062f),side(0.82f,-1.2f,0.062f),side(0.82f,1.6f,0.062f),side(0.68f,1.78f,0.062f),side(0.54f,1.6f,0.062f),side(0.36f,1.78f,0.062f),side(0.22f,1.6f,0.062f)},0.02f,Vector3Normalize({1.23f,-0.34f,0})); both(j,a,side(0.22f,0,0.062f),{0,0,1},CH_BAY,CH_BAY,85); }

  // --- canopy: one-piece gold bubble
  { MBx c; c.loft({ring(-6.75f,0,0.50f,0.02f,0.015f,0.02f,2,28),ring(-6.5f,0,0.47f,0.20f,0.14f,0.28f,2,28),ring(-6.1f,0,0.46f,0.355f,0.35f,0.28f,2,28),ring(-5.6f,0,0.47f,0.465f,0.545f,0.28f,2,28),ring(-5.0f,0,0.48f,0.53f,0.68f,0.28f,2,28),ring(-4.4f,0,0.50f,0.55f,0.715f,0.28f,2,28),ring(-3.8f,0,0.54f,0.52f,0.66f,0.28f,2,28),ring(-3.2f,0,0.62f,0.43f,0.51f,0.28f,2,28),ring(-2.7f,0,0.74f,0.30f,0.325f,0.1f,2,28),ring(-2.25f,0,0.88f,0.12f,0.14f,0.05f,2,28)}); j->canopy=c.build(80); }
  j->canopy_tint={232,160,50,135};

  j->nozzle[0]={-0.75f,0,7.6f}; j->nozzle[1]={0.75f,0,7.6f}; j->nozzle_r=0.42f;
  j->gun={1.05f,0.72f,-1.7f}; j->eye={0,1.02f,-4.35f}; j->tip[0]={-6.78f,0.08f,4.0f}; j->tip[1]={6.78f,0.08f,4.0f};
  j->nstations=8; float sx[]={0.22f,0.51f,0.80f}; for(int i=0;i<3;i++){ j->station[i*2]={sx[i],-1.05f,0}; j->station[i*2+1]={-sx[i],-1.05f,0}; }
  j->station[6]={2.15f,-0.35f,0}; j->station[7]={-2.15f,-0.35f,0};
  j->ext_stores=false;
}
