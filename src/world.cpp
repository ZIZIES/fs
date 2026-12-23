// world: heightfield archipelago, sea, sky, clouds, airbase, city.
// the cpu owns one float grid. the same grid goes to the gpu as an R32F texture and
// 3 shared grid meshes (one per lod) get displaced by it in the vertex shader, so there's no per-chunk vertex data.
#include "world.h"
#include "mb.h"
#include <vector>
#include <thread>
#include <algorithm>
#include <string>
#include <cmath>

#define GN 2049                 // samples per side
#define CELL 20.0f              // meters per sample
#define HALF 20480.0f           // half the grid extent
#define CHUNK 64                // cells per chunk side
#define NCH ((GN-1)/CHUNK)

static const float BX=-1500, BZ=4500, BH=22;      // airbase
static const float CX=-8300, CZ=2600, CH=10;      // city
Vector3 world_base={BX,BH,BZ};

static std::vector<float> H;    // GN*GN heights, negative = seabed
static Texture2D tH,tN,tNoise;  // height R32F | nx,nz,ao,sunshadow RGBA8 | tiling noise RGBA8 (fbm, fbm2, d/dx, d/dy)
static Mesh lod[3], waterM, domeM, structM, treeM;
static Shader sTer,sWat,sSky,sStr,sTree,sCloud;
static float chMin[NCH][NCH], chMax[NCH][NCH];
struct Box { Vector3 a,b; };
static std::vector<Box> boxes;
struct Puff { Vector3 p; float r,h,seed; };
static std::vector<Puff> puffs; static std::vector<std::pair<float,int>> order;

// ---------- noise ----------
static inline float hsh(int x,int y){ unsigned h=(unsigned)x*374761393u+(unsigned)y*668265263u; h=(h^(h>>13))*1274126177u; return ((h^(h>>16))&0xffffff)/16777215.0f; }
static inline float sm(float a,float b,float x){ float t=Clamp((x-a)/(b-a),0,1); return t*t*(3-2*t); }
// value noise -1..1 with derivatives
static Vector3 nd(float x,float y){ int ix=(int)floorf(x),iy=(int)floorf(y); float fx=x-ix,fy=y-iy;
  float u=fx*fx*fx*(fx*(fx*6-15)+10),v=fy*fy*fy*(fy*(fy*6-15)+10),du=30*fx*fx*(fx*(fx-2)+1),dv=30*fy*fy*(fy*(fy-2)+1);
  float a=hsh(ix,iy),b=hsh(ix+1,iy),c=hsh(ix,iy+1),d=hsh(ix+1,iy+1),k1=b-a,k2=c-a,k4=a-b-c+d;
  return {2*(a+k1*u+k2*v+k4*u*v)-1, 2*du*(k1+k4*v), 2*dv*(k2+k4*u)}; }
static float fb(float x,float y,int o){ float s=0,a=0.5f; for(int i=0;i<o;i++){ s+=a*nd(x,y).x; float t=x*1.6f+y*1.2f; y=-x*1.2f+y*1.6f; x=t+13.7f; a*=0.5f; } return s; }
// ridged fbm where steep areas get less detail: reads as eroded ridgelines. ~0..1
static float ridge(float x,float y){ float s=0,a=0.5f,dx=0,dy=0,w=1; for(int i=0;i<8;i++){ Vector3 n=nd(x,y); float sg=n.x<0?-1:1; float r=1-fabsf(n.x); r*=r;
    dx-=sg*n.y*a; dy-=sg*n.z*a; s+=a*r*w/(1+0.35f*(dx*dx+dy*dy)); w=Clamp(r*1.6f,0.25f,1); float t=x*1.6f+y*1.2f; y=-x*1.2f+y*1.6f; x=t+5.3f; a*=0.5f; } return s; }

static float canyon_x(float z){ return 2500+1400*sinf(z/1900)+500*sinf(z/800+1); }

static float gen(float x,float z){
  float wx=x+900*fb(x/3200,z/3200,4), wz=z+900*fb(x/3200+40,z/3200+7,4);
  float r=sqrtf(wx*wx/(10800.0f*10800)+(wz+800)*(wz+800)/(10600.0f*10600));
  float m=1-r;                                                // >0 inside the main island
  float h=-90+sm(-0.16f,0.05f,m)*108+sm(0.0f,0.4f,m)*60;
  float land=sm(-0.02f,0.12f,m);
  h+=land*(fb(x/1500,z/1500,6)*110+25);
  float dm=sqrtf((wx-900)*(wx-900)/(7600.0f*7600)+(wz+4300)*(wz+4300)/(6000.0f*6000));
  float mm=sm(1.0f,0.2f,dm)*land;
  if(mm>0) h+=mm*(powf(ridge(wx/5200+3.1f,wz/5200+8.2f),1.35f)*3500-140);
  // outer islands, deterministic ring
  for(int i=0;i<17;i++){ float a=i*0.3696f+hsh(i,3)*0.25f,d=12800+hsh(i,5)*5200,ix=cosf(a)*d,iz=sinf(a)*d,ir=700+hsh(i,9)*1500,ih=120+hsh(i,11)*620;
    float q=sqrtf((wx-ix)*(wx-ix)+(wz-iz)*(wz-iz))/ir; if(q<1.5f){ float t=sm(1.35f,0.75f,q); float n=-90+t*112+sm(0.95f,0.1f,q)*ih*(0.35f+1.3f*ridge(x/1700+i,z/1700)); h=fmaxf(h,n); } }
  // fjord: sea-level floor, steep walls
  { float hi=sm(300,1100,h); float cw=150+90*(0.5f+0.5f*sinf(z/1300)); float d=fabsf(x-canyon_x(z)+110*fb(x/700,z/700,3));
    float bank=60+hi*260*(0.5f+ridge(x/900+9,z/900)); d+=(ridge(x/420,z/420)-0.45f)*bank*0.9f*sm(cw*0.8f,cw*1.6f,d);  // buttresses and gullies in the walls
    float t=fmaxf(d-cw,0), wall=-26+t*(0.5f+0.85f*hi)+hi*110*sm(240,380,t)+hi*130*sm(700,860,t);
    if(z<9500&&wall<h){ float q=sm(0,45,h-wall); h=Lerp(h,wall,q); } }
  // flat pads
  { float dx=fmaxf(fabsf(x-(BX+200))-520,0),dz=fmaxf(fabsf(z-BZ)-1750,0); h=Lerp(BH,h,sm(0,750,sqrtf(dx*dx+dz*dz))); }
  { float d=hypotf(x-CX,z-CZ); float t=sm(1500,2500,d); if(h>-4||d<1300) h=Lerp(CH,h,t); }
  // everything drops off before the grid edge
  float e=fmaxf(fabsf(x),fabsf(z)); h=Lerp(h,-90,sm(19000,20300,e));
  return h;
}
static inline float at(int i,int j){ return H[(size_t)Clamp(j,0,GN-1)*GN+(int)Clamp(i,0,GN-1)]; }
static float raw(float x,float z){ float fx=(x+HALF)/CELL,fz=(z+HALF)/CELL; if(!(fx>=0&&fz>=0&&fx<GN-1&&fz<GN-1)) return -90;
  int i=(int)fx,j=(int)fz; fx-=i;fz-=j; const float*p=&H[(size_t)j*GN+i]; return (p[0]*(1-fx)+p[1]*fx)*(1-fz)+(p[GN]*(1-fx)+p[GN+1]*fx)*fz; }
