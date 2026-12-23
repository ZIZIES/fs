// F-15EX Eagle II. station N meters aft of the nose tip sits at z = N - 10.4
#include "jet.h"
#include "mb.h"
#include <algorithm>

static const Color SKIN={76,82,90,255}, SKIN2={70,76,84,255}, METAL={118,108,98,150}, METAL_D={78,72,68,150}, DARK={16,17,19,60}, RUBBER={34,36,38,60};
static const Vector3 UP={0,1,0};
// sections below run counter-clockwise looking down -Z, loft() wants the other way round for outward normals (paint() reads n)
struct MX : MB { void loft(std::vector<Ring> r,bool a=true,bool b=true){ for(auto&q:r) std::reverse(q.begin(),q.end()); MB::loft(r,a,b); } };

// rounded box section. rake shifts z aft as y drops below y1 (raked intake lip)
static Ring rbox(float x0,float x1,float y0,float y1,float r,float z,float rake=0,int seg=4){
  Ring o; float cx[4]={x1-r,x0+r,x0+r,x1-r}, cy[4]={y1-r,y1-r,y0+r,y0+r};
  for(int k=0;k<4;k++) for(int i=0;i<=seg;i++){ float t=(k+(float)i/seg)*PI*0.5f; Vector3 v={cx[k]+r*cosf(t),cy[k]+r*sinf(t),0}; v.z=z+rake*(y1-v.y); o.push_back(v); }
  return o;
}
static float thick(float x){ // half-thickness profile, 1 at 40% chord
  if(x<0.4f){ float u=x/0.4f; return sqrtf(u*(2-u)); } float u=(x-0.4f)/0.6f; return 1-0.95f*powf(u,1.5f); }
// piece of a lifting surface covering chord fraction f0..f1, so hinged surfaces line up with the fixed part
static void slab(MX&m,Vector3 rL,Vector3 rT,Vector3 tL,Vector3 tT,float t0,float t1,Vector3 up,float f0=0,float f1=1){
  auto sec=[&](Vector3 a,Vector3 b,float t){ Ring r; const int N=9;
    for(int i=0;i<=N;i++){ float u=(float)i/N; if(f0==0) u=u*u*0.6f+u*0.4f; float f=f0+(f1-f0)*u; r.push_back(Vector3Add(Vector3Lerp(a,b,f),Vector3Scale(up,t*0.5f*thick(f)))); }
    for(int i=N;i>=0;i--){ float u=(float)i/N; if(f0==0) u=u*u*0.6f+u*0.4f; float f=f0+(f1-f0)*u; r.push_back(Vector3Add(Vector3Lerp(a,b,f),Vector3Scale(up,-t*0.5f*thick(f)-0.002f))); }
    return r; };
  m.loft({sec(rL,rT,t0),sec(tL,tT,t1)});
}
static Vector3 mix3(Vector3 a,Vector3 b,float t){ return Vector3Lerp(a,b,t); }
static void part(JetModel*j,MB&m,Vector3 piv,Vector3 ax,int ch,float deg){ JetPart&p=j->part[j->nparts++]; p.mesh=m.build(45); p.pivot=piv; p.axis=Vector3Normalize(ax); p.ch=ch; p.max_deg=deg; }
static MB flipx(const MB&m){ MB o; for(size_t i=0;i+2<m.p.size();i+=3) for(int k=2;k>=0;k--){ Vector3 v=m.p[i+k]; v.x=-v.x; o.p.push_back(v); o.c.push_back(m.c[i+k]); } return o; }

// dorsal spine profile: top height / half width along z
static const float SP[][3]={{-3.4f,1.00f,.50f},{-2.6f,1.06f,.62f},{-1.4f,1.02f,.74f},{0.f,.95f,.80f},{1.8f,.85f,.80f},{3.6f,.76f,.72f},{5.2f,.68f,.55f},{6.4f,.58f,.35f}};
static void spine_at(float z,float*top,float*hw){ for(int i=0;i<7;i++) if(z<=SP[i+1][0]||i==6){ float t=Clamp((z-SP[i][0])/(SP[i+1][0]-SP[i][0]),0,1); *top=Lerp(SP[i][1],SP[i+1][1],t); *hw=Lerp(SP[i][2],SP[i+1][2],t); return; } }

