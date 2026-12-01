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
  - **Body roll:** the car leans *outward* in a bend. Roll angle ≈ lateral acceleration (speed² × road curvature, plus the lateral velocity from steering) × about 1.5–2° per g, so about 1–3° in normal cornering. Feed it through the same spring-damper so it eases in and overshoots slightly. Needs a roll angle on the camera (`src/camera.h`, which currently always keeps world up as up).
  - **Driver's head counter-tilt:** drivers tilt their head *into* the curve, partly cancelling the body roll. Apply a counter-roll of about 50–80% of the body roll, a little delayed, so the net horizon tilt is small (under ~1°). Some outward roll reads as weight; full compensation reads as a steady gaze. Make the ratio tunable.
  - **Tangent-point gaze:** in bends, drivers look at the tangent point (the inside road edge where it turns out of view; Land & Lee 1994). The camera already aims 14 m ahead along the lane. On tighter bends, bias the aim toward the inside edge's tangent point.
- [ ] **Feature: zone-based speed limits.** Today there's one scene `speed` (initial cruise) and per-`traffic` speeds; zones don't affect either.
  - **Language:** `zone town length 900..1500 limit 13` (m/s; 13 ≈ 48 km/h, 13.4 = 30 mph; open road e.g. `limit 27` ≈ 97 km/h).
  - **Our car:** cruise tracks the current zone's limit. It slows *before* a lower-limit zone (looking ahead to the boundary, as a driver sees the sign) and speeds up only once past a higher-limit sign. Up/Down becomes an offset from the limit; HUD e.g. `48 km/h (limit 48, +0)`.
  - **Traffic:** speeds scale with the zone limit, so towns feel slower overall (adaptive cruise already handles slower cars ahead).
  - **Signs:** auto-spawn a speed-limit sign prop at each zone boundary, both sides (for oncoming drivers too). A round sign on a post; the number needs text or digit shapes, which the language lacks, but a plain disc reads fine.
  - **Screensaver:** gets the slow-through-town variation for free.
  - Touches `scene_lang`, `world` and `main.cpp`; only the sign is new on the render side.
- [ ] **Bug: no shadows under vehicles.** The road under a car or truck is lit by street lamps (and our headlights) as if nothing were there, so vehicles look like they float. The road is lit per grid vertex (`SceneRenderer::lightAt` / `drawRoad`), with no occlusion. Cheapest fix: a dark contact-shadow quad under each vehicle, drawn after the road and before items, slightly larger than the footprint with soft edges (fades to transparent). Better: for each light, cast the vehicle's footprint box away from the lamp onto the road plane (a projected shadow polygon). Under an overhead lamp the shadow sits under the car; from a lamp to the side it stretches across the road. Our headlights would also shadow the road behind a car ahead.
- [ ] **Throttle and brake feel.** Up/Down currently set the cruise speed; consider direct accelerate/brake with inertia.
- [ ] **Traffic polish.** Light traffic silhouettes with our headlights, add indicators and brake lights, and have oncoming cars dip their beams.

## Interface

- [ ] **Bug: HUD text grows in fullscreen.** The HUD scale is `round(outputHeight / 720)` in `src/main.cpp`, so text doubles (or more) when the window goes fullscreen on a large or high-DPI display. Keep it small: scale by the display's content scale (`SDL_GetWindowDisplayScale`) instead of the window height, or fix it at 1× (2× only on high-DPI screens where 1× is unreadable).

## Screensaver

- [x] **Windows `.scr` target** (`sunset-saver.scr`): `/s` fullscreen, `/p` live preview, `/c` info box.
- [ ] **Multiple monitors.** Only the primary display shows the drive; blank the others or give each its own view.
- [ ] **Real settings dialog.** Speed, scene choice and drive side, saved to the registry or an ini file.
- [ ] **Assets inside the exe.** Embed the default scene and props as resources, so the `.scr` also works when only the `.scr` is copied to System32.

## Scenery

- [ ] **Bug: TV aerials look like crosses, and their parts are chosen independently.** In `house` (`assets/props/buildings.prop`), the mast and the crossbar each have their own `maybe 0.4`, so a house can get a bare mast, or a crossbar floating with no mast. Pick the aerial as one 40% chance. Draw it as a mast, a boom along the roof line, and 4–5 crossbars that get shorter toward the front, so it reads as a TV aerial. This needs either a way to group commands under one `maybe` (e.g. `maybe P { ... }`) or a separate `aerial` prop.

