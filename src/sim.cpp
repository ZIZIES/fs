// sim: flight model, ai, guns, missiles, damage, waves
#include "game.h"
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
Game G; JetModel models[JET_N], mdl_missile;
const JetStats STATS[JET_N]={
  //                                                                     thrust burn drag      pitch roll yaw stall tvc hp msl slots sp multi stealth
  {"F-15EX","EAGLE II","missile truck. fastest, tankiest, turns like a bus",  27,34,0.000150f, 0.74f,3.5f,0.26f,72,0.15f,150,120,4,40,8,1.0f},
  {"F-22A","RAPTOR","stealthy. enemies take forever to lock you",             27,30,0.000165f, 0.88f,4.1f,0.30f,60,0.65f,110,90,2,24,6,2.4f},
  {"SU-57","FELON","supermaneuverable. brake + pull and it just swaps ends",  26,30,0.000165f, 0.95f,3.9f,0.36f,52,1.00f,120,84,2,20,4,1.5f},
};
static const char *CALLS_R[]={"BANDIT","VIPER","GHOUL","WOLF","JACKAL","COBRA","REAPER","HAVOC"};
static const char *ACES[]={"MR. X","BARON","PHANTOM","YELLOW 13","KNOCKOUT"};

void sim_msg(Color c,const char *fmt,...){ for(int i=5;i>0;i--)G.msg[i]=G.msg[i-1]; va_list a; va_start(a,fmt); vsnprintf(G.msg[0].txt,96,fmt,a); va_end(a); G.msg[0].t=4.5f; G.msg[0].c=c; }
static void banner(const char*a,const char*b){ snprintf(G.banner,64,"%s",a); snprintf(G.sub,96,"%s",b); G.banner_t=4; }
void sim_sound(int s,Vector3 at,float vol,float pitch,float range){ Vector3 d=at-G.listen; float l=Vector3Length(d); float v=vol/(1+(l/range)*(l/range)*4); if(v<0.02f)return; audio_play(s,v,clampf(Vector3DotProduct(d,G.listen_right)/(l+20),-1,1)*0.8f,pitch); }

