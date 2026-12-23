// fx: billboard particles, ribbon trails, tracers, afterburner flames. one shader, premultiplied blending
#include "game.h"
#include "mb.h"
#include <algorithm>
struct Fx { Vector3 p,v; float t,life,s0,s1,emis,seed; Color c; unsigned char kind; }; // kind 0 puff, 1 fireball (burns into smoke), 2 streak
struct TrailPt { Vector3 p; float t,s; };
struct Trail { bool used,owned; float width,grow,life,emis; Color c; int n,head; TrailPt pt[TRAIL_N]; };
static Fx fx[MAXFX]; static int nfx; static Trail tr[MAXT]; static float now; static Shader sh,shf; static Mesh flame; static Material fmat; static int uLen,uRad,uInt;
static const char *FX_VS="#version 330\nin vec3 vertexPosition; in vec3 vertexNormal; in vec4 vertexColor; in vec2 vertexTexCoord; uniform mat4 mvp; out vec3 wp; out vec3 prm; out vec4 vcol; out vec2 uv; void main(){ wp=vertexPosition; prm=vertexNormal; vcol=vertexColor; uv=vertexTexCoord; gl_Position=mvp*vec4(vertexPosition,1.0); }";
void fx_init(void){
  sh=gfx_shader(FX_VS,R"(
in vec3 wp; in vec3 prm; in vec4 vcol; in vec2 uv; out vec4 o;
void main(){ float a=vcol.a; vec3 c=pow(vcol.rgb,vec3(2.2)); vec2 q=uv*2.0-1.0; float up=0.3;
  if(prm.z<0.5){ float r=length(q); if(r>1.0)discard; float n=vnoise(uv*3.0+prm.y*37.0)*0.6+vnoise(uv*7.0+prm.y*91.0)*0.4; float rough=prm.x>6.0?0.15:0.85; a*=smoothstep(1.0,0.25,r+(n-0.5)*rough); up=-q.y; }
  else if(prm.z<1.5){ float n=vnoise(vec2(uv.x*0.09,uv.y*2.0)+prm.y*13.0); float e=clamp(1.0-q.y*q.y,0.0,1.0); a*=e*mix(0.65+0.6*n,1.0,0.3); up=0.35; }
  else { a*=pow(clamp(1.0-q.y*q.y,0.0,1.0),2.0)*smoothstep(0.0,0.5,uv.x); }
  vec3 sm=c*(ambient(vec3(0.0,clamp(up,-1.0,1.0),0.0))+SUN_COL*(0.34+0.22*up)*(0.8+0.6*pow(max(dot(normalize(wp-uCam),uSun),0.0),8.0)));
  float e=prm.x; float k=clamp(e*0.6,0.0,1.0); o=vec4(mix(fog(sm,wp)*a, c*e*a, k), a*mix(1.0,0.25,k)); })");
  shf=gfx_shader(R"(#version 330
in vec3 vertexPosition; in vec3 vertexNormal; uniform mat4 mvp; uniform mat4 matModel; uniform float uLen; uniform float uRad; uniform float uTime; out vec3 wp; out vec3 wn; out float zz;
void main(){ float z=vertexPosition.z; zz=z; float r=uRad*(1.0-0.75*z*z)*(1.0+0.05*sin(z*38.0-uTime*70.0)); vec3 p=vec3(vertexPosition.xy*r,z*uLen); vec4 w=matModel*vec4(p,1.0); wp=w.xyz; wn=mat3(matModel)*vec3(vertexPosition.xy,0.0); gl_Position=mvp*vec4(p,1.0); })",R"(
in vec3 wp; in vec3 wn; in float zz; uniform float uInt; out vec4 o;
void main(){ float z=clamp(zz,0.0,1.0); vec3 N=normalize(wn+vec3(1e-5)),V=normalize(uCam-wp); float f=pow(clamp(abs(dot(N,V)),0.0,1.0),1.8); float dia=pow(0.5+0.5*cos(z*30.0),5.0)*exp(-z*2.2); vec3 c=mix(vec3(0.55,0.65,1.6),vec3(2.0,0.75,0.22),smoothstep(0.0,0.45,z))*pow(1.0-z,1.6)*1.7+vec3(2.6,1.7,1.0)*dia*1.4; o=vec4(c*f*uInt,0.0); })");
  uLen=GetShaderLocation(shf,"uLen"); uRad=GetShaderLocation(shf,"uRad"); uInt=GetShaderLocation(shf,"uInt");
  MB m; std::vector<Ring> r; for(int i=0;i<=20;i++) r.push_back(ring(i/20.0f,0,0,1,1,1,2,20)); m.loft(r,false,false); flame=m.build(); fmat=LoadMaterialDefault(); fmat.shader=shf;
}
void fx_clear(void){ nfx=0; for(auto&t:tr)t={}; }
static void add(Fx f){ if(nfx<MAXFX) fx[nfx++]=f; else fx[rand()%MAXFX]=f; }
void fx_puff(Vector3 p,Vector3 v,float life,float s0,float s1,Color c,float emis){ add({p,v,0,life,s0,s1,emis,frand(0,1),c,0}); }
void fx_spark(Vector3 p,Vector3 v,int n){ for(int i=0;i<n;i++) add({p,v+vrand(70),0,frand(0.15f,0.45f),0.16f,0.05f,14,0,{255,190,110,255},2}); fx_puff(p,v,0.07f,2.2f,3,{255,200,130,255},9); }
void fx_explosion(Vector3 p,Vector3 v,float s){
  fx_puff(p,v,0.10f,15*s,22*s,{255,225,180,255},16);
  for(int i=0;i<(int)(16*s)+8;i++){ Vector3 d=vrand(1); add({p+d*(3*s),v+d*(26*s),0,frand(1.1f,2.4f)*(0.7f+0.3f*s),frand(3,6)*s,frand(9,16)*s,frand(5,9),frand(0,1),{255,150,60,235},1}); }
  for(int i=0;i<(int)(40*s);i++){ Vector3 d=Vector3Normalize(vrand(1)); add({p,v+d*frand(50,190),0,frand(0.4f,1.3f),0.30f*s,0.08f,13,0,{255,180,90,255},2}); }
}
int trail_new(float w,float g,float life,Color c,float e){ int b=0; float bt=1e9; for(int i=0;i<MAXT;i++){ if(!tr[i].used){b=i;break;} if(!tr[i].owned){ float t=tr[i].pt[tr[i].head].t; if(t<bt){bt=t;b=i;} } } tr[b]={}; Trail&t=tr[b]; t.used=t.owned=true; t.width=w;t.grow=g;t.life=life;t.c=c;t.emis=e; return b; }
void trail_add(int i,Vector3 p,float s){ Trail&t=tr[i]; int prev=(t.head+TRAIL_N-1)%TRAIL_N; if(t.n>1&&now-t.pt[prev].t<t.life/(TRAIL_N-4)){ t.pt[t.head]={p,now,s}; return; } if(t.n)t.head=(t.head+1)%TRAIL_N; if(t.n<TRAIL_N)t.n++; t.pt[t.head]={p,now,s}; }
void trail_free(int i){ tr[i].owned=false; }
void fx_step(float dt){ now+=dt; for(int i=0;i<nfx;){ Fx&f=fx[i]; f.t+=dt; if(f.t>=f.life){ fx[i]=fx[--nfx]; continue; } f.p=f.p+f.v*dt; f.v=f.v*(1-fminf(1,dt*(f.kind==2?0.6f:1.6f))); if(f.kind==2)f.v.y-=30*dt; if(f.kind==1)f.v.y+=3*dt; i++; }
  for(auto&t:tr) if(t.used&&!t.owned&&(t.n==0||now-t.pt[t.head].t>t.life)) t.used=false; }
