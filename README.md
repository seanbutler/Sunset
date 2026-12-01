# Sunset

You drive toward the horizon at dusk, past silhouetted lamp posts, houses, telephone poles, bare trees and other traffic. Everything is drawn from splines and vector shapes. The scene comes from small text files that reload while the program runs.

![Town at dusk, with oncoming traffic](docs/screenshots/town.png)

| | |
|---|---|
| ![Street lamps in town](docs/screenshots/town-lamps.png) | ![Open road into the sunset](docs/screenshots/open-road.png) |
| ![An oncoming truck on a country road](docs/screenshots/countryside-traffic.png) | |

## Build & run

Requires CMake 3.24+ and a C++20 compiler. If SDL3 is not installed, CMake downloads it and builds it automatically.

```
cmake -S . -B build
cmake --build build --config Release
build/Release/sunset            # or: sunset path/to/other.scene
```

### Packaging for testers

```
cmake --build build --config Release --target package
```

This produces `build/sunset-<version>-win64.zip`. It contains `sunset.exe`, `sunset-saver.scr`, `assets/`, this README and the screenshots, and is everything a tester needs. SDL3 and the C++ runtime are linked into the exe, so nothing else needs installing. The exe looks for `assets/` beside itself first. A development build has no such folder, so it falls back to the source tree, and edits there still hot-reload.

Keys: **Left/Right** (or A/D) steer · **Up/Down** (or W/S) cruise speed · **Space** pause · **N** new road · **R** reload · **H** HUD · **F11** fullscreen · **Esc** quit.

Command-line options: `--seed N` gives the same road every run. `--shot out.bmp SECONDS [--steer -1..1]` runs the simulation for that many seconds, saves the frame and exits. The screenshots above were made with `--seed 42 --shot`.

### Windows screensaver

The Windows build also produces `sunset-saver.scr`, the same program run as a screensaver. It drives on autopilot with no HUD, on a new random road each time.

To install it, unzip the package somewhere permanent, right-click `sunset-saver.scr` and choose **Install**. It then appears as "Sunset" in Screen Saver Settings, and its preview box shows the drive live. Keep the `assets/` folder next to the `.scr`: copying only the `.scr` into `C:\Windows\System32` won't work. Moving the mouse, pressing a key or clicking ends it. **Settings…** shows which scene file it reads; edit that file to change the drive.

It supports the standard screensaver switches, which also work on `sunset.exe`: `/s` runs fullscreen, `/p HWND` draws the preview into the given window, and `/c` (or no switch at all, for the `.scr`) shows the settings box. Only the primary monitor shows the drive.

### Assisted driving

You steer, but the car helps:

- It can't leave the road; steering stops at the road edges.
- When you let go, it eases back into the centre of its lane.
- It slows to follow a slower car ahead (adaptive cruise). After a few seconds of being held up with hands off the wheel, it overtakes if the oncoming lane is clear for about 550 m, then pulls back in.
- If you're in the oncoming lane with less than about 3 seconds before you'd meet a car head-on, it steers you back.

Traffic is a "ghost": nothing collides. Other cars follow each other too.

## How it works

- **Road** (`src/road.*`): a Catmull-Rom spline through control points produced by a random walk whose heading drifts back toward the sunset. The spline is resampled to uniform 1 m steps, so every position is addressed by distance `s` along the road.
- **Rendering** (`src/canvas.*`, `src/renderer.*`): our own 3D-to-2D projection, plus a small vector rasterizer built on `SDL_RenderGeometry` that draws convex and concave fills, mitred strokes, gradients and additive glows. The frame is drawn at 2× resolution and scaled down, which smooths the edges. Draw order is painter's algorithm: sky, then ground, then the lit road grid, then props sorted back to front.
- **Lighting**: each road-grid vertex adds up the headlight cone, the pools under nearby street lamps and the sky ambient light. Props are pure silhouettes that fade toward the `haze` colour with distance. Only light sources (lamps and windows) are drawn in colour.
- **Scene language** (`src/scene_lang.*`): a line-based interpreter. `World` (`src/world.*`) runs the zone and spawn rules, and builds a world-space instance of each prop it places.

## Scene language

Comments start with `//` or with a `#` that is not a colour. A value can be a number, a range `a..b` (a fresh random value every time it's used), arithmetic `+ - * / ( )`, `rand(a,b)`, `min`, `max`, `abs`, or a `param` defined earlier.

### Props

Coordinates are in a local frame: **x toward the road, y up, z along the road**, in metres. Props on either side of the road are mirrored automatically.

```
prop NAME
  param NAME VALUE            // per-instance variable (also: side, offset, s)
  stroke WIDTH                // width of later lines and curves, in metres
  line P P ...                // polyline, P = (x, y, z)
  curve P P P [P]             // quadratic or cubic bezier
  poly P P P ...              // filled planar polygon
  box P P                     // solid box from two corners
  cylinder P P R [end R2] [sides N]
                              // solid cylinder along P->P (end R2: cone or frustum; sides default 16)
  windows RATE [color C]      // lit window grid on the previous box
  light P [radius R] [glow G] [intensity I] [flicker F] [color C] [dir P]
                              // radius = pool of light on the road (0 = none)
                              // glow 0 = no visible glow (road light only)
                              // dir = only visible from in front (headlights, tail lights)
  anchor NAME P               // wire attachment point
  maybe PROB <command>        // apply the command with probability PROB
```

### Scene

```
include "path.prop"
road width W lane L shoulder S        // lane = centreline to lane centre
drive left|right                      // which side of the road you (and traffic) use
speed V                               // initial cruise speed, m/s
seed N                                // fixed road; omit for random
sky C C C C C                         // horizon -> zenith
haze C
sun C [size DEGREES]

zone NAME length VALUE                // zones repeat in order, forever
  spawn PROP every VALUE [side left|right|both] [offset VALUE] [chance P] [wires SAG]
  traffic PROP every VALUE [dir oncoming|ahead] [speed VALUE] [chance P]
```

Vehicle props (see `assets/props/vehicles.prop`) use a different local frame from scenery: **x = the vehicle's right, y = up, z = its direction of travel**.

`wires SAG` strings a sagging wire between same-named anchors on consecutive spawns of that rule.