float world_height(float x,float z){ return fmaxf(raw(x,z),0); }
bool world_hit(Vector3 p){ if(p.y<=world_height(p.x,p.z)) return true; if(p.y>450) return false;
  if(hypotf(p.x-CX,p.z-CZ)>1700&&hypotf(p.x-BX,p.z-BZ)>2000) return false;
  for(auto&b:boxes) if(p.x>b.a.x&&p.x<b.b.x&&p.z>b.a.z&&p.z<b.b.z&&p.y<b.b.y&&p.y>b.a.y) return true; return false; }

template<class F> static void par(int n,F f){ int nt=std::max(2u,std::thread::hardware_concurrency()); std::vector<std::thread> t; for(int k=0;k<nt;k++) t.emplace_back([=]{ for(int i=k;i<n;i+=nt) f(i); }); for(auto&x:t)x.join(); }

// ---------- shaders ----------
static std::string COMMON; // constants shared with the cpu side
static const char *TER_VS=R"(#version 330
in vec3 vertexPosition; uniform mat4 mvp; uniform mat4 matModel; uniform sampler2D texture0; out vec3 wp;
void main(){ vec3 w=(matModel*vec4(vertexPosition.x,0,vertexPosition.z,1)).xyz; ivec2 t=clamp(ivec2(round((w.xz+20480.0)/20.0)),ivec2(0),ivec2(2048));
  float h=texelFetch(texture0,t,0).r+vertexPosition.y*90.0; wp=vec3(w.x,h,w.z); gl_Position=mvp*vec4(vertexPosition.x,h,vertexPosition.z,1); })";
