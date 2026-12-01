# Coordinate Frames

The codebase uses three main coordinate frame conventions. Understanding these is essential for working with props, vehicles, and world placement.

## World Frame

**Used in:** `Road`, `World`, `Renderer`

The world is a 3D cartesian space where:
- **X axis**: Left/Right (negative = left, positive = right)
- **Y axis**: Up/Down (negative = down, positive = up)
- **Z axis**: Forward/Back along the road (increases ahead of the car)

All positions in `Road::at()`, `Instance::center`, and camera positions use this frame.

## Prop-Local Frame (Road-Attached)

**Used in:** Scene language props, `src/world.cpp` spawn rules

Props are defined in a local frame attached to the road. Relative to a road sample:
- **X axis**: Toward the road (negative = away, positive = closer)
- **Y axis**: Up/Down (same as world)
- **Z axis**: Along the road (direction of travel)

When spawning a prop along the road, the frame is transformed from the road's local coordinates to world coordinates using the road's position, tangent, and right vectors.

**Example:** A building "5m toward the road" has `x = -5` in prop-local frame. The transformer (`transformed()` function in `src/world.cpp`) converts this to world position relative to the road's right vector.

## Vehicle Frame

**Used in:** Vehicle props, `src/main.cpp` car

Vehicles have their own local frame that is recalculated every frame based on their velocity:
- **X axis**: The vehicle's right (perpendicular to direction of travel)
- **Y axis**: Up/Down (same as world)
- **Z axis**: The vehicle's forward (direction of travel)

This allows vehicles to be rendered at their computed position and heading, independent of the road's geometry.

**Note:** Vehicle props are defined in this local frame, so a headlight at `z = 1.8f` is 1.8 m ahead of the vehicle's center.

## Frame Transformations

### Prop spawning (Prop-Local → World)

```cpp
// In Frame struct (world.cpp)
struct Frame {
    Vec3 pos;      // origin in world space
    Vec3 x, y, z;  // local basis vectors in world space
};

// Transform a point from prop-local to world:
Vec3 worldPoint = frame.pos + px * frame.x + py * frame.y + pz * frame.z;
```

### Vehicle placement (Vehicle-Local → World)

```cpp
// In main.cpp, DriveState computes:
Vec3 carFwd = normalize(cs.tangent * speed + cs.right * latVel);
Vec3 carRight = cross(Vec3{0, 1, 0}, carFwd);
Vec3 headPos = cs.pos + cs.right * lane + carFwd * 1.8 + Vec3{0, 0.65f, 0};
```

## Examples

### Building offset from the road

Scene definition:
```
spawn building every 50 offset 20 side both
```

- The road sample has position `cs.pos` and right vector `cs.right`
- "offset 20" means 20 m away from the road in world space
- Internally transformed using prop-local frame with `x = -offset` (away from the road)
- Final world position: `cs.pos + cs.right * offset` (or `cs.pos - cs.right * offset` for the other side)

### Vehicle heading calculation

The car's heading is computed from both the road's direction and the driver's lateral velocity:
```cpp
carFwd = normalize(tangent * speed + right * latVel);
```

This blends the road's forward direction (scaled by speed) with lateral motion, giving a smooth turn-in effect.

## See Also

- `src/world.cpp`: `Frame` struct and `transformed()` function
- `src/main.cpp`: `DriveState` initialization and vehicle transformation
- `src/renderer.cpp`: Camera coordinate transformations