static Plane *spawn(int type,int team,Vector3 pos,Vector3 dir){
  for(int i=0;i<MAXP;i++) if(!G.p[i].used){ Plane&p=G.p[i]; p={}; p.used=p.alive=true; p.type=type; p.team=team; p.pos=pos; p.speed=260; p.vel=dir*260; p.rot=QuaternionFromVector3ToVector3({0,0,-1},dir);
    if(fabsf(dir.x)<0.01f&&dir.z>0.9f) p.rot=QuaternionFromAxisAngle({0,1,0},PI);
    p.hp=p.maxhp=STATS[type].hp; p.thr=0.7f; p.msl=STATS[type].msl; p.special=STATS[type].special; p.flares=24; p.target=-1; p.last_hit=-1; p.fire_cd=frand(4,9); p.skill=0.7f; p.think=frand(0,0.3f);
    for(int k=0;k<2;k++) p.trail[k]=trail_new(0.12f,0.5f,1.6f,{235,240,255,255},0.0f); return &p; }
  return NULL;
}
static void next_wave(){
  G.wave++; G.wave_t=0; bool ace=G.wave%3==0; int n=ace?2+G.wave/2:2+G.wave; if(n>12)n=12;
  float a=frand(0,2*PI); Vector3 c=G.p[0].pos; c.x*=0.6f; c.z*=0.6f; c=c+V(cosf(a)*6500,0,sinf(a)*6500); c.y=fmaxf(world_height(c.x,c.z)+900,frand(1600,3000));
  Vector3 d=Vector3Normalize(V(G.p[0].pos.x-c.x,0,G.p[0].pos.z-c.z)); Vector3 s={-d.z,0,d.x};
  for(int i=0;i<n;i++){ Vector3 o=c+s*((i-(n-1)*0.5f)*180.0f)-d*(fabsf(i-(n-1)*0.5f)*140.0f)+V(0,frand(-80,80),0); o.y=fmaxf(o.y,world_height(o.x,o.z)+400);
    int ty=(G.p[0].type==JET_SU57)?(rand()%3?JET_F22:JET_F15EX):(rand()%4?JET_SU57:(G.p[0].type==JET_F22?JET_F15EX:JET_F22));
    Plane*p=spawn(ty,TEAM_RED,o,d); if(!p)break; p->call=CALLS_R[rand()%8]; p->skill=clampf(0.50f+G.wave*0.035f+(G.hard?0.18f:0)+frand(-0.06f,0.06f),0.4f,0.98f); p->maxhp=p->hp=G.hard?90:65;
    if(ace&&i==0){ p->ace=true; p->call=ACES[(G.wave/3-1)%5]; p->skill=G.hard?1.08f:0.95f; p->hp=p->maxhp=260; } }
  char b[32]; snprintf(b,32,ace?"ACE INBOUND":"WAVE %d",G.wave); banner(b,TextFormat("%d bandits, weapons free",n)); audio_play(SFX_WAVE,0.8f,0,1);
  Plane&p=G.p[0]; if(G.wave>1){ p.hp=fminf(p.maxhp,p.hp+p.maxhp*0.35f); p.flares=24; sim_msg({130,255,170,255},"AWACS: patched up and topped off, heads on a swivel"); }
}
void sim_start(int type,bool ff,bool hard){
  bool demo=G.demo; G={}; G.demo=demo; G.free_flight=ff; G.hard=hard; fx_clear();
  Vector3 s=world_base+V(0,1300,3500); s.y=fmaxf(s.y,world_height(s.x,s.z)+700);
  Plane*p=spawn(type,TEAM_BLUE,s,{0,0,-1}); p->player=true; p->call="YOU";
  if(!ff){ const char*n[2]={"PIXY","CHOPPER"}; for(int i=0;i<2;i++){ Plane*w=spawn(i?JET_F22:JET_F15EX,TEAM_BLUE,s+V(i?90:-90,20,80),{0,0,-1}); w->call=n[i]; w->skill=0.62f; w->hp=w->maxhp=220; } }
  else banner("FREE FLIGHT","no bandits. go bully some mountains");
}
// ---------------------------------------------------------------- flight
static void fly(Plane&p,float dt){
  const JetStats&s=STATS[p.type]; Input&in=p.in; float sp=p.speed;
  bool highg=in.brake&&fabsf(in.pitch)>0.6f;
  p.thr+=clampf(in.throttle-p.thr,-1.6f*dt,1.1f*dt); float bt=sat((p.thr-0.8f)/0.2f); p.burner+=(bt-p.burner)*fminf(1,dt*5);
  // control authority: weak when slow (unless you have thrust vectoring), stiff when very fast
  float q=sat((sp-35)/120); float auth=Lerp(q,1.0f,s.tvc*0.9f)*(1-0.42f*sat((sp-330)/330)); float pr=s.pitch*auth*(highg?1.35f+0.55f*s.tvc:1); if(in.pitch<0)pr*=0.55f;
  if(!p.player) pr*=0.62f+0.33f*p.skill;
  Vector3 want={in.pitch*pr,in.yaw*s.yaw*(0.4f+0.6f*auth)*(highg?1.8f:1),in.roll*s.roll*(0.35f+0.65f*q)};
  p.rate.x+=(want.x-p.rate.x)*(1-expf(-dt*6.5f)); p.rate.y+=(want.y-p.rate.y)*(1-expf(-dt*4)); p.rate.z+=(want.z-p.rate.z)*(1-expf(-dt*9));
  Quaternion dq=QuaternionMultiply(QuaternionFromAxisAngle({0,0,-1},p.rate.z*dt),QuaternionMultiply(QuaternionFromAxisAngle({1,0,0},p.rate.x*dt),QuaternionFromAxisAngle({0,-1,0},p.rate.y*dt)));
  p.rot=QuaternionNormalize(QuaternionMultiply(p.rot,dq));
  Vector3 f=fwd(p.rot),u=upv(p.rot);
  // stall: nose drops toward the ground
  float st=sat((s.stall-sp)/30)*(1-0.6f*s.tvc*p.burner); if(st>0&&!highg){ Vector3 ax=Vector3CrossProduct(f,{0,-1,0}); float l=Vector3Length(ax); if(l>0.02f) p.rot=QuaternionNormalize(QuaternionMultiply(QuaternionFromAxisAngle(ax*(1/l),st*0.9f*dt),p.rot)); }
  // speed along the flight path
  Vector3 vd=sp>1?p.vel*(1/sp):f; float ca=clampf(Vector3DotProduct(vd,f),-1,1); p.aoa=acosf(ca);
  float acc=s.thrust*p.thr*p.thr*ca+s.burn*p.burner*ca-s.drag*sp*sp-2.0f-9.8f*1.25f*vd.y;
  acc-=(fabsf(p.rate.x)*9.0f+p.aoa*p.aoa*46)*(sp/250); if(in.brake) acc-=22+sp*0.09f;
  sp=fmaxf(sp+acc*dt,12);
  // the velocity vector chases the nose. grip is what makes it feel arcade
  float grip=(highg?1.3f+1.0f*(1-s.tvc):4.2f)*(0.25f+0.75f*q); Vector3 nd=Vector3Normalize(Vector3Lerp(vd,f,1-expf(-dt*grip)));
  Vector3 nv=nd*sp; nv.y-=9.8f*(1-q)*2.2f*dt; Vector3 a=(nv-p.vel)*(1/dt); float g=(Vector3DotProduct(a,u)/9.81f)*0.55f+u.y; p.g+=(g-p.g)*fminf(1,dt*6);
  p.vel=nv; p.speed=Vector3Length(nv); p.pos=p.pos+p.vel*dt;
  // control surfaces for the model
  float t[CH_COUNT]={}; float mix=0.35f; t[CH_STAB_L]=clampf(in.pitch-in.roll*mix,-1,1); t[CH_STAB_R]=clampf(in.pitch+in.roll*mix,-1,1); t[CH_AIL_L]=-in.roll; t[CH_AIL_R]=in.roll; t[CH_RUD]=in.yaw; t[CH_BRAKE]=in.brake; t[CH_TVC]=in.pitch*(0.4f+0.6f*(1-q)+0.4f*highg); t[CH_LEVCON]=-fabsf(in.pitch)*0.8f; t[CH_BAY]=p.bay>0; t[CH_TVC]=clampf(t[CH_TVC],-1,1);
  for(int i=1;i<CH_COUNT;i++) p.defl[i]+=(t[i]-p.defl[i])*fminf(1,dt*(i==CH_BAY?14:11)); p.bay-=dt;
  // cosmetics: vortices, transonic pop
  float vs=sat((fabsf(p.g)-3.2f)/3)+sat((p.aoa-0.2f)*3); for(int i=0;i<2;i++) trail_add(p.trail[i],body_to_world(p,models[p.type].tip[i]),sat(vs)*0.55f);
  if(p.g>5.0f&&Vector3Distance(p.pos,gfx_cam)<900&&frand(0,1)<dt*120){ float x=frand(-3.5f,3.5f); fx_puff(body_to_world(p,V(x,0.6f,frand(-1,3))),p.vel*0.86f,0.16f,1.6f,3.2f,{235,240,250,(unsigned char)(70*sat((p.g-5)/3))},0); }
  bool sup=p.speed>343; if(sup&&!p.was_super){ for(int i=0;i<46;i++){ float an=i*2*PI/46; Vector3 o=body_to_world(p,V(cosf(an)*5,sinf(an)*5,1)); fx_puff(o,p.vel*0.93f+Vector3RotateByQuaternion(V(cosf(an)*26,sinf(an)*26,0),p.rot),0.42f,2.2f,7,{240,244,255,110},0);} sim_sound(SFX_BOOM,p.pos,p.player?0.8f:0.5f,1,900); if(p.player)G.shake+=0.5f; } if(p.speed<325||sup)p.was_super=sup;
}
void sim_steer(Plane&p,Vector3 dir,float gain){
  Vector3 l=Vector3RotateByQuaternion(dir,QuaternionInvert(p.rot)); float ang=acosf(clampf(-l.z,-1,1)); float re=atan2f(l.x,l.y); Vector3 r=rightv(p.rot),u=upv(p.rot);
  float lev=u.y>0?r.y:(r.y>=0?1:-1)*1.0f; if(fabsf(fwd(p.rot).y)>0.92f) lev=0; float ag=sat((ang-0.045f)/0.16f); ag=ag*ag*(3-2*ag);
  float push=0; if(fabsf(re)>2.3f&&ang<0.35f){ re=re>0?re-PI:re+PI; push=1; } // slightly below: just push, don't roll inverted
  p.in.roll=clampf(Lerp(lev*1.3f,re*1.25f,ag)*1.0f,-1,1); float pa=push>0?atan2f(l.y,-l.z):ang*fmaxf(cosf(re),-0.2f); if(ang<0.25f)pa=atan2f(l.y,-l.z);
  p.in.pitch=clampf(pa*gain,-0.8f,1); p.in.yaw=clampf(atan2f(l.x,fmaxf(-l.z,0.1f))*4,-1,1)*(1-0.6f*ag);
}
Vector3 sim_lead(const Plane&s,const Plane&t,float mz){ Vector3 d=t.pos-s.pos,rv=t.vel-s.vel; float tt=Vector3Length(d)/mz; for(int i=0;i<3;i++) tt=Vector3Length(d+rv*tt)/mz; return t.pos+rv*tt; }
// ---------------------------------------------------------------- damage
static void kill(Plane&p,int by){
  p.alive=false; p.dead_t=(p.player||rand()%3)?0.01f:frand(1.4f,3.2f); p.dead_spin=V(frand(-1,1),frand(-0.5f,0.5f),frand(-5,5)); p.firing=false;
  if(p.player){ G.over=true; G.crashed=by==-2; G.over_t=0; sim_msg({255,90,70,255},by==-2?"you hit the ground. skill issue":"you got SMOKED"); return; }
  if(by==0){ G.kills++; G.combo=G.combo_t>0?G.combo+1:1; G.combo_t=9; int pts=(p.ace?2500:500)*G.combo; G.score+=pts; G.killmark=1; audio_play(SFX_KILL,0.8f,0,1+0.06f*fminf(G.combo,8)); const char*q[]={"splash one","good kill, good kill","he's toast","another one down","bandit down"}; sim_msg({130,255,170,255},"%s: %s  +%d",p.ace?"ACE DOWN":"AWACS",q[rand()%5],pts); }
  else if(p.team==TEAM_RED) sim_msg({150,200,255,255},"%s got one",by>0?G.p[by].call:"terrain"); else sim_msg({255,150,90,255},"%s is hit, punching out!",p.call);
}
static void hurt(Plane&p,float d,int by){ if(!p.alive)return; if(p.player&&G.demo)d*=0.2f; if(p.player&&!G.hard)d*=0.7f; p.hp-=d; p.flash=1; p.last_hit=by; if(p.player){ G.shake+=fminf(d*0.03f,1.2f); audio_play(SFX_HURT,sat(0.3f+d*0.02f),0,1);} if(p.hp<=0)kill(p,by); }
// ---------------------------------------------------------------- weapons
static void fire_gun(Plane&p,float dt){
  p.firing=p.in.gun&&p.gun_heat<1; p.gun_heat=clampf(p.gun_heat+(p.firing?dt*0.16f:-dt*0.35f),0,1.02f); p.gun_cd-=dt; if(!p.firing){ p.gun_cd=fmaxf(p.gun_cd,0); return; }
  while(p.gun_cd<=0){ p.gun_cd+=0.018f; for(int i=0;i<MAXB;i++) if(!G.b[i].used){ Bullet&b=G.b[i]; b.used=true; b.owner=&p-G.p; b.team=p.team; b.t=0; b.pos=body_to_world(p,models[p.type].gun); Vector3 d=fwd(p.rot);
      if(p.target>=0){ Vector3 L=Vector3Normalize(sim_lead(p,G.p[p.target],1150)-b.pos); float c=Vector3DotProduct(L,d); if(p.player&&c>cosf(0.045f)) d=Vector3Normalize(Vector3Lerp(d,L,0.75f)); } // light aim assist
      float sp=p.player?0.0022f:0.012f-0.006f*p.skill; d=Vector3Normalize(d+vrand(sp)); b.vel=p.vel+d*1150; b.pos=b.pos+d*frand(0,20); if(p.player)G.shots++; break; }
    fx_puff(body_to_world(p,models[p.type].gun),p.vel+vrand(6),0.05f,0.9f,1.6f,{255,190,110,255},9);
  }
  if(p.player)G.shake=fmaxf(G.shake,0.13f); else if(frand(0,1)<dt*8) sim_sound(SFX_ENEMY_GUN,p.pos,0.5f,frand(0.9f,1.1f),350);
}
static void launch(Plane&p,int tgt,bool special){
  for(int i=0;i<MAXM;i++) if(!G.m[i].used){ Missile&m=G.m[i]; m={}; m.used=true; m.owner=&p-G.p; m.team=p.team; m.target=tgt; m.special=special; const JetModel&j=models[p.type]; m.pos=body_to_world(p,j.nstations?j.station[p.station++%j.nstations]:V(0,-1,0)); m.vel=p.vel+upv(p.rot)*-14; m.life=special?11:8;
    m.turn=p.player?(special?1.05f:1.25f):(0.42f+0.22f*p.skill+(G.hard?0.1f:0)); if(p.team==TEAM_BLUE&&!p.player)m.turn=0.7f; m.topspeed=p.player?1050:760; m.dmg=special?75:85; if(!p.player)m.dmg=p.team==TEAM_RED?38:60; m.trail=trail_new(0.45f,1.5f,special?5.5f:4.5f,{238,236,232,255},0); p.bay=0.9f; sim_sound(SFX_LAUNCH,p.pos,p.player?0.9f:0.6f,special?0.85f:1,500); if(p.player)G.shake+=0.15f; return; }
}
static bool in_cone(const Plane&s,const Plane&t,float range,float ang){ Vector3 d=t.pos-s.pos; float l=Vector3Length(d); return l<range&&Vector3DotProduct(d,fwd(s.rot))>cosf(ang)*l; }
static void weapons(Plane&p,float dt){
  fire_gun(p,dt); for(int k=0;k<4;k++) p.slot[k]=fmaxf(0,p.slot[k]-dt); p.sp_cd=fmaxf(0,p.sp_cd-dt); p.flare_cd-=dt;
  Plane*t=p.target>=0?&G.p[p.target]:NULL; float need=p.player?0.55f:(1.6f-0.8f*p.skill)*(t?STATS[t->type].stealth:1);
  if(t&&t->alive&&in_cone(p,*t,p.player?LOCK_RANGE:3000,p.player?LOCK_ANG:0.35f)) p.lock=fminf(p.lock+dt/need,1); else p.lock=fmaxf(0,p.lock-dt*3);
  if(p.in.fire&&p.msl>0){ int k=-1,ns=p.player?STATS[p.type].slots:2; for(int i=ns-1;i>=0;i--)if(p.slot[i]<=0)k=i; if(k>=0){ p.slot[k]=p.player?2.6f:6; p.msl--; launch(p,p.lock>=1?p.target:-1,false); if(p.player&&p.lock>=1)sim_msg({255,255,255,255},"FOX TWO"); } }
  if(p.player){ // multi lock for the special: up to N closest bandits in a wide cone
    p.nmlock=0; int mx=STATS[p.type].multi; if(p.special>0&&p.sp_cd<=0) for(int n=0;n<mx;n++){ float best=1e9; int bi=-1; for(int i=0;i<MAXP;i++){ Plane&e=G.p[i]; if(!e.used||!e.alive||e.team==p.team||!in_cone(p,e,8500,0.62f))continue; bool dup=false; for(int k=0;k<p.nmlock;k++)dup|=p.mlock[k]==i; if(dup)continue; float d=Vector3Distance(e.pos,p.pos); if(d<best){best=d;bi=i;} } if(bi<0)break; p.mlock[p.nmlock++]=bi; }
    p.mtimer=p.nmlock?fminf(p.mtimer+dt*5,(float)p.nmlock):0;
    if(p.in.special&&p.special>0&&p.sp_cd<=0){ int n=(int)p.mtimer; if(n>0){ int c=0; for(int k=0;c<mx&&p.special>0;k++){ if(k>=n&&k>=mx)break; if(k>=n)break; launch(p,p.mlock[k],true); p.special--; c++; } p.sp_cd=7; p.mtimer=0; sim_msg({255,255,255,255},"FOX THREE x%d",c); } else sim_msg({255,200,90,255},"no targets in the cone"); }
  }
  if(p.in.flare&&p.flare_cd<=0&&p.flares>0){ p.flare_cd=1.0f; p.flares-=3; p.flare_burst=0.45f; if(p.player)audio_play(SFX_FLARE,0.6f,0,1); }
  if(p.flare_burst>0){ float o=p.flare_burst; p.flare_burst-=dt; if((int)(o*20)!=(int)(p.flare_burst*20)) for(int s=-1;s<=1;s+=2) for(int i=0;i<MAXF;i++) if(!G.f[i].used){ G.f[i]={true,body_to_world(p,V(s*1.0f,-0.6f,4)),p.vel*0.75f+Vector3RotateByQuaternion(V(s*frand(25,45),frand(-35,-12),0),p.rot),0,p.team}; break; } }
}
static void missiles(float dt){
  G.warn=0;
  for(int i=0;i<MAXM;i++){ Missile&m=G.m[i]; if(!m.used)continue; m.t+=dt; float sp=Vector3Length(m.vel); Vector3 d=m.vel*(1/sp); Plane*t=m.target>=0?&G.p[m.target]:NULL; if(t&&!t->used){t=NULL;m.target=-1;} bool boom=false;
    if(m.t>0.28f){ float ts=m.topspeed*(m.t<m.life*0.75f?1:0.75f); sp+=clampf(ts-sp,-120*dt,620*dt);
      if(t&&!m.lost){ Vector3 r=t->pos-m.pos; float l=Vector3Length(r); float tt=clampf(l/sp,0,3); Vector3 w=Vector3Normalize(r+t->vel*tt*0.92f); float a=Vector3Angle(d,w);
        if(a>1.5f&&m.t>1){ m.lost=true; } else { float st=fminf(a,m.turn*dt*(l<600?1.15f:1)); Vector3 ax=Vector3CrossProduct(d,w); if(Vector3Length(ax)>1e-5f) d=Vector3Normalize(Vector3RotateByAxisAngle(d,Vector3Normalize(ax),st)); }
        if(t->alive&&!m.lost) for(int k=0;k<MAXF;k++) if(G.f[k].used&&G.f[k].team!=m.team&&Vector3Distance(G.f[k].pos,m.pos)<700&&frand(0,1)<dt*(m.team==TEAM_RED?1.2f:0.25f)){ m.lost=true; if(t->player)sim_msg({130,255,170,255},"missile went for the flares"); break; }
        if(t->player&&t->alive&&!m.lost) G.warn=fmaxf(G.warn,clampf(1-l/3500,0.05f,1));
        // closest approach inside this step, not just the endpoint
        Vector3 rv=t->vel-d*sp; float tc=clampf(-Vector3DotProduct(r,rv)/fmaxf(Vector3DotProduct(rv,rv),1),0,dt); if(t->alive&&Vector3Length(r+rv*tc)<(m.team==TEAM_BLUE?16:11)){ m.pos=t->pos-d*3; hurt(*t,m.dmg*frand(0.85f,1.15f),m.owner); if(m.owner==0){G.hitmark=1;} boom=true; } } }
    else sp+=30*dt;
    m.vel=d*sp; if(!boom)m.pos=m.pos+m.vel*dt; if(m.t>0.28f){ trail_add(m.trail,m.pos,1); if(m.t<m.life*0.8f) fx_puff(m.pos-d*2,m.vel*0.9f,0.05f,1.4f,0.7f,{255,180,90,255},8); }
    if(boom||m.t>m.life||world_hit(m.pos)){ fx_explosion(m.pos,t&&boom?t->vel*0.5f:V(0,0,0),boom?1.1f:0.6f); sim_sound(SFX_EXPLODE,m.pos,0.8f,frand(0.9f,1.15f),500); trail_free(m.trail); m.used=false; if(!boom&&m.owner==0&&m.target>=0&&t&&t->alive) sim_msg({200,200,200,255},"missed"); } }
}
static void bullets(float dt){
  for(int i=0;i<MAXB;i++){ Bullet&b=G.b[i]; if(!b.used)continue; b.t+=dt; Vector3 a=b.pos; b.vel.y-=9.8f*dt; b.pos=b.pos+b.vel*dt; if(b.t>1.7f){b.used=false;continue;}
    for(int k=0;k<MAXP;k++){ Plane&p=G.p[k]; if(!p.used||!p.alive||p.team==b.team)continue; Vector3 r=a-p.pos,rv=(b.vel-p.vel)*dt; float t=clampf(-Vector3DotProduct(r,rv)/fmaxf(Vector3DotProduct(rv,rv),0.01f),0,1); Vector3 c=r+rv*t; if(Vector3Length(c)<(b.owner==0?8.5f:6)){ hurt(p,b.owner==0?4.2f:2.0f,b.owner); fx_spark(p.pos+c*0.4f,p.vel,5); if(b.owner==0){ G.hits++; G.hitmark=1; audio_play(SFX_BULLET_HIT,0.35f,0,frand(0.9f,1.2f)); } b.used=false; break; } }
    if(b.used&&((i+(int)(G.time*60))&1)&&world_hit(b.pos)){ b.used=false; if(Vector3Distance(b.pos,gfx_cam)<2500) fx_puff(b.pos,V(0,14,0),0.7f,1.5f,7,{150,135,115,160},0); } }
  for(int i=0;i<MAXF;i++){ Flare&f=G.f[i]; if(!f.used)continue; f.t+=dt; f.vel=f.vel*(1-dt*0.9f); f.vel.y-=14*dt; f.pos=f.pos+f.vel*dt; fx_puff(f.pos,f.vel*0.2f,0.09f,2.0f,1.4f,{255,215,160,255},14); if(frand(0,1)<dt*45) fx_puff(f.pos,f.vel*0.1f+vrand(2),1.5f,0.9f,4,{230,225,220,110},0); if(f.t>2.6f)f.used=false; }
}
// ---------------------------------------------------------------- ai
enum { AI_HUNT, AI_EVADE, AI_EXTEND };
static void ai(Plane&p,float dt){
  p.in.gun=p.in.fire=p.in.special=p.in.flare=p.in.brake=false; p.mode_t-=dt; p.think-=dt; p.fire_cd-=dt; int me=&p-G.p;
  if(p.think<=0){ p.think=0.35f; float best=1e9; int bi=-1; for(int i=0;i<MAXP;i++){ Plane&e=G.p[i]; if(!e.used||!e.alive||e.team==p.team)continue; float c=Vector3Distance(e.pos,p.pos)*(1.4f-0.6f*Vector3DotProduct(Vector3Normalize(e.pos-p.pos),fwd(p.rot))); if(i==p.target)c*=0.7f; int on=0; for(int k=0;k<MAXP;k++)if(k!=me&&G.p[k].alive&&G.p[k].target==i&&G.p[k].team==p.team)on++; c*=1+0.35f*on; if(c<best){best=c;bi=i;} } if(bi!=p.target){p.target=bi;p.lock=0;}
    bool threat=false; for(int i=0;i<MAXM;i++) if(G.m[i].used&&G.m[i].target==me&&!G.m[i].lost&&Vector3Distance(G.m[i].pos,p.pos)<2200) threat=true;
    if(threat&&p.mode!=AI_EVADE&&frand(0,1)<0.35f+0.5f*p.skill){ p.mode=AI_EVADE; p.mode_t=frand(2,3.2f); p.jink=frand(0,1)<0.5f?-1:1; if(p.flares>0&&frand(0,1)<p.skill*0.55f)p.in.flare=true; }
    if(p.flash>0.5f&&p.mode==AI_HUNT&&frand(0,1)<p.skill*0.5f){ p.mode=AI_EVADE; p.mode_t=frand(1.5f,3); p.jink=-p.jink?-p.jink:1; } }
  Vector3 f=fwd(p.rot),want=f; float thr=0.78f,gain=3.2f; if(p.mode_t<=0&&p.mode!=AI_HUNT)p.mode=AI_HUNT;
  Plane*t=p.target>=0&&G.p[p.target].alive?&G.p[p.target]:NULL;
  if(p.mode==AI_EVADE){ Vector3 r=rightv(p.rot); r.y=0; want=Vector3Normalize(f+Vector3Normalize(r)*p.jink*1.3f+V(0,sinf(G.time*1.3f+me)*0.5f,0)); thr=0.95f; }
  else if(p.mode==AI_EXTEND){ want=Vector3Normalize(p.way-p.pos); thr=1; }
  else if(t){ Vector3 d=t->pos-p.pos; float l=Vector3Length(d); Vector3 aim=l<1300?sim_lead(p,*t,1150):t->pos+t->vel*clampf(l/900,0,2); want=Vector3Normalize(aim-p.pos); float c=Vector3DotProduct(f,Vector3Normalize(d));
    thr=l>2200?1.0f:clampf(0.55f+(l-500)/1500+(t->speed-p.speed)/200,0.3f,1); if(l<350&&c>0.8f&&p.speed>t->speed+30)p.in.brake=true;
    float ga=Vector3Angle(f,want); if(l<1000&&ga<0.05f&&sinf(G.time*2.1f+me*1.7f)>-0.2f)p.in.gun=true;
    if(p.lock>=1&&p.fire_cd<=0){ int inc=0; for(int i=0;i<MAXM;i++)if(G.m[i].used&&G.m[i].target==p.target)inc++; if(inc<(G.hard?3:2)){ p.in.fire=true; p.fire_cd=frand(7,14)*(1.35f-0.6f*p.skill)*(p.ace?0.55f:1); } else p.fire_cd=1; }
    if(l<260||(c<-0.3f&&l<900&&frand(0,1)<dt*0.3f)){ p.mode=AI_EXTEND; p.mode_t=frand(2.5f,4.5f); p.way=p.pos+f*3500+V(frand(-1500,1500),frand(-200,700),frand(-1500,1500)); } }
  else if(p.team==TEAM_BLUE&&G.p[0].alive&&!p.player){ Vector3 slot=body_to_world(G.p[0],V(me==1?-70:70,8,60)); Vector3 d=slot+G.p[0].vel*1.5f-p.pos; want=Vector3Normalize(d); thr=clampf(0.6f+(Vector3DotProduct(slot-p.pos,f))/500+(G.p[0].speed-p.speed)/60,0.1f,1); if(p.speed>G.p[0].speed+40&&Vector3DotProduct(slot-p.pos,f)<200)p.in.brake=true; }
  else { float a=G.time*0.12f+me; want=Vector3Normalize(V(cosf(a)*4000,2200,sinf(a)*4000)-p.pos); }
  if(p.speed<150){ thr=1; want.y=fminf(want.y,0.05f); want=Vector3Normalize(want);} 
  float R=sqrtf(p.pos.x*p.pos.x+p.pos.z*p.pos.z); if(R>WORLD_R*0.95f) want=Vector3Normalize(V(-p.pos.x,1500-p.pos.y,-p.pos.z)); if(p.pos.y>6500&&want.y>-0.2f){want.y=-0.2f;want=Vector3Normalize(want);} 
  // terrain: look ahead along the velocity, pull up if we'd go under the safety margin
  float need=-9; Vector3 vd=Vector3Normalize(p.vel); for(int k=1;k<=7;k++){ float s=k*0.65f*p.speed; Vector3 q=p.pos+vd*s; float h=world_height(q.x,q.z)+(p.pos.y-world_height(p.pos.x,p.pos.z)<350?130:190); need=fmaxf(need,(h-p.pos.y)/s); } if(need>want.y-0.02f&&need>-0.6f){ want=Vector3Normalize(V(vd.x,0,vd.z)); want.y=clampf(need+0.25f,-0.4f,1.6f); want=Vector3Normalize(want); gain=6; if(need>vd.y)p.in.gun=false; }
  sim_steer(p,want,gain); p.in.throttle=thr;
}
// ---------------------------------------------------------------- step
void sim_step(float dt){
  G.time+=dt; G.wave_t+=dt; G.combo_t-=dt; G.banner_t-=dt; G.hitmark=fmaxf(0,G.hitmark-dt*5); G.killmark=fmaxf(0,G.killmark-dt*1.5f); G.shake=fmaxf(0,G.shake-dt*(1.2f+G.shake)); if(G.over)G.over_t+=dt; for(auto&m:G.msg)m.t-=dt; if(G.combo_t<0)G.combo=0;
  int reds=0; for(int i=0;i<MAXP;i++){ Plane&p=G.p[i]; if(!p.used)continue; if(p.team==TEAM_RED)reds++; p.flash=fmaxf(0,p.flash-dt*4);
    if(p.alive){ if(!p.player||G.demo) ai(p,dt); else { // player: pick/keep target, soft arena edge
        if(p.target>=0&&(!G.p[p.target].used||!G.p[p.target].alive))p.target=-1; { // whoever is closest to the middle of the circle gets the lock. sticky so it doesn't flicker in a furball
          int bi=-1,any=-1; float best=1e9,ba=1e9; for(int k=1;k<MAXP;k++){ Plane&e=G.p[k]; if(!e.used||!e.alive||e.team==p.team)continue; float l=Vector3Distance(e.pos,p.pos),an=Vector3Angle(e.pos-p.pos,fwd(p.rot)); if(l<LOCK_RANGE&&an<LOCK_ANG){ float c=an*(k==p.target?0.45f:1); if(c<best){best=c;bi=k;} } if(l<ba){ba=l;any=k;} }
          int nt=bi>=0?bi:(p.target>=0?p.target:any); if(nt!=p.target){ p.target=nt; p.lock=0; } }
        float R=sqrtf(p.pos.x*p.pos.x+p.pos.z*p.pos.z); if(R>WORLD_R*1.12f) sim_steer(p,Vector3Normalize(V(-p.pos.x,0,-p.pos.z)),3); if(p.pos.y>9000&&fwd(p.rot).y>0)p.in.pitch=-0.6f; }
      fly(p,dt); weapons(p,dt);
      float dmg=1-p.hp/p.maxhp; if(dmg>0.5f){ p.smoke_acc+=dt*(dmg-0.4f)*70; while(p.smoke_acc>1){ p.smoke_acc-=1; fx_puff(body_to_world(p,V(frand(-.6f,.6f),0,6))-p.vel*frand(0,dt),p.vel*0.25f+vrand(2),1.6f,1.2f,7,{60,58,56,150},0); if(dmg>0.75f)fx_puff(body_to_world(p,V(0,0.2f,5)),p.vel*0.93f,0.14f,1.6f,0.7f,{255,140,50,255},5);} }
      if(world_hit(p.pos)){ p.hp=0; kill(p,-2); p.dead_t=0.01f; } }
    else { p.dead_t-=dt; p.vel.y-=9.8f*dt; p.vel=p.vel*(1-dt*0.12f); p.pos=p.pos+p.vel*dt; Vector3 w=p.dead_spin; p.rot=QuaternionNormalize(QuaternionMultiply(p.rot,QuaternionFromEuler(w.x*dt,w.y*dt,w.z*dt))); for(int k=0;k<2;k++) fx_puff(p.pos+vrand(1.5f),p.vel*0.3f+vrand(3),2.4f,2.5f,11,{45,42,40,190},0); fx_puff(p.pos+vrand(1.5f),p.vel*0.85f,0.25f,4,1.5f,{255,130,40,255},6);
      if(p.dead_t<=0||world_hit(p.pos)){ fx_explosion(p.pos,p.vel*0.35f,2.4f); sim_sound(SFX_EXPLODE_BIG,p.pos,1,frand(0.85f,1.1f),900); float d=Vector3Distance(p.pos,G.listen); G.shake+=clampf(250/(d+60)-0.3f,0,1.6f); for(int k=0;k<2;k++)trail_free(p.trail[k]); p.used=false; } } }
  for(int i=0;i<MAXP;i++) if(G.p[i].used&&G.p[i].target>=0&&!G.p[G.p[i].target].used) G.p[i].target=-1;
  missiles(dt); bullets(dt); fx_step(dt);
  if(!G.free_flight&&!G.over&&reds==0){ if(G.wave==0?G.wave_t>4:G.wave_t>0){ static float gap; if(G.wave==0||(gap+=dt)>4){ gap=0; next_wave(); } } }
}