static const char *LIB=R"(
uniform sampler2D texture0; uniform sampler2D texture1; uniform sampler2D texture2;
vec2 guv(vec2 p){ return ((p+20480.0)/20.0+0.5)/2049.0; }
float hgt(vec2 p){ vec2 u=guv(p); return (u.x<0.0||u.y<0.0||u.x>1.0||u.y>1.0)?-90.0:texture(texture0,u).r; }
float forest(vec2 p){ return texture(texture2,p/5200.0).r*0.65+texture(texture2,p/900.0+0.3).g*0.35; }
float cshadow(vec2 p){ return mix(0.45,1.0,smoothstep(0.40,0.56,1.0-texture(texture2,(p+uTime*vec2(14,5))/9000.0).g)); }
float box2(vec2 p,vec2 h){ vec2 q=abs(p)-h; return max(q.x,q.y); }
)";
static const char *TER_FS=R"(
in vec3 wp; out vec4 o;
void main(){
  vec2 p=wp.xz; float H=hgt(p); if(H<-5.0) discard;
  vec4 nt=texture(texture1,guv(p)); vec2 nxz=(nt.xy*255.0-127.0)/127.0; vec3 N=normalize(vec3(nxz.x,sqrt(max(0.02,1.0-dot(nxz,nxz))),nxz.y));
  float ao=nt.z, sh=nt.w, dist=length(wp-uCam), slope=1.0-N.y;
  vec4 n1=texture(texture2,p/620.0),n2=texture(texture2,mat2(0.8,0.6,-0.6,0.8)*p/113.0+n1.rg*0.55),n3=texture(texture2,mat2(0.6,-0.8,0.8,0.6)*p/21.0+n2.rg*0.25);
  float near=exp(-dist/2600.0), vnear=exp(-dist/420.0);
  // cliffs: noise sampled along the vertical so rock faces get strata instead of stretched blobs
  vec4 cl=texture(texture2,vec2((p.x+p.y)/210.0,wp.y/75.0));
  float rockw=smoothstep(0.16,0.34,slope+(n1.r-0.5)*0.22+(n2.r-0.5)*0.10);
  vec2 dn=(n1.ba-0.5)*0.75+(n2.ba-0.5)*0.9*near+(n3.ba-0.5)*0.9*vnear; dn=mix(dn*0.45,dn*1.2+(cl.ba-0.5)*1.3,rockw);
  float f=forest(p), fw=smoothstep(0.49,0.53,f+(n2.g-0.5)*0.12)*(1.0-smoothstep(0.24,0.40,slope))*(1.0-smoothstep(620.0,820.0,wp.y+(n1.g-0.5)*350.0))*smoothstep(9.0,18.0,wp.y);
  vec3 grass=mix(vec3(0.115,0.135,0.040),vec3(0.21,0.175,0.070),smoothstep(0.35,0.65,n1.g+(n2.r-0.5)*0.5)); grass*=0.75+0.5*n3.r;
  // fields patchwork on the lowlands
  vec2 fp=mat2(0.94,0.34,-0.34,0.94)*p/310.0; vec2 fi=floor(fp),ff=fract(fp); float fh=hash21(fi);
  float fields=(1.0-smoothstep(0.02,0.06,slope))*smoothstep(12.0,24.0,wp.y)*(1.0-smoothstep(150.0,220.0,wp.y))*step(0.35,fh)*(1.0-smoothstep(0.44,0.47,f));
  vec3 fc=mix(vec3(0.24,0.20,0.075),vec3(0.085,0.13,0.035),fract(fh*7.3)); fc*=0.95+0.07*sin((fract(fh*3.1)>0.5?fp.x:fp.y)*240.0)*vnear; float edge=min(min(ff.x,1.0-ff.x),min(ff.y,1.0-ff.y)); fc=mix(vec3(0.05,0.075,0.025),fc,smoothstep(0.015,0.03,edge));
  grass=mix(grass,fc,fields);
  vec3 wood=vec3(0.030,0.052,0.020)*(0.55+0.9*n3.g)*(0.7+0.6*n2.g);
  vec4 cl2=texture(texture2,vec2((p.x-p.y)/46.0,wp.y/27.0)); vec3 rock=mix(vec3(0.17,0.145,0.12),vec3(0.31,0.27,0.225),cl.r*0.7+n2.r*0.3); rock*=(0.62+0.75*cl.g)*mix(1.0,0.45+1.1*cl2.r,near); dn+=(cl2.ba-0.5)*0.9*near*rockw;
  vec3 sand=vec3(0.52,0.42,0.28)*(0.85+0.3*n3.r);
  vec3 c=mix(grass,wood,fw); c=mix(c,vec3(0.22,0.19,0.13)*(0.7+0.6*n2.r),smoothstep(650.0,900.0,wp.y+(n1.r-0.5)*300.0));
  c=mix(c,rock,rockw);
  c=mix(sand,c,smoothstep(3.0,8.0,wp.y+(n2.r-0.5)*5.0+slope*14.0)); c*=mix(0.45,1.0,smoothstep(-0.2,1.6,wp.y)); // wet sand
  float snow=smoothstep(860.0,1120.0,wp.y+(n1.r-0.5)*420.0+(n2.r-0.5)*120.0)*(1.0-smoothstep(0.34,0.56,slope+(n2.g-0.5)*0.15)); c=mix(c,vec3(0.80,0.83,0.88),snow);
  dn*=1.0-0.6*snow; dn*=1.0+fw*1.2*near;
  float gl=0.0;
  // ---- airbase ----
  vec2 b=p-BASE; if(box2(b-vec2(200,0),vec2(620,1900))<0.0){
    float fl=1.0-smoothstep(0.0,60.0,box2(b-vec2(200,0),vec2(470,1650)));
    c=mix(c,vec3(0.13,0.145,0.05)*(0.8+0.4*n2.r),fl*0.8);
    float run=box2(b,vec2(30,1400)), tax=min(box2(b-vec2(180,0),vec2(13,1400)),min(box2(b-vec2(90,1370),vec2(100,14)),min(box2(b-vec2(90,-1370),vec2(100,14)),box2(b-vec2(90,0),vec2(100,14)))));
    float apr=box2(b-vec2(345,0),vec2(155,620)); float aa=max(fwidth(b.x)+fwidth(b.y),0.15)*0.5;
    vec3 asp=vec3(0.052,0.052,0.056)*(0.8+0.4*n2.r)*(0.9+0.2*n3.r), con=vec3(0.24,0.235,0.22)*(0.85+0.3*n2.g);
    con*=0.86+0.14*smoothstep(0.0,0.4,min(abs(fract(b.x/15.0)-0.5),abs(fract(b.y/15.0)-0.5))*15.0);
    float k=1.0-smoothstep(-aa,aa,min(tax,apr)); c=mix(c,con,k); dn*=1.0-0.9*k;
    k=1.0-smoothstep(-aa,aa,run); c=mix(c,asp,k); dn*=1.0-0.9*k;
    float az=abs(b.y),ax=abs(b.x), w=0.0; 
    w=max(w,(1.0-smoothstep(-aa,aa,ax-0.6))*step(fract(b.y/60.0),0.55)*step(az,1250.0));
    w=max(w,(1.0-smoothstep(-aa,aa,abs(ax-27.5)-0.5)));
    w=max(w,step(1330.0,az)*step(az,1378.0)*step(3.0,ax)*step(ax,25.0)*step(fract((ax-3.0)/3.7),0.55));
    w=max(w,step(1060.0,az)*step(az,1105.0)*step(7.0,ax)*step(ax,14.0));
    w=max(w,step(870.0,az)*step(az,892.0)*step(8.0,ax)*step(ax,12.0));
    w*=step(run,0.0); c=mix(c,vec3(0.72),w*0.9);
    float rub=exp(-abs(ax-5.0)*0.35)*smoothstep(420.0,120.0,abs(az-1080.0)); c*=1.0-0.55*rub*step(run,0.0);
    float y=(1.0-smoothstep(-aa,aa,abs(b.x-180.0)-0.35))*step(az,1400.0); c=mix(c,vec3(0.65,0.42,0.03),y);
    // edge lights
    vec2 l=vec2(ax-31.5,(fract(b.y/60.0)-0.5)*60.0); gl+=step(az,1410.0)*exp(-dot(l,l)*(1.2/(1.0+dist*0.001)))*2.5/(1.0+dist*0.0004);
  }
  // ---- city streets ----
  vec2 q=p-CITY; float cd=length(q); if(cd<1650.0&&H>1.5){ vec2 g=abs(fract(q/110.0)-0.5)*110.0; float st=max(g.x,g.y); // 0 block center .. 55 street center
    float cw=1.0-smoothstep(1450.0,1560.0,cd+(n1.r-0.5)*200.0); vec3 blk=mix(vec3(0.15,0.145,0.135),vec3(0.085,0.12,0.045),step(0.80,hash21(floor(q/110.0)+3.0))); blk*=0.75+0.5*n3.r;
    vec3 rd=vec3(0.045,0.045,0.05); float mk=(1.0-smoothstep(0.3,0.6,abs(st-54.6)))*vnear*step(0.5,fract((g.x>g.y?q.y:q.x)/9.0)); rd=mix(rd,vec3(0.6),mk);
    vec3 u=mix(blk,rd,smoothstep(41.0,42.5,st)); c=mix(c,u,cw); dn*=1.0-0.8*cw;
    // headlights crawling down the streets
    float along=g.x>g.y?q.y:q.x, side=g.x>g.y?q.x:q.y; float car=step(0.86,hash21(vec2(floor((along+(fract(side/110.0)<0.5?1.0:-1.0)*uTime*14.0)/16.0),floor(side/110.0+0.5)))); gl+=cw*car*smoothstep(3.0,1.0,abs(st-49.0))*1.3*exp(-dist/900.0); }
  N=normalize(N+vec3(dn.x,0.0,dn.y));
  float cs=cshadow(p); float ndl=max(dot(N,uSun),0.0)*sh*cs;
  vec3 V=normalize(uCam-wp);
  vec3 col=c*(ambient(N)*ao*1.05+SUN_COL*ndl);
  col+=c*vec3(0.9,0.5,0.2)*0.25*ao*max(dot(N,normalize(vec3(-uSun.x,0.25,-uSun.z))),0.0); // warm bounce
  col+=SUN_COL*snow*0.10*pow(max(dot(N,normalize(uSun+V)),0.0),24.0)*sh;
  col+=gl*vec3(1.0,0.75,0.4);
  o=vec4(fog(col,wp),1.0);
})";
static const char *WAT_FS=R"(
in vec3 wp; out vec4 o;
void main(){
  vec2 p=wp.xz; float H=hgt(p); float dist=length(wp-uCam); if(H>0.4+dist*0.0022) discard; float d=max(-H,0.0); vec3 V=(uCam-wp)/dist;
  float t=uTime; vec2 s1=texture(texture2,p/310.0+t*vec2(0.012,0.006)).ba-0.5, s2=texture(texture2,p.yx/83.0+t*vec2(-0.03,0.022)).ba-0.5, s3=texture(texture2,p/21.0+t*vec2(0.07,-0.05)).ba-0.5, s4=texture(texture2,p/2300.0-t*0.0012).ba-0.5;
  float fd=exp(-dist/9000.0), fn=exp(-dist/1400.0);
  vec2 s=(s1*0.34*fd+s2*0.34*exp(-dist/4000.0)+s3*0.30*fn+s4*0.16);
  vec3 N=normalize(vec3(s.x,1.0,s.y)); vec3 R=reflect(-V,N); R.y=abs(R.y);
  float F=0.02+0.98*pow(1.0-max(dot(N,V),0.0),5.0); F*=mix(1.0,0.72,smoothstep(500.0,6000.0,dist));
  float cs=cshadow(p); float sh=H>-60.0?texture(texture1,guv(p)).w:1.0;
  vec3 deep=vec3(0.006,0.034,0.055), shal=vec3(0.035,0.21,0.20), bed=vec3(0.36,0.31,0.20);
  vec3 body=mix(shal,deep,1.0-exp(-d*0.055)); body=mix(bed,body,1.0-exp(-d*0.28)); body*=(0.45+0.75*cs*mix(0.5,1.0,sh));
  body+=vec3(0.0,0.05,0.045)*max(s.x*uSun.x+s.y*uSun.z,0.0)*2.0;
  vec3 c=mix(body,sky(R),F);
  // glitter: widen the lobe with distance since the waves go subpixel
  vec3 Hh=normalize(uSun+V); float nh=max(dot(N,Hh),0.0); float pw=mix(420.0,60.0,1.0-exp(-dist/5000.0)); c+=SUN_COL*vec3(1.0,0.8,0.6)*(pow(nh,pw)*pw*0.011)*cs*sh;
  // foam
  float w=texture(texture2,p/37.0+t*0.012).r, w2=texture(texture2,p/11.0-t*0.02).g; float band=sin(d*1.1-t*0.9+w*6.0)*0.5+0.5;
  float fo=smoothstep(0.55,0.8,w*0.6+w2*0.5+band*0.35*exp(-d*0.22))*exp(-d*0.30)+smoothstep(1.2,0.0,d)*0.55*step(0.35,w2);
  fo+=smoothstep(0.68,0.78,texture(texture2,p/140.0+t*0.004).r*0.7+w2*0.36)*0.35*fn; 
  c=mix(c,vec3(0.75)*(0.35+0.9*cs*sh),clamp(fo,0.0,0.9));
  o=vec4(fog(c,wp),1.0);
})";
static const char *SKY_FS=R"(
in vec3 wp; out vec4 o; uniform sampler2D texture2;
void main(){ vec3 d=normalize(wp-uCam); vec3 c=sky(vec3(d.x,max(d.y,0.0),d.z)); float s=dot(d,uSun);
  if(d.y>0.01){ vec2 p=d.xz/(d.y+0.09)+uCam.xz*0.00002; vec2 q=vec2(p.x*0.8+p.y*0.6,-p.x*0.6+p.y*0.8);
    float a=texture(texture2,q*vec2(0.05,0.16)+uTime*0.0004).r, b=texture(texture2,q*vec2(0.21,0.9)+a*0.25).g; float ci=smoothstep(0.44,0.85,a*0.72+b*0.38)*smoothstep(0.02,0.22,d.y);
    vec3 cc=mix(vec3(0.95,0.80,0.68),vec3(1.7,1.15,0.72),pow(max(s,0.0),5.0)); c=mix(c,cc,ci*0.62); }
  c+=vec3(1.0,0.62,0.30)*(0.35*pow(max(s,0.0),260.0)+2.0*pow(max(s,0.0),2600.0)); c+=vec3(60.0,44.0,26.0)*smoothstep(0.99990,0.99995,s);
  o=vec4(c,1.0); })";
