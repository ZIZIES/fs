// gfx: HDR msaa render target, bloom/tonemap, and the shared atmosphere glsl.
// convention: everything drawn between gfx_begin/gfx_end outputs LINEAR HDR color
// (1.0 ~ sunlit white). tonemap + gamma happen once, in gfx_end.
#pragma once
#include "raylib.h"
#include "raymath.h"
#include "rlgl.h"

// paste at the top of a fragment shader (after #version). gives you:
//   uniform vec3 uSun;   direction TOWARDS the sun (normalized)
//   uniform vec3 uCam;   camera world pos
//   uniform float uTime; seconds
//   vec3 SUN_COL;        sun light color (linear, > 1)
//   vec3 sky(vec3 dir)              sky radiance in a direction (no sun disc)
//   vec3 fog(vec3 col, vec3 wp)     aerial perspective for a surface at wp
//   vec3 ambient(vec3 n)            hemisphere ambient for a normal
//   float hash21(vec2), vnoise(vec2), fbm(vec2)
extern const char *GLSL_ATMOS;

void   gfx_init(int w, int h);
void   gfx_resize(int w, int h);
Shader gfx_shader(const char *vs, const char *fs_body); // prepends version+GLSL_ATMOS to fs, registers it for per-frame uniforms. vs=NULL -> GFX_VS
extern const char *GFX_VS; // default vs: outs wp (world), wn (world normal), lp (local pos), ln (local normal), vec4 vcol, vec2 uv
void   gfx_begin(Camera3D cam, float time);  // bind hdr target, clear, BeginMode3D
void   gfx_end(void);                        // EndMode3D, resolve, bloom, tonemap into gfx_out
extern RenderTexture2D gfx_out;              // final ldr image, draw the hud on top of it with BeginTextureMode
extern Vector3 gfx_sun;
extern Vector3 gfx_cam;
void   gfx_save(const char *png);            // write gfx_out to a png
extern float gfx_radial, gfx_exposure, gfx_damage; // post fx: speed blur 0..1, exposure mult, red vignette 0..1
