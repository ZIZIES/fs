#include "gfx.h"
#include "glad.h"
#include <string>
#include <vector>
#include <cstdio>

const char *GLSL_ATMOS = R"(
uniform vec3 uSun; uniform vec3 uCam; uniform float uTime;
const vec3 SUN_COL = vec3(3.3,2.55,1.75);
float hash21(vec2 p){ p=fract(p*vec2(123.34,456.21)); p+=dot(p,p+45.32); return fract(p.x*p.y); }
float vnoise(vec2 p){ vec2 i=floor(p),f=fract(p); f=f*f*(3.0-2.0*f);
  return mix(mix(hash21(i),hash21(i+vec2(1,0)),f.x),mix(hash21(i+vec2(0,1)),hash21(i+vec2(1,1)),f.x),f.y); }
float fbm(vec2 p){ float a=0.5,s=0.0; for(int i=0;i<5;i++){ s+=a*vnoise(p); p=p*2.03+17.1; a*=0.5; } return s; }
vec3 sky(vec3 d){
  float h=max(d.y,0.0);
  vec3 zen=vec3(0.055,0.16,0.42), mid=vec3(0.24,0.42,0.68), hor=vec3(0.80,0.72,0.62);
  vec3 c=mix(mid,zen,smoothstep(0.08,0.75,h));
  c=mix(hor,c,1.0-exp(-h*7.5));
  float s=max(dot(d,uSun),0.0);
  c+=vec3(1.0,0.55,0.22)*(0.45*pow(s,6.0)*exp(-h*2.0)+0.6*pow(s,48.0));
  return c;
}
vec3 fog(vec3 col, vec3 wp){
  vec3 v=wp-uCam; float dist=length(v); vec3 d=v/max(dist,1e-3);
  float hh=2600.0; float dy=wp.y-uCam.y;
  float k=exp(-max(uCam.y,0.0)/hh)*(abs(dy)>1.0 ? (1.0-exp(-dy/hh))/(dy/hh) : 1.0);
  float f=1.0-exp(-dist*k*0.000075);
  vec3 fd=normalize(vec3(d.x,max(d.y,0.015),d.z));
  return mix(col, sky(fd), clamp(f,0.0,1.0));
}
vec3 ambient(vec3 n){ return mix(vec3(0.20,0.19,0.17),vec3(0.36,0.48,0.68),n.y*0.5+0.5); }
)";
const char *GFX_VS = R"(#version 330
in vec3 vertexPosition; in vec3 vertexNormal; in vec4 vertexColor; in vec2 vertexTexCoord;
uniform mat4 mvp; uniform mat4 matModel;
out vec3 wp; out vec3 wn; out vec3 lp; out vec3 ln; out vec4 vcol; out vec2 uv;
void main(){ vec4 w=matModel*vec4(vertexPosition,1.0); wp=w.xyz; wn=mat3(matModel)*vertexNormal;
  lp=vertexPosition; ln=vertexNormal; vcol=vertexColor; uv=vertexTexCoord; gl_Position=mvp*vec4(vertexPosition,1.0); }
)";
static const char *POST_VS = R"(#version 330
in vec3 vertexPosition; in vec2 vertexTexCoord; uniform mat4 mvp; out vec2 uv;
void main(){ uv=vertexTexCoord; gl_Position=mvp*vec4(vertexPosition,1.0); })";
static const char *BRIGHT_FS = R"(#version 330
in vec2 uv; out vec4 o; uniform sampler2D texture0; uniform vec2 px; uniform float thr;
void main(){ vec3 s=vec3(0); for(int y=-1;y<=2;y++)for(int x=-1;x<=2;x++){ vec3 c=min(texture(texture0,uv+(vec2(x,y)-0.5)*px).rgb,vec3(24.0));
  float l=max(c.r,max(c.g,c.b)); s+=c*max(l-thr,0.0)/max(l,1e-3);} o=vec4(s/16.0,1); })";
static const char *BLUR_FS = R"(#version 330
in vec2 uv; out vec4 o; uniform sampler2D texture0; uniform vec2 px;
void main(){ vec3 s=texture(texture0,uv).rgb*0.19648; 
  s+=(texture(texture0,uv+px*1.41176).rgb+texture(texture0,uv-px*1.41176).rgb)*0.29691;
  s+=(texture(texture0,uv+px*3.29412).rgb+texture(texture0,uv-px*3.29412).rgb)*0.09447;
  s+=(texture(texture0,uv+px*5.17647).rgb+texture(texture0,uv-px*5.17647).rgb)*0.01038; o=vec4(s,1); })";