static const char *STR_FS=R"(
in vec3 wp; in vec3 wn; in vec3 lp; in vec4 vcol; in vec2 uv; out vec4 o; uniform sampler2D texture2;
// alpha 255 = tower with windows, 120 = plain painted structure, 40 = glass
void main(){ vec3 N=normalize(wn),V=normalize(uCam-wp); float dist=length(uCam-wp); vec3 base=pow(vcol.rgb,vec3(2.2)); float a=vcol.a; vec3 R=reflect(-V,N); vec3 emi=vec3(0); float gloss=0.0;
  float seed=hash21(floor(vcol.rg*255.0+0.5)+floor(vcol.b*255.0+0.5)*1.7);
  if(a>0.9&&abs(N.y)<0.5){ float u=abs(N.x)>0.5?wp.z:wp.x; vec2 g=vec2(u/3.4,wp.y/3.9), id=floor(g), f=fract(g); 
    float fw=clamp(max(fwidth(g.x),fwidth(g.y))*1.4,0.0,1.0); float win=step(0.14,f.x)*step(f.x,0.90)*step(0.24,f.y)*step(f.y,0.92); win=mix(win,0.52,smoothstep(0.35,1.0,fw));
    float h=hash21(id+floor(seed*91.0)+round(N.xz)*7.0); float lit=step(0.80,h)*step(0.35,hash21(vec2(id.y,seed*31.0))+0.2); lit=mix(lit,0.16,smoothstep(0.5,1.0,fw));
    base=mix(base,vec3(0.018,0.024,0.032),win); gloss=win*0.85; emi=vec3(1.5,0.92,0.42)*lit*win*(0.5+fract(h*17.0)); 
  } else { base*=0.8+0.4*texture(texture2,wp.xz/31.0+wp.y/40.0).r; if(a<0.2) gloss=0.9; }
  float ndl=max(dot(N,uSun),0.0); float fr=pow(1.0-max(dot(N,V),0.0),4.0);
  float ao=mix(0.45,1.0,smoothstep(0.0,90.0,wp.y-10.0)); if(a<0.9) ao=0.9;
  vec3 c=base*(ambient(N)*ao+SUN_COL*ndl)+sky(vec3(R.x,max(abs(R.y),0.02),R.z))*gloss*(0.16+0.84*fr)+SUN_COL*gloss*1.6*pow(max(dot(R,uSun),0.0),90.0)+emi;
  o=vec4(fog(c,wp),1.0); })";
