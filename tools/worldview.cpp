// usage: build/view_world out.png x y z yaw_deg pitch_deg [time]   yaw 0 looks along -Z, 90 looks +X
#include "world.h"
#include <cstdlib>
#include <cstdio>
int main(int c,char**v){ if(c<7){puts("args");return 1;}
  SetTraceLogLevel(LOG_WARNING); SetConfigFlags(FLAG_WINDOW_HIDDEN); InitWindow(640,360,"v"); gfx_init(1600,900); double t0=GetTime(); world_init(); printf("init %.2fs ground here %.1f base %.0f %.0f %.0f\n",GetTime()-t0,world_height(atof(v[2]),atof(v[4])),world_base.x,world_base.y,world_base.z);
  float ya=atof(v[5])*DEG2RAD,pi=atof(v[6])*DEG2RAD; Camera3D cam={}; cam.position={(float)atof(v[2]),(float)atof(v[3]),(float)atof(v[4])}; cam.target=Vector3Add(cam.position,{sinf(ya)*cosf(pi),sinf(pi),-cosf(ya)*cosf(pi)}); cam.up={0,1,0}; cam.fovy=60; float tm=c>7?atof(v[7]):10;
  double a=0; for(int i=0;i<30;i++){ if(i==10){rlDrawRenderBatchActive();a=GetTime();} gfx_begin(cam,tm); world_draw_sky(cam); world_draw(cam); world_draw_clouds(cam); gfx_end(); Image im; if(i==9||i==29){im=LoadImageFromTexture(gfx_out.texture);UnloadImage(im);} if(i==9)a=GetTime(); }
  printf("frame %.2f ms (20 frame avg, 1600x900)\n",(GetTime()-a)/20*1000); gfx_save(v[1]); CloseWindow(); }