static const char *PAINT=R"(
float ln1(float d,float w){ float f=fwidth(d)+1e-4; return (1.0-smoothstep(w,w+f,abs(d)))*min(1.0,w*1.6/f); }
float grid(vec2 q,vec2 s,float seed){ vec2 c=q/s; float row=floor(c.y); c.x+=hash21(vec2(row,seed))*0.8; vec2 g=(fract(c)-0.5)*s; vec2 e=s*0.5-abs(g);
  float fx=fwidth(q.x)+1e-4, fy=fwidth(q.y)+1e-4; float a=(1.0-smoothstep(0.008,0.008+fx,e.x))*min(1.0,0.014/fx), b=(1.0-smoothstep(0.008,0.008+fy,e.y))*min(1.0,0.014/fy); return max(a,b); }
float star5(vec2 q){ float k=1.2566371,a=atan(q.x,q.y); a=mod(a+k*0.5,k)-k*0.5; vec2 v=length(q)*vec2(abs(sin(a)),cos(a)); vec2 e=vec2(0.2245,-0.691); return ((v.x)*e.y-(v.y-1.0)*e.x)>0.0?1.0:0.0; }
// low-vis star and bar: x = coverage, y = 1 light / 0 dark
vec2 roundel(vec2 q){ float r=length(q); if(r<1.0) return star5(q)>0.5?vec2(1,1):vec2(1,0);
  vec2 b=abs(q); if(b.x<2.0&&b.y<0.27) return vec2(1,1); if(b.x<2.12&&b.y<0.39) return vec2(1,0); if(r<1.1) return vec2(1,0); return vec2(0); }
float bx(vec2 q,vec2 lo,vec2 hi){ vec2 s=step(lo,q)*step(q,hi); return s.x*s.y; }
vec3 paint(vec3 p,vec3 n,vec3 base){
  vec3 c=base; float side=step(0.65,abs(n.x)), fin=step(0.95,p.y)*step(3.3,p.z)*step(1.3,abs(p.x));
  vec2 q=side>0.5?p.zy:p.zx;
  // weathering: soft blotches + streaks along the airflow
  c*=0.93+0.14*fbm(q*0.9+3.0); c*=0.96+0.08*fbm(vec2(p.z*0.7,(side>0.5?p.y:p.x)*7.0));
  vec2 cell=floor(vec2(q.x/1.9,q.y/0.95)); c*=0.98+0.04*hash21(cell+7.0);
  // panels
  float g=0.0;
  if(p.z>-8.0){ g=max(0.42*grid(q,vec2(1.9,0.95),1.0),0.30*grid(q.yx+0.31,vec2(2.6,3.1),5.0)); }
  // flap / aileron / slat hinge lines on the wing
  if(abs(p.x)>1.9&&p.z>-2.5&&p.z<5.2&&abs(n.y)>0.6){ float x=abs(p.x); float te=4.35+(x-1.6)*0.09, le=-2.1+(x-1.6); float f=(p.z-le)/(te-le);
    g=max(g,ln1((f-0.77)*(te-le),0.014)); g=max(g,ln1(x-3.75,0.014)*step(0.77,f)); g=max(g,ln1(x-5.55,0.012)); 
    c*=1.0+0.13*(1.0-smoothstep(0.03,0.07,f)); }
  c*=1.0-0.5*g;
  // radome: slightly browner, smooth, with its joint
  float rd=1.0-step(-8.05,p.z); c=mix(c,c*vec3(0.86,0.85,0.84),rd); c*=1.0-0.5*ln1(p.z+8.05,0.014); c*=1.0-0.5*(1.0-step(-10.22,p.z));
  // anti-glare panel ahead of the windscreen
  if(p.y>0.30&&p.z>-8.0&&p.z<-6.4&&abs(p.x)<0.36&&n.y>0.5) c*=0.62;
  // hot titanium around the engines
  float hot=smoothstep(4.9,5.6,p.z)*(1.0-smoothstep(1.35,1.5,abs(p.x)))*(1.0-step(1.0,p.y)); c=mix(c,vec3(0.29,0.275,0.26)*(0.8+0.4*vnoise(p.zx*vec2(2.5,9.0))),hot*0.75);
  c*=1.0-0.18*smoothstep(3.0,7.0,p.z)*fbm(p.zx*vec2(0.8,5.0));
  // fins: dark tip band, thin light line, tail code ET, fake serial
  if(fin>0.5&&side>0.5){ c=mix(c,c*0.52,step(3.02,p.y)*step(p.y,3.36)); c=mix(c,vec3(0.62,0.64,0.66),0.7*step(2.97,p.y)*step(p.y,3.02));
    float dir=n.x>0.0?1.0:-1.0; vec2 u=vec2((p.z-6.05)*dir,p.y-1.75);
    float L=max(max(bx(u,vec2(-0.52,-0.30),vec2(-0.41,0.30)),bx(u,vec2(-0.52,0.20),vec2(-0.10,0.30))),max(bx(u,vec2(-0.52,-0.05),vec2(-0.16,0.05)),bx(u,vec2(-0.52,-0.30),vec2(-0.10,-0.20))));
    L=max(L,max(bx(u,vec2(0.08,0.20),vec2(0.52,0.30)),bx(u,vec2(0.245,-0.30),vec2(0.355,0.30))));
    c=mix(c,vec3(0.13,0.14,0.155),L*0.9); }
  // insignia: left wing top, right wing bottom, forward fuselage sides
  vec2 r=vec2(0);
  if(abs(p.x)>2.6&&abs(n.y)>0.6&&p.z<5.0&&((p.x<0.0&&n.y>0.0)||(p.x>0.0&&n.y<0.0))) r=roundel(vec2(p.x-(p.x<0.0?-4.35:4.35),-(p.z-2.35))/0.52);
  if(side>0.5&&p.z<-3.9&&p.z>-7.7) r=roundel(vec2(p.z+7.15+0.0,p.y+0.12)/0.23);
  c=mix(c,r.y>0.5?vec3(0.44,0.46,0.48):vec3(0.19,0.205,0.225),r.x*0.85);
  // formation light strips
  float st=0.0;
  if(side>0.5){ st=max(st,bx(p.zy,vec2(-6.15,0.02),vec2(-5.35,0.10))); st=max(st,fin*bx(p.zy,vec2(5.75,2.62),vec2(6.55,2.70))); st=max(st,bx(p.zy,vec2(-2.7,0.18),vec2(-1.9,0.26))*step(1.7,abs(p.x))); }
  c=mix(c,vec3(0.46,0.50,0.38),st*0.8);
  // red warning triangle/stripe by the intake
  if(side>0.5&&abs(p.x)>1.7&&abs(n.x)>0.97&&p.y>-0.8&&p.y<0.5){ float d=p.z-(-4.1+0.70*(0.66-p.y)); if(d>0.30&&d<0.36) c=mix(c,vec3(0.40,0.12,0.10),0.6); }
  return c;
}
)";