- [ ] **Tweak: fewer dead street lamps.** `lamp_post` in `assets/props/street.prop` has `maybe 0.93 light`, so about 7% of lamps are out. Reduce it slightly, e.g. `maybe 0.96` (about 4%).
- [ ] **Feature: faulty, flickering street lamps.** A very small chance per lamp (e.g. 1–2%) that it's visibly faulty. It should look like a failing sodium lamp, not the current faint 3% shimmer:
  - irregular stutter: on, off, quick double-blink, then long steady stretches between bursts;
  - a dim pink-orange restrike glow before it reaches full brightness;
  - the road light pool flickers in sync with the glow.

  Needs per-light flicker *style* (e.g. `flicker 0.03` stays the gentle shimmer; add `faulty` or `flicker 1 style fault`), with a random-burst pattern from per-light noise in `SceneRenderer::flicker`.
- [ ] **Improvement: bare trees as one generated shape.** Today `tree` in `assets/props/nature.prop` is a set of separate strokes. Generate it instead with a semi-random L-system (a branching grammar with randomised angles, lengths and taper), and fill the result as a single silhouette mesh, so branches join smoothly at the forks. This probably needs a new prop command, e.g. `branch` or `lsystem AXIOM RULES depth N angle A..B`.
- [ ] **Improvement: smoother tall trees.** The `poplar` (cypress-like) outline has too few points, and its corners show up close. Add more points, or build the outline from a curve (a fill along a bezier or spline outline) so it stays smooth at any distance.

- [ ] **Bug: water towers are boxes.** `water_tower` in `assets/props/buildings.prop` should be a cylindrical tank with a conical roof, on its legs. The `cylinder` prop command now exists (`end 0` makes a cone), so this is just a prop rewrite. See also the adaptive curve subdivision item under Optimisation, so the outline stays smooth up close.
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

## Speculative: artistic relevance

Not for the app yet: ideas to collect and weigh. The aim is mise en scène that hints at a wider situation, without stating it. Everything is a silhouette, so meaning has to come through **shape, light, rhythm and absence**. The colour accents in the palette (lamps, windows, vehicle lights, the sky) are the main tools. Subtlety matters: one hint every minute or so, ambiguous enough that the viewer finishes the thought.

**American settings**

1. **Inner-city violence.** Red and blue light pulsing on building faces just out of view, round a corner and never seen directly. A helicopter searchlight sweeping the rooftops. A side street taped off. A burnt-out car shell. Shop fronts with roller shutters down. A memorial of candles and flowers at the kerb (a cluster of small warm flickers at ground level).
2. **Rural machinery decay.** Tractors and combines left in fields, their outlines broken or sagging. Grain silos with no lights. Farmhouses with no lit windows at all. Collapsed barns, with the roofline broken. A windmill (water pump) with a missing blade, turning unevenly.

**Further themes**