static void vert(Vector3 p,float u,float v){ rlTexCoord2f(u,v); rlVertex3f(p.x,p.y,p.z); }
static void strip(Vector3 a,Vector3 b,float w,Vector3 cam,Color c,float e){ Vector3 d=Vector3Normalize(b-a),s=Vector3Normalize(Vector3CrossProduct(d,cam-b))*w; rlColor4ub(c.r,c.g,c.b,c.a); rlNormal3f(e,0,2); vert(a-s,0,0); vert(a+s,0,1); vert(b+s,1,1); vert(b-s,1,0); }
void fx_draw(Camera3D cam){
  rlDrawRenderBatchActive(); rlDisableBackfaceCulling(); rlDisableDepthMask(); BeginShaderMode(sh); rlSetBlendMode(RL_BLEND_ALPHA_PREMULTIPLY);
  Vector3 F=Vector3Normalize(cam.target-cam.position),R=Vector3Normalize(Vector3CrossProduct(F,cam.up)),U=Vector3CrossProduct(R,F);
  rlSetTexture(rlGetTextureIdDefault()); rlBegin(RL_QUADS);
  for(auto&t:tr){ if(!t.used||t.n<2)continue; Vector3 ps={0,0,0}; bool have=false; float u=0; for(int k=0;k+1<t.n;k++){ TrailPt&a=t.pt[(t.head-t.n+1+k+TRAIL_N*2)%TRAIL_N],&b=t.pt[(t.head-t.n+2+k+TRAIL_N*2)%TRAIL_N]; float ta=(now-a.t)/t.life,tb=(now-b.t)/t.life; float len=Vector3Distance(a.p,b.p); float u0=a.t*250,u1=u0+len; u=u1; (void)u;
      if(tb>=1||(a.s<=0.01f&&b.s<=0.01f)){have=false;continue;} ta=fminf(ta,1); Vector3 d=b.p-a.p; Vector3 s=Vector3CrossProduct(d,cam.position-b.p); float sl=Vector3Length(s); if(sl<1e-4f){have=false;continue;} s=s*(1/sl); if(!have)ps=s; have=true; if(Vector3DotProduct(ps,s)<0)s=s*-1;
      float wa=t.width+t.grow*sqrtf(ta)*t.life*0.5f,wb=t.width+t.grow*sqrtf(tb)*t.life*0.5f; auto al=[&](float x,float st){ return (unsigned char)(t.c.a*sat(st)*(1-x)*(1-x)*0.85f); }; int id=&t-tr;
      rlNormal3f(t.emis,id*0.37f,1); rlColor4ub(t.c.r,t.c.g,t.c.b,al(ta,a.s)); vert(a.p-ps*wa,u0,0); vert(a.p+ps*wa,u0,1); rlColor4ub(t.c.r,t.c.g,t.c.b,al(tb,b.s)); vert(b.p+s*wb,u1,1); vert(b.p-s*wb,u1,0); ps=s; } }
  static std::vector<std::pair<float,int>> ord; ord.clear(); for(int i=0;i<nfx;i++){ float d=Vector3DotProduct(fx[i].p-cam.position,F); if(d>0.5f) ord.push_back({-d,i}); } std::sort(ord.begin(),ord.end());
  for(auto&o:ord){ Fx&f=fx[o.second]; float t=f.t/f.life; if(f.kind==2){ Vector3 rel=f.v*0.028f; Color c=f.c; c.a=(unsigned char)(c.a*(1-t)); strip(f.p-rel,f.p,Lerp(f.s0,f.s1,t),cam.position,c,f.emis); continue; }
    float s=Lerp(f.s0,f.s1,1-(1-t)*(1-t)),e=f.emis; Color c=f.c; float a=c.a*(1-t)*fminf(1,(-o.first)/8); if(f.kind==1){ float h=sat(1-t*3.0f); e*=h*h; c={(unsigned char)Lerp(58,255,h),(unsigned char)Lerp(54,150,h),(unsigned char)Lerp(52,60,h),255}; a=235*(1-t*t); } else if(e<=0) a*=sat(f.t/0.03f);
    float an=f.seed*6.28f+(f.kind==1?t*0.5f:0); Vector3 r=R*(cosf(an)*s)+U*(sinf(an)*s),u=U*(cosf(an)*s)-R*(sinf(an)*s); rlColor4ub(c.r,c.g,c.b,(unsigned char)clampf(a,0,255)); rlNormal3f(e,f.seed,0); vert(f.p-r-u,0,1); vert(f.p+r-u,1,1); vert(f.p+r+u,1,0); vert(f.p-r+u,0,0); }
  for(int i=0;i<MAXB;i++){ Bullet&b=G.b[i]; if(!b.used||i%2)continue; Vector3 d=Vector3Normalize(b.vel); float cd=Vector3Distance(b.pos,cam.position); strip(b.pos-d*fminf(26,b.t*1000),b.pos,0.10f+cd*0.0011f,cam.position,b.team==TEAM_BLUE?Color{255,190,90,255}:Color{255,60,45,255},16); }
  rlEnd(); rlSetTexture(0); EndShaderMode(); rlDrawRenderBatchActive(); rlSetBlendMode(RL_BLEND_ALPHA); rlEnableDepthMask(); rlEnableBackfaceCulling();
}
void fx_flame_at(const JetModel&j,Matrix xf,float b,Vector3 cam){ (void)cam; if(b<0.03f||j.nozzle_r<=0)return; rlDrawRenderBatchActive(); rlDisableBackfaceCulling(); rlDisableDepthMask(); rlSetBlendMode(RL_BLEND_ALPHA_PREMULTIPLY);
  for(int k=0;k<2;k++) for(int pass=0;pass<2;pass++){ float len=(2.5f+7.5f*b)*(pass?0.5f:1)*frand(0.95f,1.05f),r=j.nozzle_r*(pass?0.55f:0.88f),in=b*(pass?1.5f:0.9f); SetShaderValue(shf,uLen,&len,SHADER_UNIFORM_FLOAT); SetShaderValue(shf,uRad,&r,SHADER_UNIFORM_FLOAT); SetShaderValue(shf,uInt,&in,SHADER_UNIFORM_FLOAT); DrawMesh(flame,fmat,MatrixMultiply(MatrixTranslate(j.nozzle[k].x,j.nozzle[k].y,j.nozzle[k].z-0.15f),xf)); }
  rlSetBlendMode(RL_BLEND_ALPHA); rlEnableDepthMask(); rlEnableBackfaceCulling(); }
void fx_flames(const Plane&p,Camera3D cam){ fx_flame_at(models[p.type],plane_xf(p),p.burner,cam.position); }
