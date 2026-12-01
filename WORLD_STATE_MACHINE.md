# World and Zone State Machine

This document explains how zones and prop instances are spawned and maintained as the player drives along the road.

## Overview

The `World` class manages all spawned props and vehicles. As the player drives forward, the world maintains:
- **Instances:** Static props (buildings, trees, street lights) along the road
- **Wires:** Power lines and catenary wires between lamp posts
- **Vehicles:** Moving cars and trucks (AI-controlled or player-controlled)

Zones define spawn rules (where and when things appear), and the world keeps these rules in sync with the player's position.

## Zone Spans

The road is divided into repeating zones (e.g., "town" → "outskirts" → "open road" → loop back to "town"). The `World::update()` function tracks which zones are active:

```cpp
struct ZoneSpan {
    float start, end;  // road position range [s_min, s_max)
    int idx;           // which zone definition (0, 1, 2, ...)
};
```

As the player moves forward, `zone_spans_` is recalculated to cover the zone layout from the player's current position ahead for `kSpawnAhead` distance.

## Spawn Rules and RuleState

Each zone contains spawn rules (e.g., "every 50 m spawn a lamp post on both sides at offset 5 m"). For each rule, the `World` maintains a `RuleState`:

```cpp
struct RuleState {
    float nextS[2];  // next spawn position on left (0) and right (1)
    bool hasPrev[2];  // did we just spawn on this side?
    std::vector<std::pair<std::string, Vec3>> prevAnchors[2];  // anchor positions for wires
};
```

### RuleState lifecycle

1. **Initialization:** When a zone becomes active, `nextS[side]` is initialized to the first spawn point in that zone.

2. **Spawning:** When the player reaches `nextS[side]`, an instance is created and `nextS[side]` is advanced by the rule's `every` distance.

3. **Anchors:** Some props (e.g., lamp posts) have named anchors. When a prop is spawned, its anchors are stored in `prevAnchors[side]` so that wires can connect to them.

4. **Wires:** Rules can define wires between consecutive spawns (e.g., power lines). The wire connects from `prevAnchors[side]` on the previous spawn to the current spawn's anchor.

5. **Pruning:** When instances fall behind the player (more than 40 m back), they are removed to free memory.

## Example: Lamp Posts with Wires

Scene definition:
```
zone town length 700..1100
  spawn lamp_post every 36..42 side both offset 5.2 wires 1.1
```

Flow:
1. First lamp post spawns at `s = random(36, 42)` with anchor "lamp"
2. Anchor position stored in `prevAnchors[side]`
3. Next lamp post spawns at `s = prevS + random(36, 42)`
4. Wire created from previous anchor to current anchor with sag 1.1

## Multiple Sides and Bidirectional Traffic

The rule state maintains separate spawn sequences for left (`[0]`) and right (`[1]`) sides:
- Left-side props spawn independently from right-side props
- Oncoming traffic uses the opposite side of the road from the player
- Both sides can be active simultaneously

## State Machine Transitions

```
Player movement (dt)
    ↓
update(carS, aheadS, dt)
    ↓
1. Recalculate zone_spans_ based on carS + lookahead
    ↓
2. For each active zone and rule:
   a. If we've crossed the next spawn point, create an instance
   b. Update nextS[side] to point to the next spawn
   c. Store anchors for wire connections
    ↓
3. Advance vehicles:
   a. Update AI car positions, speeds, lanes
   b. Place Vehicle::local instance at current position/heading
    ↓
4. Prune: Remove instances more than 40 m behind carS
    ↓
5. Rebase: If carS drifts too far from origin (> 4000 m), shift all coordinates
           to keep numbers small and avoid floating-point precision loss
```

## Rebase Operation

As the player drives for extended time, coordinates can grow large. Periodically (every ~4000 m), `rebase()` shifts all positions by `-currentPosition` to reset coordinates around the origin:

```cpp
road.rebase(shift);     // Shift all road samples
world.rebase(shift);    // Shift all instances and vehicles
```

This maintains floating-point precision without changing the logical world state.

## State Maintenance

The `RuleState` for each rule is preserved across zone changes. This means:
- If you revisit a zone, spawns don't repeat at exact same locations
- Once a zone is left, its rule state is kept in memory
- Reloading a scene or new road resets all rule states

## See Also

- `src/world.h`: `RuleState`, `Zone`, `Instance` struct definitions
- `src/world.cpp`: `World::update()`, `RuleState` logic, spawn rule evaluation
- `src/scene_lang.h`: `Zone`, `SpawnRule` class definitions
