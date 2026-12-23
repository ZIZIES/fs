# fs

arcade air combat in c++20 + raylib. f-15ex, f-22, su-57, guns, missiles, waves of bandits. all meshes, terrain, shaders and sounds are generated in code, the only asset is the hud font.

    make run     # builds the vendored raylib + the game, then plays it

needs a c/c++ compiler, make, opengl 3.3 and the x11 dev headers. nothing gets installed.

## controls

| input | does |
|---|---|
| mouse | point where you wanna go |
| LMB | gun (lead the orange pip) |
| RMB | missile. get a square inside the big circle, wait for red, click |
| F | salvo at everyone in front of you |
| SPACE | flares |
| SHIFT / CTRL | burner / brake. brake + hard pull = high-g turn |
| WASD, arrows, Q/E | manual stick, rudder |
| TAB (hold) | look at target |
| H | show / hide the controls panel |
| V, T, M, F11, ESC | cockpit view, mouse aim on/off, music, fullscreen, pause |

gamepad: left stick fly, RT burner, LT brake, A gun, B missile, Y salvo, X flares, LB/RB rudder, L3 view, R3 look at target.

## jets

- f-15ex: fastest, most hp, 4 missiles ready at once, 8-target salvo, turns the worst
- f-22: takes bandits 2.4x longer to lock you
- su-57: best turn, keeps pitch authority at low speed

numbers are in the `STATS` table at the top of `src/sim.cpp`.

## code

- `sim.cpp` flight model, ai, weapons, waves. everything lives in one global `Game G` made of fixed pools
- `gfx.cpp` hdr msaa target, bloom, tonemap, shared atmosphere glsl
- `world.cpp` terrain, sea, clouds, base, city
- `jet.cpp` draws an airframe, `jet_*.cpp` build them, `mb.h` is the mesh builder
- `fx.cpp` particles/trails/flames, `hud.cpp` 2d, `audio.cpp` synth, `main.cpp` loop/input/camera

headless checks (hidden window, writes pngs): `./fs --smoke dir jet secs` runs the real loop with a bot (`FS_BOT=guns` or `crash` for special ones), `./fs --demo dir jet secs gap view` lets the ai fly, `make view_f22 && build/view_f22 out.png` renders one jet.

hud font: jetbrains mono (nerd font build), SIL OFL 1.1. raylib: zlib license, in `third_party/raylib`.