static const char *FINAL_FS = R"(#version 330
in vec2 uv; out vec4 o; uniform sampler2D texture0; uniform sampler2D b1; uniform sampler2D b2;
uniform float radial; uniform float expo; uniform float dmg; uniform float t;
vec3 aces(vec3 x){ return clamp((x*(2.51*x+0.03))/(x*(2.43*x+0.59)+0.14),0.0,1.0); }
void main(){ vec2 c=uv-0.5; vec3 col=vec3(0);
  if(radial>0.01){ float r=dot(c,c); for(int i=0;i<8;i++) col+=texture(texture0,uv-c*radial*r*0.16*(float(i)/7.0)).rgb; col/=8.0; }
  else col=texture(texture0,uv).rgb;
  col+=texture(b1,uv).rgb*0.45+texture(b2,uv).rgb*0.40;
  col*=expo*0.62; col=aces(col); col=pow(col,vec3(1.0/2.2));
  col=mix(vec3(dot(col,vec3(.299,.587,.114))),col,1.12);
  float v=dot(c,c); col*=1.0-v*0.55; col=mix(col,vec3(0.55,0.02,0.0),clamp(dmg*v*2.6,0.0,0.85));
  col+=(fract(sin(dot(uv+t,vec2(12.9898,78.233)))*43758.5453)-0.5)*0.012; o=vec4(col,1); })";

RenderTexture2D gfx_out; Vector3 gfx_sun, gfx_cam; float gfx_radial=0, gfx_exposure=1, gfx_damage=0;
static int W,H; static float gtime;
static RenderTexture2D msaa, hdr, b1a,b1b,b2a,b2b; static unsigned rbC, rbD;
static Shader sBright,sBlur,sFinal;
struct Reg { Shader s; int sun,cam,time; };
static std::vector<Reg> regs;

