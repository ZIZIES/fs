// usage: build/view_NAME out.png [az el dist [tx ty tz]]   no angles -> 6-view contact sheet. extra last arg "d" = deflect surfaces/open bays
#include "jet.h"
#include <cstdlib>
#include <cstring>
#include <cstdio>
int main(int c,char**v){
  SetTraceLogLevel(LOG_WARNING); SetConfigFlags(FLAG_WINDOW_HIDDEN); InitWindow(960,640,"v"); 
  bool defl=c>2&&!strcmp(v[c-1],"d"); if(defl)c--;
  bool sheet=c<5; int w=sheet?960:1400,h=sheet?620:900; gfx_init(w,h);
  JetModel j={}; BUILD_FN(&j); jet_finish(&j); printf("body tris %d, parts %d, canopy tris %d\n",j.body.triangleCount,j.nparts,j.canopy.triangleCount);
  Shader sk=gfx_shader(NULL,"in vec3 wp; out vec4 o; void main(){ vec3 d=normalize(wp-uCam); o=vec4(d.y>0.0?sky(d):mix(sky(vec3(d.x,0.0,d.z)),vec3(0.12,0.15,0.17),smoothstep(0.0,-0.2,d.y)),1.0); }");
  Mesh sm=GenMeshSphere(5000,16,16); Material mt=LoadMaterialDefault(); mt.shader=sk;
  float D=j.length>1?j.length:19; float vs[6][3]={{35,18,D*1.15f},{145,22,D*1.15f},{0,89.5f,D*1.35f},{90,3,D*1.2f},{0,4,D*1.0f},{215,-35,D*1.15f}};
  Image out=GenImageColor(sheet?w*2:w,sheet?h*3:h,BLACK); float d[CH_COUNT]={}; if(defl)for(int i=1;i<CH_COUNT;i++)d[i]=1;
  for(int i=0;i<(sheet?6:1);i++){ float az=vs[i][0],el=vs[i][1],di=vs[i][2]; Vector3 t={0,0,0}; if(!sheet){az=atof(v[2]);el=atof(v[3]);di=atof(v[4]); if(c>7)t={(float)atof(v[5]),(float)atof(v[6]),(float)atof(v[7])};}
    az*=DEG2RAD;el*=DEG2RAD; Camera3D cam={}; cam.target=t; cam.position=Vector3Add(t,{sinf(az)*cosf(el)*di,sinf(el)*di,-cosf(az)*cosf(el)*di}); cam.up=fabsf(el)>1.5f?Vector3{0,0,-1}:Vector3{0,1,0}; cam.fovy=50;
    // lift the scene so fog/ground don't matter
    gfx_begin(cam,1); rlDisableBackfaceCulling(); rlDisableDepthMask(); DrawMesh(sm,mt,MatrixTranslate(cam.position.x,cam.position.y,cam.position.z)); rlEnableDepthMask(); rlEnableBackfaceCulling();
    jet_draw(&j,MatrixIdentity(),d,0.0f,false); jet_draw_canopy(&j,MatrixIdentity()); 
    gfx_end(); Image im=LoadImageFromTexture(gfx_out.texture); ImageFlipVertical(&im); ImageDrawImagePro(&out,im,{0,0,(float)w,(float)h},{(float)(i%2*w),(float)(i/2*h),(float)w,(float)h},{0,0},0,WHITE); UnloadImage(im); }
  ExportImage(out,v[1]); CloseWindow(); }