// trees: one mesh of cones on a grid that follows the camera, everything decided per cell in the vertex shader
static const char *TREE_VS=R"(#version 330
in vec3 vertexPosition; in vec2 vertexTexCoord; uniform mat4 mvp; uniform vec3 uCam; uniform sampler2D texture0; uniform sampler2D texture1; uniform sampler2D texture2; uniform vec2 uOrg; out vec3 wp; out vec3 tn; out vec2 th;
float h21(vec2 p){ p=fract(p*vec2(123.34,456.21)); p+=dot(p,p+45.32); return fract(p.x*p.y); }
void main(){ vec2 cell=vertexTexCoord+uOrg; float a=h21(mod(cell,997.0)), b=h21(mod(cell,991.0)+17.0); vec2 p=(cell+0.15+0.7*vec2(a,b))*15.0; vec2 u=((p+20480.0)/20.0+0.5)/2049.0; float h=textureLod(texture0,u,0.0).r;
  vec2 n=(textureLod(texture1,u,0.0).xy*255.0-127.0)/127.0; float sl=1.0-sqrt(max(0.0,1.0-dot(n,n)));
  float f=textureLod(texture2,p/5200.0,0.0).r*0.65+textureLod(texture2,p/900.0+0.3,0.0).g*0.35+(textureLod(texture2,p/97.0,0.0).g-0.5)*0.12;
  float dc=length(p-uCam.xz); float s=step(0.505,f)*step(sl,0.27)*step(12.0,h)*step(h,690.0+a*70.0)*step(-dc,-1.0)*smoothstep(1720.0,1250.0,dc)*(0.65+0.75*b);
  if(max(abs(p.x-BASEX)-560.0,abs(p.y-BASEZ)-1750.0)<0.0||length(p-CITYV)<1500.0) s=0.0;
  vec3 v=vertexPosition*vec3(1.0,1.0,1.0)*s; wp=vec3(p.x,h-0.6,p.y)+v; tn=normalize(vec3(vertexPosition.x,1.3,vertexPosition.z)); th=vec2(vertexPosition.y/13.0,a); if(s<=0.0) gl_Position=vec4(2.0,2.0,2.0,1.0); else gl_Position=mvp*vec4(wp,1.0); })";
static const char *TREE_FS=R"(
in vec3 wp; in vec3 tn; in vec2 th; out vec4 o;
void main(){ vec3 N=normalize(tn); float sh=texture(texture1,guv(wp.xz)).w*cshadow(wp.xz); vec3 c=mix(vec3(0.028,0.055,0.020),vec3(0.085,0.092,0.026),th.y*th.y)*(0.35+0.85*th.x);
  c=c*(ambient(N)*(0.35+0.65*th.x)+SUN_COL*sh*max(dot(N,uSun)*0.8+0.2,0.0)); o=vec4(fog(c,wp),1.0); })";
static const char *CLOUD_VS=R"(#version 330
in vec3 vertexPosition; in vec2 vertexTexCoord; in vec4 vertexColor; uniform mat4 mvp; out vec3 wp; out vec2 uv; out vec4 vcol;
void main(){ wp=vertexPosition; uv=vertexTexCoord; vcol=vertexColor; gl_Position=mvp*vec4(vertexPosition,1.0); })";
static const char *CLOUD_FS=R"(
in vec3 wp; in vec2 uv; in vec4 vcol; out vec4 o; uniform sampler2D texture0; uniform vec3 uR; uniform vec3 uU; uniform vec3 uF;
void main(){ vec2 q=uv*2.0-1.0; float r2=dot(q,q); if(r2>1.0) discard; vec2 of=vcol.rg*vec2(7.3,3.7);
  float n=texture(texture0,uv*0.42+of+uTime*0.0008).r*0.62+texture(texture0,uv*1.15+of.yx).g*0.38;
  float den=(1.0-sqrt(r2))*1.25+(n-0.5)*1.55-0.10; float a=smoothstep(0.0,0.75,den)*smoothstep(1.0,0.7,r2); if(a<0.004) discard;
  vec2 b=(texture(texture0,uv*0.42+of).ba-0.5)*0.9+(texture(texture0,uv*1.15+of.yx).ba-0.5)*0.35;
  vec3 N=normalize(uR*(q.x*0.8+b.x)+uU*(q.y*0.8+b.y)-uF*0.75); vec3 v=normalize(wp-uCam);
  float sun=dot(N,uSun)*0.5+0.5; float hh=vcol.b; float fwd=pow(max(dot(v,uSun),0.0),10.0);
  float lit=clamp(0.25+0.55*hh+0.55*(sun-0.4)+0.25*q.y,0.0,1.2);
  vec3 c=mix(vec3(0.27,0.31,0.42),vec3(0.66,0.68,0.76),clamp(hh*0.75+0.25*(q.y*0.5+0.5),0.0,1.0));
  c+=SUN_COL*0.46*lit*lit;
  c+=vec3(1.9,1.2,0.65)*fwd*(1.0-0.75*smoothstep(0.0,0.7,den));
  o=vec4(fog(c,wp),a*vcol.a); })";

// ---------- meshes ----------
static Mesh gridMesh(int n,float step){ int s=n+3; Mesh m={}; m.vertexCount=s*s; m.triangleCount=(s-1)*(s-1)*2; m.vertices=(float*)MemAlloc(m.vertexCount*12); m.indices=(unsigned short*)MemAlloc(m.triangleCount*6);
  for(int j=0;j<s;j++)for(int i=0;i<s;i++){ float*v=m.vertices+(j*s+i)*3; bool e=i==0||j==0||i==s-1||j==s-1; v[0]=Clamp(i-1,0,n)*step; v[1]=e?-1:0; v[2]=Clamp(j-1,0,n)*step; } // outer ring = skirt
  int k=0; for(int j=0;j<s-1;j++)for(int i=0;i<s-1;i++){ int a=j*s+i; unsigned short q[6]={(unsigned short)a,(unsigned short)(a+s),(unsigned short)(a+1),(unsigned short)(a+1),(unsigned short)(a+s),(unsigned short)(a+s+1)}; for(int t=0;t<6;t++)m.indices[k++]=q[t]; }
  UploadMesh(&m,false); return m; }