3. **Economic decline / hollowed-out towns.** Long runs of unlit shop fronts, "for sale / for lease" sign silhouettes, a dead motel sign with one letter still lit, a closed factory with a cold chimney. Contrast: a single 24-hour store or petrol station, brightly lit and empty.
4. **Energy transition.** Oil pumpjacks nodding slowly in the fields, against wind turbines with blinking red tips at the horizon. Which one dominates could shift over the drive. The turbines' synchronised red blinking already suits the evening palette.
5. **Climate.** A wildfire glow on one part of the horizon that doesn't match the sunset. Smoke thickening the haze. Dead, leafless trees in summer-shaped stands. A dry riverbed under a bridge.
6. **Surveillance.** Cameras on lamp posts, more and more of them toward the town centre. Small red recording lights. A drone's light pacing the car overhead. Licence-plate readers on gantries.
7. **Isolation and loneliness.** One lit window in a whole apartment block. One TV on a whole street (ties in with the evening cycle's TVs switching off). Only ever one other car on the road, always far ahead, never reached.
8. **Homelessness and displacement.** Tents under an overpass, lit by a single lamp or a small fire. A shopping trolley silhouette. Vans and RVs parked in a long line with curtains drawn and a faint light inside.
9. **Sprawl and car culture.** Endless repeating strip malls and car parks. A highway interchange that loops back on itself. The road as the only thing that is alive.
10. **Nostalgia and loss.** An abandoned drive-in cinema with a blank screen. A diner with half its neon out. Roadside memorial crosses (distinct from the TV aerial bug!) at a bend.
11. **Borders and checkpoints.** A long fence running alongside the road, floodlights, a checkpoint gantry with a booth light, the road narrowing to one lane.
12. **War / conflict at a distance.** Flashes on the horizon with no sound (the app is silent anyway). Searchlights. A convoy of trucks passing the other way with no lights.

**Uncanny and escalating events** (a darker, more narrative layer)

13. **Anomalous creatures (SCP-style).** Original designs, not copies of existing SCP entries. Glimpsed, never explained:
   - a figure too tall and thin, standing still in a field, seen in several fields in a row, always at the same distance;
   - something on all fours crossing the road far ahead, gone by the time the headlights reach it;
   - a shape on a telephone pole crossbar that wasn't there on the last pole;
   - a silhouette that turns its head as you pass.

   The power is in repetition and wrongness of scale. Keep them rare and at the edge of the headlights.
14. **Gunfire.** Seen, not heard (the app is silent): brief muzzle flashes from a treeline or a window, and short additive glows with flicker. Tracers in the sky (thin bright streaks with a slow arc). Pairs naturally with the inner-city theme (1) or the distant-conflict theme (12).
15. **Drones.** Small blinking lights moving in formation, or one pacing the car. A swarm forming a shape against the sky. A drone that stops and hovers when you stop (if pause or slow is ever exposed as an input).
16. **Military helicopter.** A low pass across the road, with rotor blur, a searchlight cone sweeping the ground and the road, and navigation lights. Twin-rotor (transport) or attack-helicopter silhouettes read very differently.
17. **Crashing airliner.** A large silhouette crossing the sky too low, banking, with a fire glow on one engine, descending beyond the horizon. Then, after a delay, a glow and a rising smoke column ahead that the road is heading toward. The strongest image on the list, so handle with care: it can tip from unsettling into exploitative.

18. **Giant ringed planet.** A huge planet low in the sky behind the sunset, its rings a thin ellipse cutting across the sky, half-lit on the sun side with the night side a darker disc against the purple. Played straight, the world is simply different (no comment, everyone drives on). Or it can appear gradually: faint at first, larger or clearer each evening cycle. Sky-layer only; it's at infinity, so it turns with the camera like the sun. Fits the vector style well: a disc, an ellipse ring with the planet's front occluding the back half, and a terminator gradient.
19. **Meteor storm.** Begins as an occasional streak (ordinary shooting stars, once stars exist in the evening cycle), builds into a shower, then a storm: many streaks from one radiant point, some bright fireballs that flare and fragment. At the peak, a few fall beyond the horizon with a delayed glow, or one lands closer and lights the landscape for a moment. Pairs with the evening cycle (later = more meteors) and the escalation arc. Streaks are additive line glows with fading tails, cheap to draw.

These suggest a **narrative arc**: start ordinary, introduce one wrong thing, escalate slowly over the drive or the evening cycle, and possibly reset when the cycle returns to early evening, as if it never happened. This needs moving props in the sky (vehicles currently follow the road only), timed or scripted events (`event AT_TIME` or zone-triggered), and an intensity parameter so a theme can be dialled from barely-there to overt.

**Other countries' versions** (driving side already switches): UK high streets with charity shops and bookmakers, a closed pit head; post-industrial European towns; Soviet-era blocks with most windows dark.

**How it could be built later**

- **Zones as chapters.** A weighted zone sequence (see Landscape) could tell a loose story across a drive.
- **The evening cycle as time passing.** Things change as it gets later: TVs off, sirens on.
- **Rare events.** `rare` spawn rules, once every few km, so a hint stays a hint.
- **Light-only props.** Colour signals that tell the story with no visible geometry, such as the police lights or a fire glow.
- **Theme files.** A scene preset per theme (`include "themes/rust_belt.scene"`) so the message can be chosen or left out.

## Ideas mentioned earlier

- [ ] Gentle camera sway.
