// game: shared state. everything is plain structs in fixed pools, `G` is the whole game.
#pragma once
#include "jet.h"
#include "world.h"
#include "audio.h"
enum { JET_F15EX, JET_F22, JET_SU57, JET_N };
enum { TEAM_BLUE, TEAM_RED };
enum { MAXP=28, MAXM=96, MAXB=1200, MAXF=96, MAXFX=9000, MAXT=160, TRAIL_N=96 };

struct JetStats {
  const char *name,*nick,*blurb; float thrust,burn,drag; // m/s^2, m/s^2, 1/m
  float pitch,roll,yaw;   // max body rates, rad/s
  float stall;            // m/s
  float tvc;              // how much pitch authority survives at low speed, 0..1
  float hp; int msl,slots,special,multi; // missile counts, special targets per salvo
  float stealth;          // enemy lock time multiplier
};
#define LOCK_ANG 0.30f     // half-angle of the big lock circle
#define LOCK_RANGE 4500.0f
extern const JetStats STATS[JET_N];
extern JetModel models[JET_N], mdl_missile;

struct Input { float pitch,roll,yaw,throttle; bool brake,gun,fire,special,flare; };

struct Plane {
  bool used,alive,player,ace; int type,team; const char *call;
  Vector3 pos,vel; Quaternion rot; Vector3 rate; // rate: pitch up, yaw right, roll right (rad/s)
  float thr,burner,speed,g,aoa,hp,maxhp; Input in;
  float defl[CH_COUNT],bay;
  // weapons
  float gun_cd,gun_heat; bool firing; float slot[4]; int msl,special,station; float sp_cd; int flares; float flare_cd,flare_burst;
  int target; float lock; int mlock[12],nmlock; float mtimer;
  // ai
  int mode; float mode_t,think,skill,fire_cd,jink; Vector3 way;
  float dead_t,smoke_acc; Vector3 dead_spin; int trail[2]; bool was_super; float flash; int last_hit;
};
struct Missile { bool used; int owner,team,target; Vector3 pos,vel; float t,life,turn,topspeed,dmg; int trail; bool special,lost; };
struct Bullet { bool used; int owner,team; Vector3 pos,vel; float t; };
struct Flare { bool used; Vector3 pos,vel; float t; int team; };
struct Msg { char txt[96]; float t; Color c; };

struct Game {
  Plane p[MAXP]; Missile m[MAXM]; Bullet b[MAXB]; Flare f[MAXF];
  int score,kills,wave,combo; float combo_t,time,wave_t,over_t,hitmark,killmark; bool free_flight,over,hard,crashed; float warn; int shots,hits;
  Msg msg[6]; char banner[64],sub[96]; float banner_t; float shake; bool demo;
  Vector3 listen; Vector3 listen_right;
};
extern Game G;
static inline Vector3 V(float x,float y,float z){ return {x,y,z}; }
static inline float clampf(float v,float a,float b){ return v<a?a:v>b?b:v; }
static inline float sat(float v){ return clampf(v,0,1); }
static inline Vector3 fwd(Quaternion q){ return Vector3RotateByQuaternion({0,0,-1},q); }
static inline Vector3 upv(Quaternion q){ return Vector3RotateByQuaternion({0,1,0},q); }
static inline Vector3 rightv(Quaternion q){ return Vector3RotateByQuaternion({1,0,0},q); }
static inline float frand(float a,float b){ return a+(b-a)*(rand()/(float)RAND_MAX); }
static inline Vector3 vrand(float s){ return {frand(-s,s),frand(-s,s),frand(-s,s)}; }
static inline Vector3 body_to_world(const Plane&p,Vector3 v){ return Vector3Add(p.pos,Vector3RotateByQuaternion(v,p.rot)); }
static inline Matrix plane_xf(const Plane&p){ Matrix m=QuaternionToMatrix(p.rot); m.m12=p.pos.x; m.m13=p.pos.y; m.m14=p.pos.z; return m; }

// sim.cpp
void sim_start(int type,bool free_flight,bool hard);
void sim_step(float dt);
void sim_steer(Plane &p,Vector3 dir,float gain);  // fills p.in pitch/roll/yaw to point the nose along dir
Vector3 sim_lead(const Plane &s,const Plane &t,float muzzle); // aim point for guns
void sim_msg(Color c,const char *fmt,...);
void sim_sound(int sfx,Vector3 at,float vol,float pitch,float range);
// fx.cpp
void fx_init(void); void fx_clear(void); void fx_step(float dt); void fx_draw(Camera3D cam);
void fx_puff(Vector3 p,Vector3 v,float life,float s0,float s1,Color c,float emis);
void fx_explosion(Vector3 p,Vector3 v,float size); void fx_spark(Vector3 p,Vector3 v,int n);
int  trail_new(float width,float grow,float life,Color c,float emis); void trail_add(int t,Vector3 p,float strength); void trail_free(int t);
void fx_flames(const Plane &p,Camera3D cam); void fx_flame_at(const JetModel&j,Matrix xf,float burner,Vector3 cam);
void fx_tracers(Camera3D cam);
// hud.cpp
extern int hud_help; // controls panel in flight: -1 auto (first seconds), 0 hidden, 1 shown
void hud_init(void); void hud_draw(Camera3D cam,int w,int h,Vector3 aim,bool mouse_aim,int view);
void hud_menu(int w,int h,int sel,int mode,float t); void hud_pause(int w,int h,int sel); void hud_over(int w,int h);
void hud_text(const char*s,float x,float y,float size,Color c,int align); // align 0 left 1 center 2 right