static void bx(MB&m,float x0,float y0,float z0,float x1,float y1,float z1,bool solid=true){
  Vector3 a={x0,y0,z0},b={x1,y0,z0},c={x1,y0,z1},d={x0,y0,z1},e={x0,y1,z0},f={x1,y1,z0},g={x1,y1,z1},h={x0,y1,z1};
  m.quad(b,a,e,f); m.quad(d,c,g,h); m.quad(a,d,h,e); m.quad(c,b,f,g); m.quad(h,g,f,e); if(solid) boxes.push_back({{x0,y0,z0},{x1,y1,z1}}); }

static void structures(void){
  MB m;
  // city: 110m blocks, 26m streets. height falls off from downtown
  for(int j=-13;j<13;j++)for(int i=-13;i<13;i++){ float x=CX+(i+0.5f)*110,z=CZ+(j+0.5f)*110,d=hypotf(x-CX,z-CZ); if(d>1400||raw(x,z)<4||raw(x-45,z)<4||raw(x+45,z)<4) continue;
    if(GetRandomValue(0,99)<6+d*0.01f) continue; // GetRandomValue is reseeded before the call
    float core=expf(-d*d/(560.0f*560)); int k=core>0.45f?1:(d<900?2:3); float w=82.0f/k;
    for(int v=0;v<k;v++)for(int u=0;u<k;u++){ float r=hsh(i*7+u,j*5+v),r2=hsh(i*3+u+90,j*11+v); if(k==3&&r<0.2f) continue; float h=core>0.45f?120+r*r*260*core+60*core:(k==2?28+r*r*95+core*90:9+r*22);
      float cx=x-41+w*(u+0.5f),cz=z-41+w*(v+0.5f),hw=w*0.5f*(0.62f+0.28f*r2),hd=w*0.5f*(0.62f+0.28f*hsh(i+u*3,j+v*9)),y=CH-6;
      static const unsigned char pal[6][3]={{150,140,128},{118,122,130},{172,160,142},{92,98,110},{140,112,92},{188,184,176}}; const unsigned char*q=pal[(int)(r2*5.99f)]; m.cur={(unsigned char)(q[0]+r*18),(unsigned char)(q[1]+r2*18),(unsigned char)(q[2]+r*12),255};
      if(h>110){ float a=0.55f+0.2f*r2; bx(m,cx-hw,y,cz-hd,cx+hw,CH+h*a,cz+hd); bx(m,cx-hw*0.74f,CH+h*a,cz-hd*0.74f,cx+hw*0.74f,CH+h*0.88f,cz+hd*0.74f); bx(m,cx-hw*0.45f,CH+h*0.88f,cz-hd*0.45f,cx+hw*0.45f,CH+h,cz+hd*0.45f);
        m.cur={90,92,96,120}; if(r2>0.4f) m.cyl({cx,CH+h,cz},{cx,CH+h+35+30*r,cz},1.4f,0.3f,6); }
      else { bx(m,cx-hw,y,cz-hd,cx+hw,CH+h,cz+hd); m.cur={105,104,100,120}; if(h>20) bx(m,cx-hw*0.4f,CH+h,cz-hd*0.3f,cx+hw*0.2f,CH+h+4,cz+hd*0.3f,false); } } }
  // airbase
  for(int i=0;i<7;i++){ float z=BZ-540+i*180,x=BX+530,y=BH; Ring a,b; for(int k=0;k<=12;k++){ float t=PI*k/12; a.push_back({x-32,y+sinf(t)*19,z+cosf(t)*36}); b.push_back({x+44,y+sinf(t)*19,z+cosf(t)*36}); }
    m.cur={122,128,116,120}; for(int k=0;k<12;k++) m.quad(a[k],b[k],b[k+1],a[k+1]); m.cur={96,100,96,120}; m.fan(b,true); m.cur={34,36,38,120}; for(auto&v:a)v.x+=6; m.fan(a,false); boxes.push_back({{x-32,y-5,z-34},{x+44,y+17,z+34}}); }
  { float x=BX+520,z=BZ+760,y=BH; m.cur={196,192,182,120}; bx(m,x-7,y-2,z-7,x+7,y+42,z+7); bx(m,x-34,y-2,z-16,x-7,y+12,z+22); m.cur={60,90,100,40}; m.cyl({x,y+42,z},{x,y+50,z},10,13,8); m.cur={150,60,45,120}; m.cyl({x,y+50,z},{x,y+52,z},14,12,8); m.cyl({x,y+52,z},{x,y+68,z},0.5f,0.2f,5); boxes.push_back({{x-12,y+40,z-12},{x+12,y+53,z+12}}); }
  for(int i=0;i<6;i++){ float x=BX+450+(i%3)*42,z=BZ-900-(i/3)*42; m.cur={190,188,180,120}; m.cyl({x,BH-1,z},{x,BH+13,z},16,16,18); boxes.push_back({{x-14,BH-2,z-14},{x+14,BH+13,z+14}}); }
  for(int i=0;i<8;i++){ float x=BX+420+(i%2)*70,z=BZ+900+(i/2)*70; m.cur={168,154,130,120}; bx(m,x-26,BH-2,z-12,x+26,BH+11,z+12); }
  m.cur={150,148,140,120}; bx(m,BX+300,BH-1,BZ-760,BX+380,BH+16,BZ-700);
  structM=m.build(20);
}
static void clouds(void){ SetRandomSeed(77); auto R=[]{ return GetRandomValue(0,10000)/10000.0f; };
  for(int c=0;c<120;c++){ float a=R()*2*PI,d=sqrtf(R())*21000,x=cosf(a)*d,z=sinf(a)*d,sz=340+R()*R()*1000,y=1650+R()*900; if(fb(x/6000+3,z/6000,3)<-0.12f) continue; int n=14+(int)(sz/45); 
    for(int i=0;i<n;i++){ float t=R()*2*PI,q=sqrtf(R()); float px=cosf(t)*q*sz*1.25f,pz=sinf(t)*q*sz*0.95f,top=(1-q*q)*sz*0.62f*R(); float r=sz*(0.24f+0.26f*R())*(1-0.35f*q); puffs.push_back({{x+px,y+top+r*0.25f,z+pz},r,Clamp((top+r*0.3f)/(sz*0.7f),0,1),R()}); } }
  order.resize(puffs.size()); }

static Texture2D tex(const void*d,int w,int h,int fmt,int filter,int wrap,bool mip){ Texture2D t={}; t.id=rlLoadTexture(d,w,h,fmt,1); t.width=w;t.height=h;t.format=fmt;t.mipmaps=1; if(mip) GenTextureMipmaps(&t); SetTextureFilter(t,filter); SetTextureWrap(t,wrap); return t; }