static void pilot(MX&m,float z,float y){
  m.cur={38,40,42,60}; m.loft({rbox(-.24f,.24f,y-.45f,y+.38f,.06f,z+.22f),rbox(-.22f,.22f,y-.45f,y+.42f,.06f,z+.36f)}); // seat back
  m.cur={52,54,50,60}; m.loft({rbox(-.15f,.15f,y+.18f,y+.42f,.05f,z+.13f),rbox(-.15f,.15f,y+.18f,y+.44f,.05f,z+.24f)}); // headrest
  m.cur={50,55,42,60}; m.loft({ring(z-.16f,0,y-.2f,.17f,.2f,.2f,2.5f,14),ring(z,0,y-.16f,.25f,.24f,.28f,2.5f,14),ring(z+.2f,0,y-.18f,.23f,.22f,.25f,2.5f,14)}); // torso
  m.cur={105,108,108,60}; m.loft({ring(z-.15f,0,y+.21f,.05f,.05f,.05f,2,14),ring(z-.10f,0,y+.21f,.115f,.12f,.12f,2,14),ring(z,0,y+.22f,.145f,.15f,.14f,2,14),ring(z+.10f,0,y+.22f,.12f,.12f,.12f,2,14),ring(z+.15f,0,y+.22f,.04f,.04f,.04f,2,14)}); // helmet
  m.cur={10,11,14,60}; m.loft({ring(z-.165f,0,y+.22f,.06f,.05f,.04f,2,12),ring(z-.10f,0,y+.23f,.125f,.09f,.06f,2,12),ring(z-.03f,0,y+.24f,.15f,.07f,.05f,2,12)}); // visor
  m.cur={30,31,32,60}; m.cyl({0,y+.12f,z-.14f},{0,y-.12f,z-.22f},.045f,.035f,8); // mask hose
}

