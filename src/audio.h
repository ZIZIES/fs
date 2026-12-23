// audio: everything is synthesized, no asset files.
#pragma once
enum { SFX_LAUNCH, SFX_EXPLODE, SFX_EXPLODE_BIG, SFX_BULLET_HIT, SFX_HURT, SFX_FLARE, SFX_BOOM /*sonic*/, SFX_FLYBY, SFX_UI_MOVE, SFX_UI_SELECT, SFX_KILL, SFX_WAVE, SFX_ENEMY_GUN, SFX_COUNT };
struct AudioState {
  bool  in_game;      // false = menus/paused: engine etc. fade to silence
  float throttle;     // 0..1 rpm
  float burner;       // 0..1 afterburner
  float speed;        // m/s, wind noise
  float g;            // load factor, for airframe rumble/buffet
  bool  gun;          // player cannon firing (~100 rounds/s brrrt)
  int   lock;         // 0 no target, 1 seeker acquiring (beeps), 2 locked (solid tone)
  float missile_warn; // 0 none .. 1 about to be hit: beeping gets faster
  bool  stall, pull_up; // warning tones
  bool  music;
  float master;       // 0..1
};
void audio_init(void);
void audio_update(const AudioState *, float dt);
void audio_play(int sfx, float vol, float pan /*-1..1*/, float pitch);
void audio_close(void);
