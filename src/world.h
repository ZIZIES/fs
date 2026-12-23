// world: terrain, sea, sky, clouds, airbase, city. sea level y=0. playable area is a circle of WORLD_R around the origin.
#pragma once
#include "gfx.h"
#define WORLD_R 16000.0f
void  world_init(void);
float world_height(float x, float z);     // ground height, never below 0 (sea). cheap: called ~hundreds of times per frame
bool  world_hit(Vector3 p);               // p is inside terrain, sea or a building
void  world_draw_sky(Camera3D cam);       // first thing in the frame. ignores depth. includes the sun disc
void  world_draw(Camera3D cam);           // opaque terrain, water, structures
void  world_draw_clouds(Camera3D cam);    // blended, after all opaque things
extern Vector3 world_base;                // center of the main airbase runway (on ground); runway points along Z
