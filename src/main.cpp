// main: window, input, camera, frame order
#include "game.h"
#include "mb.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
enum { ST_MENU, ST_PLAY, ST_PAUSE };
static Quaternion camq; static bool mouse_aim=true; static int view=0; static float cam_fov=62,cam_dist=21; static Vector3 cam_side;
static void missile_model(void){ MB m; m.cur={215,218,222,60}; m.cyl({0,0,-1.5f},{0,0,1.5f},0.09f,0.09f,12); m.cyl({0,0,-1.9f},{0,0,-1.5f},0.01f,0.09f,12); m.cur={150,155,160,60}; for(int k=0;k<4;k++){ float a=PI/4+k*PI/2; Vector3 d={cosf(a),sinf(a),0},n={-sinf(a),cosf(a),0}; auto P=[&](float r,float z){ return Vector3{d.x*r,d.y*r,z}; }; m.plate({P(0.08f,1.0f),P(0.34f,1.25f),P(0.34f,1.5f),P(0.08f,1.5f)},0.015f,n); m.plate({P(0.08f,-0.6f),P(0.26f,-0.35f),P(0.26f,-0.2f),P(0.08f,-0.2f)},0.015f,n); } mdl_missile.name="missile"; mdl_missile.body=m.build(); mdl_missile.nozzle_r=0.1f; mdl_missile.nozzle[0]=mdl_missile.nozzle[1]={0,0,50}; jet_finish(&mdl_missile); }
static void stores(const JetModel&j,Matrix xf,int gone){ if(!j.ext_stores)return; for(int i=gone;i<j.nstations;i++) jet_draw(&mdl_missile,MatrixMultiply(MatrixTranslate(j.station[i].x,j.station[i].y,j.station[i].z),xf),NULL,0,false); }
static void scene(Camera3D cam,float t){
  gfx_begin(cam,t); world_draw_sky(cam); world_draw(cam); Plane&me=G.p[0]; bool cockpit=view==1&&me.alive;
  for(int i=0;i<MAXP;i++){ Plane&p=G.p[i]; if(!p.used||(i==0&&cockpit))continue; if(Vector3Distance(p.pos,cam.position)>9000)continue; Matrix x=plane_xf(p); float gl=0.35f+sat((Vector3Distance(p.pos,cam.position)-150)/1200)*1.3f; jet_rim=i==0||!p.alive?V(0,0,0):p.team==TEAM_RED?V(1.5f*gl,0.10f*gl,0.06f*gl):V(0.06f*gl,0.35f*gl,1.3f*gl); jet_draw(&models[p.type],x,p.defl,p.burner,false); jet_rim=V(0,0,0); if(Vector3Distance(p.pos,cam.position)<900){ int gone=0; for(int k=0;k<STATS[p.type].slots;k++)gone+=p.slot[k]>0.8f; stores(models[p.type],x,gone); } }
  for(auto&m:G.m) if(m.used){ Matrix x=QuaternionToMatrix(QuaternionFromVector3ToVector3({0,0,-1},Vector3Normalize(m.vel))); x.m12=m.pos.x;x.m13=m.pos.y;x.m14=m.pos.z; jet_draw(&mdl_missile,x,NULL,0,false); }
  world_draw_clouds(cam); for(int i=0;i<MAXP;i++){ Plane&p=G.p[i]; if(p.used&&p.alive&&!(i==0&&cockpit)&&Vector3Distance(p.pos,cam.position)<2500)jet_draw_canopy(&models[p.type],plane_xf(p)); }
  for(auto&p:G.p) if(p.used&&p.alive)fx_flames(p,cam); fx_draw(cam); gfx_end();
}
static bool quiet=false;
static Vector3 dead_cam; 
static Camera3D camera(float dt){
  Plane&p=G.p[0]; Camera3D c={}; Vector3 F=fwd(camq),U=upv(camq); c.projection=CAMERA_PERSPECTIVE; float k=1-expf(-dt*4);
  if(!p.used||!p.alive){ float gy=world_height(dead_cam.x,dead_cam.z)+45; if(dead_cam.y<gy)dead_cam.y=gy; Vector3 a=p.pos-dead_cam; c.position=dead_cam; c.target=dead_cam+(Vector3Length(a)>1?Vector3Normalize(a):F); c.up={0,1,0}; c.fovy=55; dead_cam.y+=7*dt; return c; }
  cam_fov+=((62+13*p.burner+sat((p.speed-300)/300)*5)-cam_fov)*k; cam_dist+=((20+4.5f*p.burner-(p.in.brake?4:0))-cam_dist)*k*0.6f; cam_side=cam_side+(p.rate-cam_side)*k;
  bool look=G.p[0].target>=0&&(IsKeyDown(KEY_TAB)||IsGamepadButtonDown(0,GAMEPAD_BUTTON_RIGHT_THUMB));
  if(look){ F=Vector3Normalize(G.p[p.target].pos-p.pos); U={0,1,0}; if(fabsf(F.y)>0.97f)U=upv(p.rot); c.position=p.pos-F*24+Vector3Normalize(Vector3CrossProduct(Vector3CrossProduct(F,U),F))*6.5f; }
  else if(view==1){ F=fwd(p.rot); U=upv(p.rot); c.position=body_to_world(p,models[p.type].eye+V(0,0.05f,-1.2f)); }
  else { Vector3 pf=fwd(p.rot); (void)pf; c.position=p.pos-F*cam_dist+U*5.2f+upv(p.rot)*0.8f; }
  float sh=G.shake*0.35f+p.burner*0.012f; c.position=c.position+vrand(sh*(view==1?0.12f:0.6f)); float gh=world_height(c.position.x,c.position.z)+2.5f; if(c.position.y<gh)c.position.y=gh; c.target=c.position+F*100; if(view!=1&&!look)c.target=c.target+U*3; c.up=U; c.fovy=cam_fov; { Vector3 b=V(F.x,0,F.z); b=Vector3Length(b)>0.05f?Vector3Normalize(b):V(0,0,-1); dead_cam=p.pos-b*95+V(0,30,0); } return c;
}
static float dz(float v){ return fabsf(v)<0.14f?0:(v-copysignf(0.14f,v))/0.86f; }
static void input(float dt,bool grab){
  Plane&p=G.p[0]; Input in={}; if(!p.used||!p.alive)return; int g=0; bool pad=IsGamepadAvailable(g); float kp=0,kr=0,ky=0;
  if(IsKeyDown(KEY_S)||IsKeyDown(KEY_DOWN))kp+=1; if(IsKeyDown(KEY_W)||IsKeyDown(KEY_UP))kp-=1; if(IsKeyDown(KEY_D)||IsKeyDown(KEY_RIGHT))kr+=1; if(IsKeyDown(KEY_A)||IsKeyDown(KEY_LEFT))kr-=1; if(IsKeyDown(KEY_E))ky+=1; if(IsKeyDown(KEY_Q))ky-=1;
  bool burn=IsKeyDown(KEY_LEFT_SHIFT),brake=IsKeyDown(KEY_LEFT_CONTROL); bool stick=false;
  if(pad){ float x=dz(GetGamepadAxisMovement(g,GAMEPAD_AXIS_LEFT_X)),y=dz(GetGamepadAxisMovement(g,GAMEPAD_AXIS_LEFT_Y)); if(x||y){ kr+=x*fabsf(x); kp+=y; stick=true; } if(GetGamepadAxisMovement(g,GAMEPAD_AXIS_RIGHT_TRIGGER)>0)burn=true; if(GetGamepadAxisMovement(g,GAMEPAD_AXIS_LEFT_TRIGGER)>0)brake=true; ky+=IsGamepadButtonDown(g,GAMEPAD_BUTTON_RIGHT_TRIGGER_1)-IsGamepadButtonDown(g,GAMEPAD_BUTTON_LEFT_TRIGGER_1); }
  if(mouse_aim&&grab){ Vector2 d=GetMouseDelta(); float s=0.0016f; if(fabsf(d.x)<600&&fabsf(d.y)<600) camq=QuaternionNormalize(QuaternionMultiply(camq,QuaternionMultiply(QuaternionFromAxisAngle({0,1,0},-d.x*s),QuaternionFromAxisAngle({1,0,0},-d.y*s))));
    // slowly roll the view back to the horizon, unless we're pointed straight up/down
    Vector3 F=fwd(camq); if(fabsf(F.y)<0.96f){ Vector3 r=rightv(camq),u=upv(camq); float b=atan2f(r.y,u.y); camq=QuaternionNormalize(QuaternionMultiply(camq,QuaternionFromAxisAngle({0,0,1},-b*(1-expf(-dt*(fabsf(b)>2?0.9f:2.2f)))))); }
    sim_steer(p,fwd(camq),4.2f); in.pitch=p.in.pitch; in.roll=p.in.roll; in.yaw=p.in.yaw; }
  bool manual=kp||kr||stick||!mouse_aim; if(kp||kr||stick||!mouse_aim){ in.pitch=kp; in.roll=kr; in.yaw=0; } if(ky)in.yaw=ky;
  if(manual) camq=QuaternionSlerp(camq,p.rot,1-expf(-dt*(mouse_aim?5:6.5f)));
  in.brake=brake; in.throttle=burn?1:brake?0.35f:0.74f; if(burn&&brake)in.throttle=1;
  in.gun=IsMouseButtonDown(0)||IsKeyDown(KEY_J)||(pad&&IsGamepadButtonDown(g,GAMEPAD_BUTTON_RIGHT_FACE_DOWN)); in.fire=IsMouseButtonPressed(1)||IsKeyPressed(KEY_K)||(pad&&IsGamepadButtonPressed(g,GAMEPAD_BUTTON_RIGHT_FACE_RIGHT)); in.special=IsKeyPressed(KEY_F)||(pad&&IsGamepadButtonPressed(g,GAMEPAD_BUTTON_RIGHT_FACE_UP)); in.flare=IsKeyPressed(KEY_SPACE)||(pad&&IsGamepadButtonPressed(g,GAMEPAD_BUTTON_RIGHT_FACE_LEFT));
  p.in=in;
}
static void tick(float dt){ int n=(int)ceilf(dt/(1/120.0f)); if(n<1)n=1; if(n>8)n=8; for(int i=0;i<n;i++){ sim_step(dt/n); G.p[0].in.fire=G.p[0].in.special=G.p[0].in.flare=false; } }
static void sound(float dt,bool on,bool music){ Plane&p=G.p[0]; AudioState a={}; bool al=on&&p.used&&p.alive; a.in_game=al; a.throttle=p.thr; a.burner=p.burner; a.speed=p.speed; a.g=p.g; a.gun=al&&p.firing; a.lock=al&&p.target>=0?(p.lock>=1?2:p.lock>0?1:0):0; a.missile_warn=al?G.warn:0; a.stall=al&&p.speed<STATS[p.type].stall+8; Vector3 q=p.pos+p.vel*2.6f; a.pull_up=al&&world_height(q.x,q.z)>q.y; a.music=music; a.master=quiet?0:0.8f; audio_update(&a,dt); }
// FS_BOT=guns: guns only, FS_BOT=crash: dive into the ground
static void bot(float dt){ Plane&p=G.p[0]; if(!p.used||!p.alive)return; const char*bm=getenv("FS_BOT"); bool guns=bm&&!strcmp(bm,"guns"); if(bm&&!strcmp(bm,"crash")){ sim_steer(p,Vector3Normalize(V(0.05f,-1,-0.4f)),4); p.in.throttle=1; return; } Vector3 w=fwd(p.rot); if(p.target>=0){ Plane&t=G.p[p.target]; w=Vector3Normalize(sim_lead(p,t,1150)-p.pos); if(!guns&&p.lock>=1&&rand()%60==0)p.in.fire=true; if(!guns&&p.nmlock>=3&&p.mtimer>=3)p.in.special=true; p.in.gun=Vector3Distance(t.pos,p.pos)<1400&&Vector3Angle(w,fwd(p.rot))<0.06f; } if(p.pos.y-world_height(p.pos.x,p.pos.z)<350||world_height(p.pos.x+p.vel.x*4,p.pos.z+p.vel.z*4)>p.pos.y-250) w=Vector3Normalize(V(p.vel.x,p.speed*0.8f,p.vel.z)); if(G.warn>0.6f&&p.flare_cd<=0)p.in.flare=true;
  Quaternion q=QuaternionMultiply(QuaternionFromVector3ToVector3(fwd(camq),w),camq); camq=QuaternionNormalize(QuaternionSlerp(camq,q,1-expf(-dt*6))); p.in.throttle=1; if(guns&&p.target>=0){ float d=Vector3Distance(G.p[p.target].pos,p.pos); p.in.throttle=d>1500?1:0.6f; p.in.brake=d<900&&p.speed>G.p[p.target].speed+25; } }
