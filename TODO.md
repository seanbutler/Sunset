# TODO

## Landscape changes over time

Right now zones run in a fixed order (town → outskirts → open road → town…), switch with a hard cut at the boundary, and stay uniform along their length. See `World::update` / `enterZone` in `src/world.cpp`.

- [ ] **Blended zone transitions.** Add a `blend DIST` zone option. Across that overlap band, the outgoing zone's spawn chance ramps 1 → 0 while the incoming zone's ramps 0 → 1, so houses thin out as trees and fences take over.
- [ ] **Shaping within a zone.** Add a built-in variable `t` (0 → 1 across the current zone) usable in any spawn or prop expression, e.g. `chance 1-t`, `offset 15+t*60`.
- [ ] **Weighted zone sequence.** Replace the fixed loop with weighted transitions, e.g. `next outskirts 0.6 open_road 0.4`, so the route can skip zones or drop a village into open country.

## Driving

- [x] **Assisted steering.** The car can't leave the road and returns to its lane when you let go. It also does adaptive cruise, overtakes when the way is clear, and avoids head-on collisions.
- [x] **Drive on left or right.** `drive left|right` scene keyword.
- [x] **Traffic.** Oncoming and same-direction cars and trucks (`traffic` rule), with directional headlights, glare and tail lights.
- [ ] **Suspension.** Replace the old sine-wave "road bump" (now commented out in `main.cpp`, because it read as jitter on near road markings) with a spring-damper on the camera: about 1–2 Hz, lightly damped, kicked by random road bumps (scaled by speed), with slight body roll in corners and nose dip under braking.
- [ ] **Throttle and brake feel.** Up/Down currently set the cruise speed; consider direct accelerate/brake with inertia.
- [ ] **Traffic polish.** Light traffic silhouettes with our headlights, add indicators and brake lights, and have oncoming cars dip their beams.

## Screensaver

- [x] **Windows `.scr` target** (`sunset-saver.scr`): `/s` fullscreen, `/p` live preview, `/c` info box.
- [ ] **Multiple monitors.** Only the primary display shows the drive; blank the others or give each its own view.
- [ ] **Real settings dialog.** Speed, scene choice and drive side, saved to the registry or an ini file.
- [ ] **Assets inside the exe.** Embed the default scene and props as resources, so the `.scr` also works when only the `.scr` is copied to System32.

## Scenery

- [ ] **Bug: TV aerials look like crosses, and their parts are chosen independently.** In `house` (`assets/props/buildings.prop`), the mast and the crossbar each have their own `maybe 0.4`, so a house can get a bare mast, or a crossbar floating with no mast. Pick the aerial as one 40% chance. Draw it as a mast, a boom along the roof line, and 4–5 crossbars that get shorter toward the front, so it reads as a TV aerial. This needs either a way to group commands under one `maybe` (e.g. `maybe P { ... }`) or a separate `aerial` prop.

- [ ] **Improvement: bare trees as one generated shape.** Today `tree` in `assets/props/nature.prop` is a set of separate strokes. Generate it instead with a semi-random L-system (a branching grammar with randomised angles, lengths and taper), and fill the result as a single silhouette mesh, so branches join smoothly at the forks. This probably needs a new prop command, e.g. `branch` or `lsystem AXIOM RULES depth N angle A..B`.
- [ ] **Improvement: smoother tall trees.** The `poplar` (cypress-like) outline has too few points, and its corners show up close. Add more points, or build the outline from a curve (a fill along a bezier or spline outline) so it stays smooth at any distance.

- [ ] **Bug: water towers are boxes.** `water_tower` in `assets/props/buildings.prop` should be a cylindrical tank with a conical roof, on its legs. This could be built from a many-sided `poly` fan or a new `cylinder` / `cone` prop command. See also the adaptive curve subdivision item under Optimisation, so the outline stays smooth up close.
- [ ] **Feature: livelier TV glow.** The blue window flicker (TV light) is the same steady rhythm in every window. It can stay in sync across windows, but its rate and intensity should drift: slow, smooth wandering (a few seconds per swing) between calm and busy, like a programme getting louder and quieter. It could be a slowly varying noise term on the flicker `rate` and amplitude in `SceneRenderer::flicker`.

## Time of evening

- [ ] **Feature: evening cycle.** Over a few minutes, the whole scene fades to later in the evening and then cycles back. Later in the evening:
  - it's still dusky, but less orange and more purple;
  - the sun glow sinks and dims;
  - `haze` and the road ambient light shift with it;
  - stars come out, getting brighter;
  - fewer TVs are on: the blue TV glows switch off one by one (each window gets a random switch-off point in the cycle, so they don't all go at once), and come back on as the evening cycles back. Other lit windows could thin out a little too.

  Drive it from a scene setting, e.g. `cycle MINUTES` plus a second `sky … / haze … / sun …` set for the late end, and interpolate between the two sets. This replaces the earlier "sky moving from dusk into night" idea.

## Optimisation

Current state: the road grid's row spacing grows with distance (`src/renderer.cpp`, `drawRoad`: `clamp(0.35 + d*0.035, 0.35, 25)` m), and the solid edge lines share those rows. Everything else uses fixed counts, and the frame rate is fine so far.

- [ ] **Screen-space adaptive curve subdivision.** Prop `curve`s are always 14 segments, baked into world space at spawn (`src/world.cpp`). Wires are always 18 segments, rebuilt every frame (`src/renderer.cpp`). Keep the control points on the instance and split each curve until a projected segment is a few pixels long, or its midpoint is within ~0.5 px of the chord. Near curves get smoother and far ones drop to 2–3 segments. This would also fix the faceted poplars (see Scenery) up close.
- [ ] **Curvature-aware road rows.** Row spacing depends only on distance. Also tighten it where the road bends hard, so distant bends don't kink.
- [ ] **Centre-line dash LOD.** Every dash out to 420 m is its own quad. Beyond some distance, merge dashes or fade them out earlier.
- [ ] **Distant-prop LOD.** Props far away cost as much as near ones: drop small details (aerials, windows, thin strokes that are already alpha-faded to nothing) beyond a projected-size threshold.
- [ ] **Supersampling budget.** 2× supersampling is applied to the whole frame. Consider lowering it adaptively on slow machines, or for the fullscreen screensaver on large displays.

## Ideas mentioned earlier

- [ ] Gentle camera sway.