void world_init(void){
  H.resize((size_t)GN*GN);
  par(GN,[](int j){ for(int i=0;i<GN;i++) H[(size_t)j*GN+i]=gen(i*CELL-HALF,j*CELL-HALF); });
  // thermal erosion: anything steeper than the talus angle slides downhill. kills single-sample spikes
  { std::vector<float> B(H.size()); for(int it=0;it<14;it++){ par(GN,[&](int j){ for(int i=0;i<GN;i++){ float h=H[(size_t)j*GN+i],d=0; const float T=CELL*1.45f; const int o[4][2]={{1,0},{-1,0},{0,1},{0,-1}};
      for(auto&q:o){ float e=at(i+q[0],j+q[1])-h; if(e>T)d+=e-T; else if(e<-T)d+=e+T; } B[(size_t)j*GN+i]=h+d*0.2f; } }); H.swap(B); } }
  // normals, ambient occlusion-ish curvature, and baked mountain shadows
  std::vector<unsigned char> nb((size_t)GN*GN*4); Vector3 s=gfx_sun; float sl=hypotf(s.x,s.z);
  par(GN,[&](int j){ for(int i=0;i<GN;i++){ float h=at(i,j); Vector3 n=Vector3Normalize({at(i-1,j)-at(i+1,j),2*CELL,at(i,j-1)-at(i,j+1)}); unsigned char*o=&nb[((size_t)j*GN+i)*4];
      float cv=0; for(int r:{3,9}) cv+=((at(i-r,j)+at(i+r,j)+at(i,j-r)+at(i,j+r))*0.25f-h)/(r*CELL); 
      float sh=1; if(h>-40){ float x=i,z=j,y=fmaxf(h,0)+3; float st=1.5f; for(int k=0;k<70;k++){ x+=s.x/sl*st; z+=s.z/sl*st; y+=s.y/sl*st*CELL; if(y>2300||x<1||z<1||x>GN-2||z>GN-2) break; int a=(int)x,b=(int)z; float fx=x-a,fz=z-b; const float*p=&H[(size_t)b*GN+a]; float g=(p[0]*(1-fx)+p[1]*fx)*(1-fz)+(p[GN]*(1-fx)+p[GN+1]*fx)*fz; sh=fminf(sh,0.5f+(y-g)/(6+k*1.6f)); if(sh<=0){sh=0;break;} st*=1.03f; } }
      o[0]=(unsigned char)(n.x*127+127.5f); o[1]=(unsigned char)(n.z*127+127.5f); o[2]=(unsigned char)(255*Clamp(0.92f-cv*0.9f,0.35f,1)); o[3]=(unsigned char)(255*Clamp(sh,0,1)); } });
  for(int j=0;j<NCH;j++)for(int i=0;i<NCH;i++){ float a=1e9,b=-1e9; for(int y=0;y<=CHUNK;y++)for(int x=0;x<=CHUNK;x++){ float h=at(i*CHUNK+x,j*CHUNK+y); a=fminf(a,h);b=fmaxf(b,h);} chMin[j][i]=a; chMax[j][i]=b; }
  tH=tex(H.data(),GN,GN,RL_PIXELFORMAT_UNCOMPRESSED_R32,TEXTURE_FILTER_BILINEAR,TEXTURE_WRAP_CLAMP,false);
  tN=tex(nb.data(),GN,GN,RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8,TEXTURE_FILTER_TRILINEAR,TEXTURE_WRAP_CLAMP,true);
  // tiling noise
  const int T=512; std::vector<float> f1(T*T),f2(T*T); auto tile=[](float x,float y,int per,int sd){ float s=0,a=0.5f; for(int o=0;o<6;o++){ float fx=x*per,fy=y*per; int ix=(int)fx,iy=(int)fy; fx-=ix;fy-=iy; fx=fx*fx*(3-2*fx);fy=fy*fy*(3-2*fy); auto g=[&](int a,int b){ return hsh((a%per)+sd+o*131,(b%per)+sd*7); }; s+=a*Lerp(Lerp(g(ix,iy),g(ix+1,iy),fx),Lerp(g(ix,iy+1),g(ix+1,iy+1),fx),fy); a*=0.5f; per*=2; } return s; };
  par(T,[&](int j){ for(int i=0;i<T;i++){ f1[j*T+i]=tile((float)i/T,(float)j/T,5,11); f2[j*T+i]=tile((float)i/T,(float)j/T,7,57); } });
  std::vector<unsigned char> n8(T*T*4); for(int j=0;j<T;j++)for(int i=0;i<T;i++){ auto g=[&](int a,int b){ return f1[((b+T)%T)*T+(a+T)%T]; }; unsigned char*o=&n8[(j*T+i)*4]; auto ct=[](float v){ return (unsigned char)(255*Clamp((v-0.5f)*1.5f+0.5f,0,1)); }; o[0]=ct(f1[j*T+i]); o[1]=ct(f2[j*T+i]); o[2]=(unsigned char)(255*Clamp(0.5f+(g(i-1,j)-g(i+1,j))*5,0,1)); o[3]=(unsigned char)(255*Clamp(0.5f+(g(i,j-1)-g(i,j+1))*5,0,1)); }
  tNoise=tex(n8.data(),T,T,RL_PIXELFORMAT_UNCOMPRESSED_R8G8B8A8,TEXTURE_FILTER_ANISOTROPIC_8X,TEXTURE_WRAP_REPEAT,true); 
  lod[0]=gridMesh(64,CELL); lod[1]=gridMesh(32,CELL*2); lod[2]=gridMesh(16,CELL*4); waterM=gridMesh(48,1750); domeM=GenMeshSphere(5000,24,24);
  { const int n=230; Mesh m={}; const int sd=5; m.vertexCount=n*n*sd*3; m.triangleCount=n*n*sd; m.vertices=(float*)MemAlloc(m.vertexCount*12); m.texcoords=(float*)MemAlloc(m.vertexCount*8); int k=0;
    for(int j=0;j<n;j++)for(int i=0;i<n;i++)for(int t=0;t<sd;t++){ float a=2*PI*t/sd,b=2*PI*(t+1)/sd; Vector3 v[3]={{cosf(a)*3.6f,0,sinf(a)*3.6f},{0,13,0},{cosf(b)*3.6f,0,sinf(b)*3.6f}}; for(int q=0;q<3;q++,k++){ m.vertices[k*3]=v[q].x;m.vertices[k*3+1]=v[q].y;m.vertices[k*3+2]=v[q].z; m.texcoords[k*2]=i-n/2; m.texcoords[k*2+1]=j-n/2; } } UploadMesh(&m,false); treeM=m; }
  SetRandomSeed(5); structures(); clouds();
  std::string k=std::string(LIB)+TextFormat("const vec2 BASE=vec2(%.1f,%.1f); const vec2 CITY=vec2(%.1f,%.1f);\n",BX,BZ,CX,CZ);
  sTer=gfx_shader(TER_VS,(k+TER_FS).c_str()); sWat=gfx_shader(NULL,(k+WAT_FS).c_str()); sSky=gfx_shader(NULL,SKY_FS); sStr=gfx_shader(NULL,STR_FS); sCloud=gfx_shader(CLOUD_VS,CLOUD_FS);
  std::string tv=TREE_VS; auto rep=[&](const char*a,std::string b){ size_t p; while((p=tv.find(a))!=std::string::npos) tv.replace(p,strlen(a),b); }; rep("BASEX",TextFormat("(%.1f)",BX+200)); rep("BASEZ",TextFormat("(%.1f)",BZ)); rep("CITYV",TextFormat("vec2(%.1f,%.1f)",CX,CZ));
  sTree=gfx_shader(tv.c_str(),(k+TREE_FS).c_str());
}
static Material mt(Shader s){ static Material m; static bool ok=false; if(!ok){ m=LoadMaterialDefault(); ok=true; } m.shader=s; m.maps[0].texture=tH; m.maps[0].color=WHITE; m.maps[1].texture=tN; m.maps[1].color=WHITE; m.maps[2].texture=tNoise; return m; }