void jet_build_f15ex(JetModel *j){
  j->name="F-15EX EAGLE II"; j->nparts=0;
  MX m; m.cur=SKIN;
  // ---- forward fuselage
  { struct S{float z,cy,hw,ht,hb,e;} s[]={{-10.4f,-.20f,.012f,.012f,.012f,2},{-10.25f,-.195f,.06f,.06f,.06f,2},{-9.9f,-.18f,.165f,.165f,.17f,2},{-9.4f,-.155f,.29f,.29f,.30f,2},{-8.8f,-.12f,.415f,.42f,.43f,2},{-8.05f,-.08f,.545f,.55f,.56f,2},
      {-7.3f,-.05f,.645f,.63f,.67f,2.1f},{-6.6f,-.02f,.72f,.68f,.76f,2.2f},{-5.8f,0,.785f,.70f,.83f,2.4f},{-4.8f,0,.84f,.70f,.89f,2.7f},{-3.8f,0,.88f,.70f,.92f,3.f},{-2.6f,0,.95f,.70f,.93f,3.4f},{-1.f,0,1.0f,.68f,.92f,4.f},{1.f,0,1.0f,.6f,.88f,4.f}};
    std::vector<Ring> r; for(auto&q:s) r.push_back(ring(q.z,0,q.cy,q.hw,q.ht,q.hb,q.e,32)); m.loft(r); }
  m.cur={60,62,64,255}; m.cyl({0,-.20f,-10.75f},{0,-.20f,-10.3f},.008f,.02f,6);
  // ---- spine behind the canopy
  m.cur=SKIN; { std::vector<Ring> r; for(auto&q:SP) r.push_back(ring(q[0],0,.35f,q[2],q[1]-.35f,.3f,2.3f,28)); m.loft(r); }
  // ---- flat back deck, belly
  m.loft({rbox(-.98f,.98f,.1f,.64f,.10f,-3.0f),rbox(-1.0f,1.0f,.0f,.68f,.12f,-1.1f),rbox(-1.7f,1.7f,.0f,.68f,.12f,-.9f),rbox(-1.75f,1.75f,.0f,.66f,.12f,3.f),rbox(-1.7f,1.7f,.0f,.56f,.12f,5.2f),rbox(-1.5f,1.5f,.05f,.42f,.10f,6.4f)});
  m.loft({rbox(-.95f,.95f,-.92f,.3f,.15f,-1.5f),rbox(-.8f,.8f,-.86f,.3f,.2f,2.f),rbox(-.5f,.5f,-.68f,.3f,.2f,5.f),rbox(-.2f,.2f,-.4f,.2f,.1f,6.8f)});
  // beaver tail between the nozzles
  m.cur=SKIN2; m.loft({rbox(-.22f,.22f,-.12f,.34f,.06f,6.2f),rbox(-.15f,.15f,-.10f,.20f,.05f,7.2f),rbox(-.07f,.07f,-.05f,.08f,.03f,7.75f)});

  // ==== right side, mirrored below ====
  size_t k=m.mark(); m.cur=SKIN;
  const float EX=.74f, EY=-.08f;
  // nacelle: raked box intake blending into a round engine bay
  { std::vector<Ring> r={rbox(1.03f,1.93f,-.90f,.66f,.05f,-4.1f,.70f),rbox(1.02f,1.96f,-.94f,.68f,.07f,-3.6f,.62f),rbox(.98f,1.99f,-.98f,.69f,.10f,-2.4f,.40f),rbox(.85f,2.0f,-1.0f,.69f,.16f,-.8f,.15f),rbox(.6f,2.0f,-1.0f,.68f,.26f,1.f),
      rbox(.35f,1.94f,-.95f,.65f,.40f,2.8f),rbox(.14f,1.66f,-.87f,.60f,.55f,4.3f),rbox(EX-.68f,EX+.70f,EY-.70f,EY+.66f,.655f,5.6f),rbox(EX-.665f,EX+.665f,EY-.665f,EY+.665f,.66f,6.5f)};
    m.loft(r,false,true);
    // lip + duct
    std::vector<Ring> d={rbox(1.03f,1.93f,-.90f,.66f,.05f,-4.1f,.70f),rbox(1.075f,1.885f,-.855f,.615f,.04f,-4.04f,.70f)}; m.cur=SKIN2; m.loft(d,false,false);
    m.cur={40,42,45,60}; m.loft({rbox(1.075f,1.885f,-.855f,.615f,.04f,-4.04f,.70f),rbox(1.10f,1.86f,-.82f,.50f,.06f,-3.1f,.45f)},false,false);
    m.cur=DARK; m.loft({rbox(1.10f,1.86f,-.82f,.50f,.06f,-3.1f,.45f),rbox(1.12f,1.84f,-.80f,.2f,.2f,-1.2f)},false,true);
    // variable ramp down from the roof
    m.cur={70,74,80,60}; m.quad({1.08f,.60f,-4.0f},{1.88f,.60f,-4.0f},{1.86f,.16f,-2.6f},{1.10f,.16f,-2.6f}); }
  // splitter gap between fuselage and intake
  m.cur=RUBBER; m.loft({rbox(.6f,1.06f,-.55f,.5f,.05f,-3.3f),rbox(.6f,1.06f,-.8f,.6f,.05f,-2.2f)});
  // CFT
  m.cur=SKIN2; { struct S{float z,x,y,hw,h;} s[]={{-3.35f,1.98f,-.10f,.02f,.05f},{-3.0f,2.02f,-.12f,.14f,.22f},{-2.3f,2.06f,-.16f,.30f,.40f},{-1.2f,2.08f,-.22f,.42f,.52f},{.5f,2.08f,-.27f,.46f,.56f},{2.4f,2.05f,-.26f,.45f,.54f},{3.8f,1.96f,-.18f,.38f,.44f},{4.9f,1.84f,-.08f,.24f,.28f},{5.7f,1.74f,0,.06f,.08f}};
    std::vector<Ring> r; for(auto&q:s) { r.push_back(ring(q.z,q.x,q.y,q.hw,q.h,q.h,2.9f,24)); for(auto&v:r.back()) v.x=fmaxf(v.x,1.93f-fmaxf(0,q.z-1.5f)*.12f); } m.loft(r); }
  // tail boom
  m.cur=SKIN; m.loft({rbox(1.35f,1.80f,.10f,.60f,.12f,2.6f),rbox(1.36f,1.98f,-.12f,.58f,.14f,4.4f),rbox(1.44f,2.0f,-.12f,.50f,.14f,6.2f),rbox(1.52f,1.98f,-.05f,.40f,.12f,7.6f),rbox(1.62f,1.90f,.05f,.28f,.08f,8.35f)});
  // gun fairing (starboard is the real one, port keeps the symmetrical root bulge)
  m.loft({ring(-3.1f,1.74f,.64f,.10f,.05f,.02f,2,12),ring(-2.6f,1.76f,.64f,.17f,.13f,.03f,2,12),ring(-1.0f,1.78f,.60f,.24f,.18f,.2f,2,12),ring(1.f,1.75f,.55f,.2f,.14f,.2f,2,12)});
  // ---- wing. A/B leading edge, C raked tip corner, D tip trailing edge
  const float wy=.52f; Vector3 A={1.6f,wy,-2.1f},T0={1.6f,wy,4.35f}; auto LE=[&](float x){return Vector3{x,wy-(x-1.6f)*.018f,A.z+(x-1.6f)};}; auto TE=[&](float x){return Vector3{x,wy-(x-1.6f)*.018f,T0.z+(x-1.6f)*.09f};}; auto TH=[&](float x){return Lerp(.40f,.13f,(x-1.6f)/4.9f);};
  const float a0=3.75f,a1=5.55f,H=.77f; 
  slab(m,LE(1.6f),TE(1.6f),LE(a0),TE(a0),TH(1.6f),TH(a0),UP);
  slab(m,LE(a0),TE(a0),LE(a1),TE(a1),TH(a0),TH(a1),UP,0,H);
  { Vector3 l1=LE(5.72f),t1=TE(5.72f),l2=LE(5.95f),t2=TE(5.95f),l3={6.52f,wy-.09f,3.95f},t3=TE(6.52f); l2.z+=.12f;
    slab(m,LE(a1),TE(a1),l1,t1,TH(a1),.16f,UP); slab(m,l1,t1,l2,t2,.16f,.15f,UP); slab(m,l2,t2,l3,t3,.15f,.05f,UP); }
  // ---- fin
  const float fx=1.76f; const Vector3 FU={1,0,0}; auto FL=[&](float y){return Vector3{fx,y,3.75f+(y-.45f)*.85f};}; auto FT=[&](float y){return Vector3{fx,y,7.45f+(y-.45f)*.10f};}; auto FH=[&](float y){return Lerp(.24f,.09f,(y-.45f)/3.1f);};
  const float r0=.95f,r1=2.55f,ft=3.52f,HR=.72f;
  slab(m,FL(.40f),FT(.40f),FL(r0),FT(r0),FH(.4f),FH(r0),FU); slab(m,FL(r0),FT(r0),FL(r1),FT(r1),FH(r0),FH(r1),FU,0,HR); slab(m,FL(r1),FT(r1),FL(ft-.12f),FT(ft-.12f),FH(r1),FH(ft-.12f),FU);
  { Vector3 l=FL(ft),t=FT(ft); l.z+=.18f; slab(m,FL(ft-.12f),FT(ft-.12f),l,t,FH(ft-.12f),.05f,FU); }
  // pylons with rails
  auto pylon=[&](float x,float z0,float z1,float yb,float dx){ float yt=wy-(x-1.6f)*.018f; m.cur=SKIN2; m.loft({rbox(x-.02f,x+.02f,yb,yt,.01f,z0+.0f,-.35f),rbox(x-.07f,x+.07f,yb,yt,.03f,z0+.5f,-.2f),rbox(x-.07f,x+.07f,yb,yt,.03f,z1-.6f),rbox(x-.02f,x+.02f,yb+.1f,yt,.01f,z1)});
    for(int s=-1;s<=1;s+=2){ m.cur=SKIN; float X=x+s*dx; m.loft({rbox(X-.035f,X+.035f,yb+.16f,yb+.26f,.02f,z0-.45f),rbox(X-.05f,X+.05f,yb+.14f,yb+.28f,.02f,z0-.2f),rbox(X-.05f,X+.05f,yb+.14f,yb+.28f,.02f,z1-.1f)}); m.loft({rbox(fminf(x,X),fmaxf(x,X),yb+.17f,yb+.25f,.02f,z0+.4f),rbox(fminf(x,X),fmaxf(x,X),yb+.17f,yb+.25f,.02f,z1-.7f)}); } };
  pylon(3.45f,.35f,3.4f,-.32f,.24f); pylon(5.0f,1.75f,4.0f,-.08f,.22f);
  // CFT stub pylons
  m.cur=SKIN2; for(int i=0;i<2;i++){ float z=-1.0f+i*3.4f-.0f; m.loft({rbox(2.12f,2.20f,-.92f,-.6f,.02f,z-.9f),rbox(2.10f,2.22f,-.92f,-.6f,.02f,z-.5f),rbox(2.10f,2.22f,-.92f,-.6f,.02f,z+.7f),rbox(2.14f,2.18f,-.88f,-.6f,.02f,z+1.0f)}); }
  // ---- nozzle: petals, seals, interior
  { const int N=15; const float z0=6.45f,z1=7.15f,z2=7.95f,R0=.655f,R1=.635f,R2=.475f;
    m.cur=METAL_D; m.loft({ring(z0,EX,EY,R0,R0,R0,2,30),ring(z1,EX,EY,R1-.02f,R1-.02f,R1-.02f,2,30),ring(z2-.02f,EX,EY,R2-.015f,R2-.015f,R2-.015f,2,30)},false,false);
    for(int i=0;i<N;i++){ float t=2*PI*i/N,w=.150f; auto P=[&](float a,float r,float z){return Vector3{EX+cosf(a)*r,EY+sinf(a)*r,z};}; m.cur=i%3?METAL:Color{104,96,90,150};
      float a=t-w,b=t+w; Vector3 q0=P(a,R0+.02f,z0),q1=P(b,R0+.02f,z0),q2=P(b,R1+.012f,z1),q3=P(a,R1+.012f,z1),q4=P(b*.75f+a*.25f,R2+.012f,z2+.03f),q5=P(a*.75f+b*.25f,R2+.012f,z2+.03f);
      m.quad(q0,q1,q2,q3); m.quad(q3,q2,q4,q5); m.quad(q2,q1,P(b,R0-.03f,z0),P(b,R1-.03f,z1)); m.quad(q0,q3,P(a,R1-.03f,z1),P(a,R0-.03f,z0)); m.quad(q4,q2,P(b,R1-.03f,z1),P(b,R2-.03f,z2)); m.quad(q3,q5,P(a,R2-.03f,z2),P(a,R1-.03f,z1));
      m.cur=METAL_D; m.quad(q5,q4,P(b,R2-.05f,z2-.02f),P(a,R2-.05f,z2-.02f)); }
    m.cur={36,32,30,60}; m.loft({ring(z2-.01f,EX,EY,R2-.03f,R2-.03f,R2-.03f,2,30),ring(7.2f,EX,EY,.40f,.40f,.40f,2,30)},false,false); m.cur={24,22,21,60}; m.loft({ring(7.2f,EX,EY,.40f,.40f,.40f,2,30),ring(6.3f,EX,EY,.52f,.52f,.52f,2,30)},false,true);
    m.cur={70,62,54,60}; m.cyl({EX,EY,6.3f},{EX,EY,6.75f},.2f,.04f,14); for(int i=0;i<8;i++){ float t=PI*i/4; Vector3 e={EX+cosf(t)*.5f,EY+sinf(t)*.5f,6.42f}; m.cyl({EX,EY,6.42f},e,.02f,.02f,5); } }
  m.mirror(k);

  // ---- asymmetric bits: gun port, fin tip pods, refuel door, probes
  m.cur=DARK; m.loft({ring(-3.13f,1.74f,.66f,.065f,.05f,.03f,2,12),ring(-2.9f,1.75f,.66f,.095f,.075f,.03f,2,12)});
  m.cur=SKIN2; { auto pod=[&](float x,float r,float z0,float z1){ float y=ft+.02f; m.loft({ring(z0,x,y,.01f,.01f,.01f,2,14),ring(z0+.15f,x,y,r*.7f,r*.7f,r*.7f,2,14),ring(z0+.45f,x,y,r,r,r,2,14),ring(z1-.4f,x,y,r,r,r,2,14),ring(z1,x,y,r*.35f,r*.35f,r*.35f,2,14)}); }; pod(-fx,.135f,5.9f,8.05f); pod(fx,.10f,6.1f,7.95f); }
  m.cur={70,74,78,150}; for(int s=-1;s<=1;s+=2){ m.cyl({s*.60f,-.18f,-7.5f},{s*.80f,-.20f,-7.55f},.02f,.018f,6); m.cyl({s*.80f,-.20f,-7.9f},{s*.80f,-.20f,-7.45f},.008f,.02f,6); }
  m.cur=SKIN2; m.plate({{0,.95f,-1.6f},{0,1.28f,-1.35f},{0,1.26f,-1.15f},{0,.95f,-1.0f}},.03f,{1,0,0}); m.plate({{0,-.85f,-5.2f},{0,-1.12f,-4.95f},{0,-1.10f,-4.78f},{0,-.85f,-4.6f}},.03f,{1,0,0});
  // EPAWSS / IRST-style chin sensors
  m.cur=SKIN2; m.loft({ring(-6.95f,0,.60f,.03f,.02f,.02f,2,12),ring(-6.85f,0,.62f,.09f,.07f,.05f,2,12),ring(-6.7f,0,.63f,.09f,.06f,.05f,2,12)});

  // ---- cockpit under the glass
  m.cur=DARK; m.loft({rbox(-.40f,.40f,.40f,.72f,.04f,-6.35f),rbox(-.50f,.50f,.40f,.74f,.04f,-5.6f),rbox(-.53f,.53f,.40f,.75f,.04f,-3.6f),rbox(-.48f,.48f,.40f,.76f,.04f,-2.9f)});
  m.cur={26,28,30,60}; m.loft({rbox(-.26f,.26f,.6f,.84f,.08f,-6.2f),rbox(-.38f,.38f,.6f,.98f,.12f,-5.75f)}); m.cur={40,44,46,60}; m.loft({rbox(-.12f,.12f,.9f,1.02f,.02f,-5.95f),rbox(-.10f,.10f,.9f,1.18f,.02f,-5.9f)});
  m.cur={26,28,30,60}; m.loft({rbox(-.34f,.34f,.6f,1.08f,.1f,-4.55f),rbox(-.38f,.38f,.6f,1.10f,.1f,-4.3f)});
  pilot(m,-5.15f,.98f); pilot(m,-3.75f,1.05f);
  // ---- canopy glass + frame bows
  struct CS{float z,hw,top;}; static const CS cs[]={{-6.75f,.10f,.63f},{-6.5f,.30f,.80f},{-6.15f,.42f,1.02f},{-5.75f,.50f,1.23f},{-5.2f,.555f,1.41f},{-4.6f,.58f,1.49f},{-3.9f,.58f,1.49f},{-3.3f,.56f,1.39f},{-2.8f,.53f,1.24f},{-2.45f,.50f,1.09f}};
  auto cring=[&](float z,float g){ int i=0; while(i<8&&z>cs[i+1].z) i++; float t=Clamp((z-cs[i].z)/(cs[i+1].z-cs[i].z),0,1); float hw=Lerp(cs[i].hw,cs[i+1].hw,t)+g,top=Lerp(cs[i].top,cs[i+1].top,t)+g; return ring(z,0,.55f,hw,top-.55f,.1f,2.15f,36); };
  { MX c; c.cur=WHITE; std::vector<Ring> r; for(auto&q:cs) r.push_back(cring(q.z,0)); c.loft(r,false,false); j->canopy=c.build(60); j->canopy_tint={150,160,165,58}; }
  m.cur={62,66,72,255}; auto bow=[&](float z,float w,float g){ m.loft({cring(z-w,.0f),cring(z-w,g),cring(z+w,g),cring(z+w,.0f)},false,false); }; bow(-5.72f,.045f,.014f); bow(-4.32f,.035f,.012f); bow(-2.62f,.13f,.016f);
  { // sill rails along the canopy base
    std::vector<Ring> r; for(float z=-6.7f;z<=-2.5f;z+=.35f){ int i=0; while(i<8&&z>cs[i+1].z) i++; float t=(z-cs[i].z)/(cs[i+1].z-cs[i].z); float hw=Lerp(cs[i].hw,cs[i+1].hw,t); r.push_back(rbox(hw-.06f,hw+.03f,.55f,.74f,.02f,z)); } size_t q=m.mark(); m.loft(r); m.mirror(q); }
  j->body=m.build(38);

  // ==== moving parts ====
  { // airbrake: skin patch of the spine, hinged at its front edge
    MX b; std::vector<Ring> r; for(int i=0;i<=8;i++){ float z=-1.15f+i*.34f,top,hw; spine_at(z,&top,&hw); Ring q; const int N=10; float wx=.56f; auto Y=[&](float x){ return .35f+(top-.35f)*powf(fmaxf(1-powf(fabsf(x)/hw,2.3f),0),1/2.3f); };
      for(int a=0;a<=N;a++){ float x=wx-2*wx*a/N; q.push_back({x,Y(x)+.022f,z}); } for(int a=N;a>=0;a--){ float x=wx-2*wx*a/N; q.push_back({x,Y(x)-.05f,z}); } r.push_back(q); }
    b.cur=SKIN; b.loft(r); part(j,b,{0,1.0f,-1.15f},{-1,0,0},CH_BRAKE,48); }
  { // ailerons
    MX a; a.cur=SKIN; slab(a,LE(a0+.015f),TE(a0+.015f),LE(a1-.015f),TE(a1-.015f),TH(a0),TH(a1),UP,H+.004f,1); Vector3 p0=mix3(LE(a0),TE(a0),H),p1=mix3(LE(a1),TE(a1),H); Vector3 ax=Vector3Subtract(p0,p1); MB l=flipx(a);
    part(j,a,p0,ax,CH_AIL_R,22); Vector3 q0={-p0.x,p0.y,p0.z},q1={-p1.x,p1.y,p1.z}; part(j,l,q0,Vector3Subtract(q1,q0),CH_AIL_L,22); }
  { // rudders
    MX r; r.cur=SKIN; slab(r,FL(r0+.012f),FT(r0+.012f),FL(r1-.012f),FT(r1-.012f),FH(r0),FH(r1),FU,HR+.004f,1); Vector3 p0=mix3(FL(r0),FT(r0),HR),p1=mix3(FL(r1),FT(r1),HR); MB l=flipx(r); part(j,r,p0,Vector3Subtract(p1,p0),CH_RUD,25);
    p0.x=-p0.x;p1.x=-p1.x; part(j,l,p0,Vector3Subtract(p1,p0),CH_RUD,25); }
  { // stabilators with the dogtooth
    MX s; s.cur=SKIN; float y=.16f; Vector3 rl={1.99f,y,5.75f},rt={1.99f,y,8.55f}; auto SL=[&](float x){return Vector3{x,y-(x-2)*.01f,5.75f+(x-1.99f)*1.12f};}; auto ST=[&](float x){return Vector3{x,y-(x-2)*.01f,8.55f+(x-1.99f)*.19f};}; auto h=[&](float x){return Lerp(.17f,.06f,(x-2)/2.3f);};
    const float d=2.95f; auto OL=[&](float x){ Vector3 v=SL(x); v.z-=.34f; return v; };
    slab(s,rl,rt,SL(d),ST(d),h(2),h(d),UP); slab(s,OL(d),ST(d),OL(4.12f),ST(4.12f),h(d),h(4.12f),UP); { Vector3 l=OL(4.30f); l.z+=.22f; slab(s,OL(4.12f),ST(4.12f),l,ST(4.30f),h(4.12f),.03f,UP); }
    s.cur=METAL_D; s.cyl({1.88f,y,7.35f},{2.06f,y,7.35f},.14f,.11f,14); MB l=flipx(s); part(j,s,{1.99f,y,7.35f},{-1,0,0},CH_STAB_R,22); part(j,l,{-1.99f,y,7.35f},{-1,0,0},CH_STAB_L,22); }

  j->paint_glsl=PAINT;
  j->nozzle[0]={-EX,EY,7.95f}; j->nozzle[1]={EX,EY,7.95f}; j->nozzle_r=.46f; j->gun={1.74f,.67f,-3.2f};
  // launch order: outer rails first, conformal tanks last, alternating sides
  const Vector3 st[6]={{5.22f,.00f,2.4f},{4.78f,.00f,2.4f},{3.69f,-.22f,1.5f},{3.21f,-.22f,1.5f},{2.16f,-1.03f,-1.0f},{2.16f,-1.03f,2.4f}};
  j->nstations=12; for(int i=0;i<6;i++){ j->station[i*2]=st[i]; j->station[i*2+1]={-st[i].x,st[i].y,st[i].z}; }
  j->ext_stores=true; j->tip[0]={-6.52f,wy-.09f,4.6f}; j->tip[1]={6.52f,wy-.09f,4.6f}; j->eye={0,1.24f,-5.35f}; j->length=19.4f;
}