static void start(int sel,int mode){ sim_start(sel,mode==2,mode==1); camq=G.p[0].rot; cam_dist=40; }
int main(int argc,char**argv){
  setvbuf(stdout,NULL,_IOLBF,0); bool demo=argc>=3&&!strcmp(argv[1],"--demo"),menu_shot=argc>=3&&!strcmp(argv[1],"--menu"); bool photo=argc>=3&&!strcmp(argv[1],"--photo"); bool smoke=argc>=3&&!strcmp(argv[1],"--smoke"); int sel=JET_F15EX,mode=0;
  SetTraceLogLevel(LOG_WARNING); SetConfigFlags(demo||menu_shot||smoke||photo?FLAG_WINDOW_HIDDEN:(FLAG_WINDOW_RESIZABLE|FLAG_VSYNC_HINT)); InitWindow(1600,900,"fs"); SetExitKey(0); srand(demo?7:time(NULL));
  int W=smoke?2560:demo||menu_shot||photo?1920:GetRenderWidth(),H=smoke?1440:demo||menu_shot||photo?1080:GetRenderHeight(); gfx_init(W,H); hud_init(); BeginDrawing(); ClearBackground({6,9,16,255}); EndDrawing();
  jet_build_f15ex(&models[0]); jet_build_f22(&models[1]); jet_build_su57(&models[2]); for(auto&m:models)jet_finish(&m); missile_model(); world_init(); fx_init();
  if(photo){ // ./fs --photo out.png jet az el dist bank burner x y z   (camera orbits the jet, no hud)
    auto A=[&](int i,float d){ return argc>i?(float)atof(argv[i]):d; }; const JetModel&j=models[(int)A(3,0)%JET_N]; float az=A(4,35)*DEG2RAD,el=A(5,12)*DEG2RAD,di=A(6,22),bu=A(8,0.8f); Vector3 at=V(A(9,-1500),A(10,1100),A(11,1500));
    Camera3D c={}; c.position=at+V(sinf(az)*cosf(el)*di,sinf(el)*di,-cosf(az)*cosf(el)*di); c.target=at; c.up={0,1,0}; c.fovy=45; Matrix x=MatrixMultiply(QuaternionToMatrix(QuaternionMultiply(QuaternionFromAxisAngle({0,0,-1},A(7,20)*DEG2RAD),QuaternionFromAxisAngle({1,0,0},0.08f))),MatrixTranslate(at.x,at.y,at.z)); float d[CH_COUNT]={}; d[CH_STAB_L]=d[CH_STAB_R]=0.25f;
    for(int i=0;i<2;i++){ gfx_begin(c,3); world_draw_sky(c); world_draw(c); jet_draw(&j,x,d,bu,false); stores(j,x,0); world_draw_clouds(c); jet_draw_canopy(&j,x); fx_flame_at(j,x,bu,c.position); gfx_end(); } gfx_save(argv[2]); CloseWindow(); return 0; }
  if(demo){ // headless: ai flies the player, saves a frame every `gap` seconds. ./fs --demo outdir [jet] [seconds] [gap] [view]
    G.demo=true; sel=argc>3?atoi(argv[3]):0; float len=argc>4?atof(argv[4]):40,gap=argc>5?atof(argv[5]):4; view=argc>6?atoi(argv[6]):0; start(sel,0); float dt=1/60.0f; int n=0; double wt=0; int fr=0; float mina=1e9;
    for(float t=0;t<len;t+=dt){ G.demo=true; camq=QuaternionSlerp(camq,G.p[0].rot,1-expf(-dt*4)); tick(dt); G.listen=G.p[0].pos; if(G.p[0].alive)mina=fminf(mina,G.p[0].pos.y-world_height(G.p[0].pos.x,G.p[0].pos.z)); if(t>=n*gap){ double a=GetTime(); Camera3D c=camera(dt); gfx_radial=0; scene(c,G.time); BeginTextureMode(gfx_out); hud_draw(c,W,H,fwd(camq),true,view); EndTextureMode(); gfx_save(TextFormat("%s/demo_%02d.png",argv[2],n)); wt+=GetTime()-a; fr++; Plane&p=G.p[0]; printf("t=%.0f wave %d kills %d hp %.0f spd %.0f alt %.0f g %.1f tgt %d lock %.1f\n",t,G.wave,G.kills,p.hp,p.speed,p.pos.y,p.g,p.target,p.lock); n++; } else camera(dt); }
    printf("done: kills %d score %d shots %d hits %d min agl %.0f over %d\n",G.kills,G.score,G.shots,G.hits,mina,G.over); CloseWindow(); return 0; }
  quiet=smoke; if(!menu_shot)audio_init(); int st=ST_MENU,psel=0; bool music=true; double t0=GetTime(); if(menu_shot)sel=argc>3?atoi(argv[3]):0; if(!menu_shot&&!smoke)SetWindowState(FLAG_BORDERLESS_WINDOWED_MODE);
  // --smoke outdir [jet] [seconds]: hidden window, real player code path with a bot on the mouse, silent audio
  double sm_len=argc>4?atof(argv[4]):30,sm_worst=0,sm_sum=0; int sm_n=0,sm_shot=0; if(smoke){ sel=argc>3?atoi(argv[3]):0; start(sel,0); st=ST_PLAY; }
  while(!WindowShouldClose()){
    float dt=fminf(GetFrameTime(),0.05f),t=GetTime()-t0; bool quit=false; if(smoke&&GetTime()-t0>sm_len)break; if(smoke){ if(sm_n>20){sm_sum+=GetFrameTime(); sm_worst=fmax(sm_worst,GetFrameTime());} sm_n++; if(sm_n==90)gfx_resize(W=1920,H=1080); } if(!menu_shot&&!smoke)gfx_resize(W=GetRenderWidth(),H=GetRenderHeight());
    if(IsKeyPressed(KEY_F11))ToggleBorderlessWindowed(); if(IsKeyPressed(KEY_M))music=!music; if(IsKeyPressed(KEY_T))mouse_aim=!mouse_aim; if(IsKeyPressed(KEY_H))hud_help=hud_help==1?0:1; bool pd=IsGamepadAvailable(0); auto gp=[&](int b){ return pd&&IsGamepadButtonPressed(0,b); };
    bool up=IsKeyPressed(KEY_W)||IsKeyPressed(KEY_UP)||gp(GAMEPAD_BUTTON_LEFT_FACE_UP),dn=IsKeyPressed(KEY_S)||IsKeyPressed(KEY_DOWN)||gp(GAMEPAD_BUTTON_LEFT_FACE_DOWN),lf=IsKeyPressed(KEY_A)||IsKeyPressed(KEY_LEFT)||gp(GAMEPAD_BUTTON_LEFT_FACE_LEFT),rt=IsKeyPressed(KEY_D)||IsKeyPressed(KEY_RIGHT)||gp(GAMEPAD_BUTTON_LEFT_FACE_RIGHT),ok=IsKeyPressed(KEY_ENTER)||gp(GAMEPAD_BUTTON_RIGHT_FACE_DOWN),esc=IsKeyPressed(KEY_ESCAPE)||gp(GAMEPAD_BUTTON_MIDDLE_RIGHT);
    if(st==ST_MENU){
      if(lf||rt){ sel=(sel+(rt?1:JET_N-1))%JET_N; audio_play(SFX_UI_MOVE,0.5f,0,1); } if(up||dn){ mode=(mode+(dn?1:2))%3; audio_play(SFX_UI_MOVE,0.5f,0,1.2f); }
      Vector3 at=world_base+V(0,420,0); float a=0.7f+t*0.22f,di=27; if(menu_shot)a=0.8f; Camera3D c={}; c.position=at+V(sinf(a)*di,4.5f+2*sinf(t*0.3f),-cosf(a)*di); Vector3 F=Vector3Normalize(at-c.position),R=Vector3Normalize(Vector3CrossProduct(F,{0,1,0})); c.target=at-R*5.0f; c.position=c.position-R*5.0f; c.up={0,1,0}; c.fovy=50; const JetModel&j=models[sel]; Matrix x=MatrixMultiply(MatrixRotateXYZ({0.05f+0.02f*sinf(t),0,0.10f*sinf(t*0.7f)}),MatrixTranslate(at.x,at.y+0.25f*sinf(t*1.1f),at.z)); float d[CH_COUNT]={}; for(int i=1;i<CH_COUNT;i++)d[i]=i==CH_BAY||i==CH_BRAKE?0:0.5f*sinf(t*1.3f+i);
      gfx_radial=gfx_damage=0; gfx_begin(c,t); world_draw_sky(c); world_draw(c); jet_draw(&j,x,d,0.8f,false); stores(j,x,0); world_draw_clouds(c); jet_draw_canopy(&j,x); fx_flame_at(j,x,0.8f,c.position); gfx_end(); BeginTextureMode(gfx_out); hud_menu(W,H,sel,mode,t); EndTextureMode(); sound(dt,false,music);
      if(menu_shot&&t>0.1f){ gfx_save(argv[2]); break; } if(ok){ audio_play(SFX_UI_SELECT,0.7f,0,1); start(sel,mode); st=ST_PLAY; DisableCursor(); } if(esc)quit=true;
    } else {
      if(st==ST_PLAY){ if(IsKeyPressed(KEY_V)||gp(GAMEPAD_BUTTON_LEFT_THUMB))view^=1; if(!smoke&&!IsWindowFocused())esc=true;
        if(G.over&&G.over_t>1.2f){ if(ok||(smoke&&G.over_t>3)){ if(smoke)puts("restarted"); start(sel,mode); } else if(IsKeyPressed(KEY_ESCAPE)){ st=ST_MENU; EnableCursor(); esc=false; } } if(esc&&st==ST_PLAY&&!G.over){ st=ST_PAUSE; psel=0; EnableCursor(); } input(dt,true); if(smoke)bot(dt); tick(dt); }
      else { if(up)psel=(psel+3)%4; if(dn)psel=(psel+1)%4; if(ok||esc){ if(esc)psel=0; if(psel==0){ st=ST_PLAY; DisableCursor(); } if(psel==1){ start(sel,mode); st=ST_PLAY; DisableCursor(); } if(psel==2)st=ST_MENU; if(psel==3)quit=true; } }
      Camera3D c=camera(st==ST_PLAY?dt:0); G.listen=c.position; G.listen_right=Vector3Normalize(Vector3CrossProduct(c.target-c.position,c.up)); Plane&p=G.p[0]; gfx_radial=p.used&&p.alive?sat((p.speed-330)/300)*0.45f+p.burner*0.15f:0; gfx_damage=p.used&&p.alive?sat(p.flash*0.6f+(p.hp<p.maxhp*0.3f?0.35f+0.15f*sinf(G.time*6):0)):0;
      scene(c,G.time); BeginTextureMode(gfx_out); if(st!=ST_MENU){ hud_draw(c,W,H,fwd(camq),mouse_aim,view); if(G.over)hud_over(W,H); if(st==ST_PAUSE)hud_pause(W,H,psel); } EndTextureMode(); sound(dt,st==ST_PLAY,music);
      if(smoke&&t>sm_shot*2.0f){ gfx_save(TextFormat("%s/smoke%d_%02d.png",argv[2],sel,sm_shot++)); printf("t=%.0f hp %.0f spd %.0f agl %.0f kills %d wave %d warn %.1f lock %.1f over %d\n",G.time,p.hp,p.speed,p.pos.y-world_height(p.pos.x,p.pos.z),G.kills,G.wave,G.warn,p.lock,G.over); }
    }
    BeginDrawing(); ClearBackground(BLACK); DrawTexturePro(gfx_out.texture,{0,0,(float)W,-(float)H},{0,0,(float)GetScreenWidth(),(float)GetScreenHeight()},{0,0},0,WHITE); EndDrawing(); if(quit)break;
  }
  if(!menu_shot)audio_close(); if(smoke)printf("smoke: %d frames avg %.2fms worst %.1fms kills %d shots %d hits %d\n",sm_n,sm_sum/(sm_n-21)*1000,sm_worst*1000,G.kills,G.shots,G.hits); CloseWindow(); return 0;
}