void world_draw_sky(Camera3D c){ rlDrawRenderBatchActive(); rlDisableBackfaceCulling(); rlDisableDepthMask(); rlDisableDepthTest(); DrawMesh(domeM,mt(sSky),MatrixTranslate(c.position.x,c.position.y,c.position.z)); rlEnableDepthTest(); rlEnableDepthMask(); rlEnableBackfaceCulling(); }
void world_draw(Camera3D c){
  rlDrawRenderBatchActive(); rlDisableBackfaceCulling(); rlDisableColorBlend();
  Vector3 f=Vector3Normalize(Vector3Subtract(c.target,c.position)); float half=atanf(tanf(c.fovy*0.5f*DEG2RAD)*2.6f); // cone around the view, assumes aspect <= 2.4
  Material m=mt(sTer); const float cs=CHUNK*CELL;
  for(int j=0;j<NCH;j++)for(int i=0;i<NCH;i++){ if(chMax[j][i]<-5) continue; Vector3 o={i*cs-HALF,0,j*cs-HALF}; float a=fmaxf(chMin[j][i],-10),b=chMax[j][i]; Vector3 k={o.x+cs/2,(a+b)/2,o.z+cs/2}; float r=sqrtf(cs*cs*0.5f+(b-a)*(b-a)*0.25f); Vector3 v=Vector3Subtract(k,c.position); float d=Vector3Length(v);
    if(d>r){ float ang=acosf(Clamp(Vector3DotProduct(v,f)/d,-1,1)); if(ang>half+asinf(r/d)) continue; }
    DrawMesh(lod[d<4500?0:d<10000?1:2],m,MatrixTranslate(o.x,0,o.z)); }
  DrawMesh(structM,mt(sStr),MatrixIdentity());
  if(c.position.y-world_height(c.position.x,c.position.z)<1500){ float org[2]={floorf(c.position.x/15),floorf(c.position.z/15)}; SetShaderValue(sTree,GetShaderLocation(sTree,"uOrg"),org,SHADER_UNIFORM_VEC2); DrawMesh(treeM,mt(sTree),MatrixIdentity()); }
  float q=1750; DrawMesh(waterM,mt(sWat),MatrixTranslate(floorf(c.position.x/q)*q-24*q,0,floorf(c.position.z/q)*q-24*q));
  rlEnableColorBlend(); rlEnableBackfaceCulling();
}
void world_draw_clouds(Camera3D c){
  Vector3 f=Vector3Normalize(Vector3Subtract(c.target,c.position)),r=Vector3Normalize(Vector3CrossProduct(f,c.up)),u=Vector3CrossProduct(r,f); int n=0;
  for(size_t i=0;i<puffs.size();i++){ float d=Vector3DotProduct(Vector3Subtract(puffs[i].p,c.position),f); if(d>-puffs[i].r*0.2f) order[n++]={-d,(int)i}; }
  std::sort(order.begin(),order.begin()+n);
  rlDrawRenderBatchActive(); SetShaderValue(sCloud,GetShaderLocation(sCloud,"uR"),&r,SHADER_UNIFORM_VEC3); SetShaderValue(sCloud,GetShaderLocation(sCloud,"uU"),&u,SHADER_UNIFORM_VEC3); SetShaderValue(sCloud,GetShaderLocation(sCloud,"uF"),&f,SHADER_UNIFORM_VEC3);
  BeginShaderMode(sCloud); rlDisableDepthMask(); rlDisableBackfaceCulling(); rlSetTexture(tNoise.id); rlBegin(RL_QUADS);
  for(int k=0;k<n;k++){ const Puff&p=puffs[order[k].second]; float d=Vector3Distance(p.p,c.position); float a=Clamp((d-p.r*0.25f)/(p.r*1.1f),0,1)*Clamp((26000-d)/8000,0,1); if(a<=0.01f) continue;
    Vector3 R=Vector3Scale(r,p.r*1.25f),U=Vector3Scale(u,p.r*1.05f); rlColor4ub((unsigned char)(p.seed*255),(unsigned char)(fmodf(p.seed*37,1)*255),(unsigned char)(p.h*255),(unsigned char)(a*235));
    rlTexCoord2f(0,0); rlVertex3f(p.p.x-R.x-U.x,p.p.y-R.y-U.y,p.p.z-R.z-U.z); rlTexCoord2f(1,0); rlVertex3f(p.p.x+R.x-U.x,p.p.y+R.y-U.y,p.p.z+R.z-U.z);
    rlTexCoord2f(1,1); rlVertex3f(p.p.x+R.x+U.x,p.p.y+R.y+U.y,p.p.z+R.z+U.z); rlTexCoord2f(0,1); rlVertex3f(p.p.x-R.x+U.x,p.p.y-R.y+U.y,p.p.z-R.z+U.z); }
  rlEnd(); rlSetTexture(0); EndShaderMode(); rlDrawRenderBatchActive(); rlEnableBackfaceCulling(); rlEnableDepthMask();
}