static RenderTexture2D rt16(int w,int h){
  RenderTexture2D r={}; r.id=rlLoadFramebuffer(); rlEnableFramebuffer(r.id);
  r.texture.id=rlLoadTexture(NULL,w,h,RL_PIXELFORMAT_UNCOMPRESSED_R16G16B16A16,1);
  r.texture.width=w; r.texture.height=h; r.texture.format=RL_PIXELFORMAT_UNCOMPRESSED_R16G16B16A16; r.texture.mipmaps=1;
  rlFramebufferAttach(r.id,r.texture.id,RL_ATTACHMENT_COLOR_CHANNEL0,RL_ATTACHMENT_TEXTURE2D,0);
  SetTextureFilter(r.texture,TEXTURE_FILTER_BILINEAR); SetTextureWrap(r.texture,TEXTURE_WRAP_CLAMP);
  rlDisableFramebuffer(); return r;
}
static void targets(int w,int h){
  W=w;H=h;
  msaa={}; glGenFramebuffers(1,&msaa.id); glBindFramebuffer(GL_FRAMEBUFFER,msaa.id);
  glGenRenderbuffers(1,&rbC); glBindRenderbuffer(GL_RENDERBUFFER,rbC); glRenderbufferStorageMultisample(GL_RENDERBUFFER,4,GL_RGBA16F,w,h);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,rbC);
  glGenRenderbuffers(1,&rbD); glBindRenderbuffer(GL_RENDERBUFFER,rbD); glRenderbufferStorageMultisample(GL_RENDERBUFFER,4,GL_DEPTH_COMPONENT32F,w,h);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_ATTACHMENT,GL_RENDERBUFFER,rbD);
  if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE) fprintf(stderr,"gfx: msaa fbo incomplete\n");
  glBindRenderbuffer(GL_RENDERBUFFER,0); glBindFramebuffer(GL_FRAMEBUFFER,0);
  msaa.texture.width=w; msaa.texture.height=h;
  hdr=rt16(w,h); b1a=rt16(w/4,h/4); b1b=rt16(w/4,h/4); b2a=rt16(w/16,h/16); b2b=rt16(w/16,h/16);
  gfx_out=LoadRenderTexture(w,h); SetTextureFilter(gfx_out.texture,TEXTURE_FILTER_BILINEAR);
}
void gfx_init(int w,int h){
  gfx_sun=Vector3Normalize({0.55f,0.36f,-0.70f});
  targets(w,h);
  sBright=LoadShaderFromMemory(POST_VS,BRIGHT_FS); sBlur=LoadShaderFromMemory(POST_VS,BLUR_FS); sFinal=LoadShaderFromMemory(POST_VS,FINAL_FS);
  rlSetClipPlanes(0.8,60000.0);
}
void gfx_resize(int w,int h){
  if(w==W&&h==H) return;
  glDeleteFramebuffers(1,&msaa.id); glDeleteRenderbuffers(1,&rbC); glDeleteRenderbuffers(1,&rbD);
  RenderTexture2D *a[]={&hdr,&b1a,&b1b,&b2a,&b2b};
  for(auto r:a){ rlUnloadTexture(r->texture.id); rlUnloadFramebuffer(r->id); }
  UnloadRenderTexture(gfx_out); targets(w,h);
}
Shader gfx_shader(const char *vs,const char *fs){
  std::string f=std::string("#version 330\n")+GLSL_ATMOS+fs;
  Shader s=LoadShaderFromMemory(vs?vs:GFX_VS,f.c_str());
  if(s.id==rlGetShaderIdDefault()) fprintf(stderr,"gfx: SHADER FAILED TO COMPILE\n");
  regs.push_back({s,GetShaderLocation(s,"uSun"),GetShaderLocation(s,"uCam"),GetShaderLocation(s,"uTime")});
  return s;
}
void gfx_begin(Camera3D cam,float time){
  gfx_cam=cam.position; gtime=time;
  for(auto&r:regs){ SetShaderValue(r.s,r.sun,&gfx_sun,SHADER_UNIFORM_VEC3); SetShaderValue(r.s,r.cam,&gfx_cam,SHADER_UNIFORM_VEC3); SetShaderValue(r.s,r.time,&time,SHADER_UNIFORM_FLOAT); }
  BeginTextureMode(msaa); ClearBackground(BLACK); BeginMode3D(cam);
}
static void pass(RenderTexture2D dst,Texture2D src,Shader s){
  BeginTextureMode(dst); BeginShaderMode(s); rlDisableColorBlend();
  // both are render textures, so flip once to keep orientation
  DrawTexturePro(src,{0,0,(float)src.width,-(float)src.height},{0,0,(float)dst.texture.width,(float)dst.texture.height},{0,0},0,WHITE);
  EndShaderMode(); rlEnableColorBlend(); EndTextureMode();
}
static void setv2(Shader s,const char*n,float x,float y){ float v[2]={x,y}; SetShaderValue(s,GetShaderLocation(s,n),v,SHADER_UNIFORM_VEC2); }
static void setf(Shader s,const char*n,float v){ SetShaderValue(s,GetShaderLocation(s,n),&v,SHADER_UNIFORM_FLOAT); }
void gfx_end(void){
  EndMode3D(); EndTextureMode();
  glBindFramebuffer(GL_READ_FRAMEBUFFER,msaa.id); glBindFramebuffer(GL_DRAW_FRAMEBUFFER,hdr.id);
  glBlitFramebuffer(0,0,W,H,0,0,W,H,GL_COLOR_BUFFER_BIT,GL_NEAREST); glBindFramebuffer(GL_FRAMEBUFFER,0);
  setv2(sBright,"px",1.0f/W,1.0f/H); setf(sBright,"thr",1.35f); pass(b1a,hdr.texture,sBright);
  for(int i=0;i<2;i++){ setv2(sBlur,"px",4.0f/W,0); pass(b1b,b1a.texture,sBlur); setv2(sBlur,"px",0,4.0f/H); pass(b1a,b1b.texture,sBlur); }
  setv2(sBright,"px",4.0f/W,4.0f/H); setf(sBright,"thr",0.0f); pass(b2a,b1a.texture,sBright);
  for(int i=0;i<3;i++){ setv2(sBlur,"px",16.0f/W,0); pass(b2b,b2a.texture,sBlur); setv2(sBlur,"px",0,16.0f/H); pass(b2a,b2b.texture,sBlur); }
  setf(sFinal,"radial",gfx_radial); setf(sFinal,"expo",gfx_exposure); setf(sFinal,"dmg",gfx_damage); setf(sFinal,"t",fmodf(gtime,10.0f));
  BeginTextureMode(gfx_out); BeginShaderMode(sFinal); rlDisableColorBlend();
  SetShaderValueTexture(sFinal,GetShaderLocation(sFinal,"b1"),b1a.texture); SetShaderValueTexture(sFinal,GetShaderLocation(sFinal,"b2"),b2a.texture);
  DrawTexturePro(hdr.texture,{0,0,(float)W,-(float)H},{0,0,(float)W,(float)H},{0,0},0,WHITE);
  EndShaderMode(); rlEnableColorBlend(); EndTextureMode();
}
void gfx_save(const char*png){ Image i=LoadImageFromTexture(gfx_out.texture); ImageFlipVertical(&i); ImageFormat(&i,PIXELFORMAT_UNCOMPRESSED_R8G8B8); ExportImage(i,png); UnloadImage(i); }
