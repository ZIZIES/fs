#include "jet.h"
#include <string>
Vector3 jet_rim={0,0,0};
static const char *JET_MAIN = R"(
void main(){
  vec3 N=normalize(wn), V=normalize(uCam-wp); if(dot(N,V)<0.0) N=-N;
  float a=vcol.a; vec3 base=vcol.rgb; float gloss=0.35, metal=0.0;
  if(a>0.9) base=paint(lp,normalize(ln),base);
  else if(a>0.4){ metal=1.0; gloss=0.6; base*=0.85+0.3*vnoise(lp.xz*6.0); }
  else gloss=0.04;
  base=pow(clamp(base,0.0,1.0),vec3(2.2));
  float ndl=max(dot(N,uSun),0.0); vec3 H=normalize(uSun+V); float ndh=max(dot(N,H),0.0);
  float fr=pow(1.0-max(dot(N,V),0.0),5.0);
  vec3 F=mix(vec3(0.04),base,metal); F+=(1.0-F)*fr*gloss;
  vec3 R=reflect(-V,N); vec3 env=R.y>0.0?sky(R):mix(sky(vec3(R.x,0.02,R.z)),vec3(0.10,0.12,0.13),smoothstep(0.0,-0.25,R.y));
  float spw=mix(24.0,90.0,metal);
  vec3 c=base*(1.0-metal*0.75)*(ambient(N)+SUN_COL*ndl);
  c+=env*F*(gloss*1.6)+SUN_COL*F*pow(ndh,spw)*gloss*(spw*0.06)*step(0.001,ndl);
  // nozzle interior glow
  for(int i=0;i<2;i++){ float d=length(lp-uNoz[i]); if(a<0.9) c+=vec3(3.4,1.1,0.25)*uBurn*exp(-d*d*1.6/(uNozR*uNozR)); }
  o=vec4(fog(c,wp)+uRim*(0.22+pow(1.0-max(dot(N,V),0.0),2.0)),1.0);
}
)";
static Shader canopy_sh; static bool canopy_ok=false;
void jet_finish(JetModel *j){
  std::string f="in vec3 wp; in vec3 wn; in vec3 lp; in vec3 ln; in vec4 vcol; out vec4 o; uniform float uBurn; uniform vec3 uNoz[2]; uniform float uNozR; uniform vec3 uRim;\n";
  f+=j->paint_glsl?j->paint_glsl:"vec3 paint(vec3 p,vec3 n,vec3 b){return b;}"; f+=JET_MAIN;
  j->shader=gfx_shader(NULL,f.c_str());
  SetShaderValueV(j->shader,GetShaderLocation(j->shader,"uNoz"),j->nozzle,SHADER_UNIFORM_VEC3,2);
  SetShaderValue(j->shader,GetShaderLocation(j->shader,"uNozR"),&j->nozzle_r,SHADER_UNIFORM_FLOAT);
  if(!canopy_ok){ canopy_ok=true; canopy_sh=gfx_shader(NULL,R"(
in vec3 wp; in vec3 wn; in vec3 lp; in vec3 ln; in vec4 vcol; in vec2 uv; out vec4 o; uniform vec4 colDiffuse;
void main(){ vec3 N=normalize(wn),V=normalize(uCam-wp); if(dot(N,V)<0.0)N=-N; vec3 R=reflect(-V,N);
  float fr=0.10+0.90*pow(1.0-max(dot(N,V),0.0),4.0); vec3 env=sky(vec3(R.x,abs(R.y),R.z)); if(R.y<0.0) env*=0.35;
  vec3 tint=pow(colDiffuse.rgb,vec3(2.2)); vec3 c=env*fr*mix(vec3(1),tint*1.6,0.55)+tint*0.10*ambient(N)+SUN_COL*2.5*pow(max(dot(N,normalize(uSun+V)),0.0),220.0);
  o=vec4(fog(c,wp),clamp(colDiffuse.a+fr*0.8,0.0,1.0)); })"); }
}
static Material mat(Shader s,Color c){ static Material m; static bool init=false; if(!init){ m=LoadMaterialDefault(); init=true; } m.shader=s; m.maps[MATERIAL_MAP_DIFFUSE].color=c; return m; }
void jet_draw(const JetModel *j,Matrix xf,const float *d,float burner,bool hide_canopy){
  (void)hide_canopy;
  SetShaderValue(j->shader,GetShaderLocation(j->shader,"uBurn"),&burner,SHADER_UNIFORM_FLOAT); SetShaderValue(j->shader,GetShaderLocation(j->shader,"uRim"),&jet_rim,SHADER_UNIFORM_VEC3);
  Material m=mat(j->shader,WHITE); rlDrawRenderBatchActive(); rlDisableBackfaceCulling(); rlDisableColorBlend();
  if(j->body.vertexCount) DrawMesh(j->body,m,xf);
  for(int i=0;i<j->nparts;i++){ const JetPart&p=j->part[i]; float a=(d?d[p.ch]:0)*p.max_deg*DEG2RAD;
    Matrix t=MatrixMultiply(MatrixMultiply(MatrixTranslate(-p.pivot.x,-p.pivot.y,-p.pivot.z),MatrixRotate(p.axis,a)),MatrixTranslate(p.pivot.x,p.pivot.y,p.pivot.z));
    DrawMesh(p.mesh,m,MatrixMultiply(t,xf)); }
  rlEnableColorBlend(); rlEnableBackfaceCulling();
}
void jet_draw_canopy(const JetModel *j,Matrix xf){ if(!j->canopy.vertexCount) return; rlDrawRenderBatchActive(); rlDisableBackfaceCulling(); rlDisableDepthMask(); DrawMesh(j->canopy,mat(canopy_sh,j->canopy_tint),xf); rlEnableDepthMask(); rlEnableBackfaceCulling(); }
