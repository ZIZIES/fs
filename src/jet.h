// jet: a flyable airframe. body space: nose = -Z, up = +Y, right wing = +X, meters, origin ~ center of gravity.
#pragma once
#include "gfx.h"
enum { CH_NONE, CH_STAB_L, CH_STAB_R, CH_AIL_L, CH_AIL_R, CH_RUD, CH_BRAKE, CH_TVC, CH_LEVCON, CH_BAY, CH_COUNT };
// moving part. vertices are authored in jet space at neutral; it is rotated about `axis` through `pivot`
// by deflection(ch) * max_deg. deflection is -1..1 (BRAKE and BAY are 0..1).
//   STAB/AIL: +1 = trailing edge UP. RUD: +1 = trailing edge RIGHT (+X). TVC: +1 = exhaust deflected up. LEVCON +1 = leading edge up
struct JetPart { Mesh mesh; Vector3 pivot, axis; int ch; float max_deg; };
struct JetModel {
  const char *name;
  Mesh body;                    // static opaque geometry
  JetPart part[24]; int nparts;
  Mesh canopy; Color canopy_tint; // drawn after everything, translucent. tint alpha = opacity
  // vertex color alpha is a material id: 255 = painted skin (goes through paint_glsl), 150 = bare metal, 60 = matte unpainted (tires, intakes, cockpit)
  const char *paint_glsl;       // must define: vec3 paint(vec3 p, vec3 n, vec3 base)  p,n in jet space, sRGB in, sRGB out. hash21/vnoise/fbm available
  Vector3 nozzle[2]; float nozzle_r;  // center of exhaust exit plane + radius, for flames
  Vector3 gun;                  // muzzle
  Vector3 station[12]; int nstations; // missile launch points
  Vector3 tip[2];               // wingtips L,R for vortex trails
  Vector3 eye;                  // pilot eye for cockpit view
  float length;
  bool ext_stores;              // draw missiles hanging on the stations?
  Shader shader; // filled by jet_finish
};
void jet_build_f15ex(JetModel *);
void jet_build_f22(JetModel *);
void jet_build_su57(JetModel *);
void jet_finish(JetModel *);     // compile shader
void jet_draw(const JetModel *, Matrix xf, const float defl[CH_COUNT], float burner, bool hide_canopy); // burner 0..1 -> nozzle glow
extern Vector3 jet_rim;           // team glow added on top of the next jet_draw calls, {0,0,0} = off
void jet_draw_canopy(const JetModel *, Matrix xf);
