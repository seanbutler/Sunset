#pragma once
#include "vecmath.h"

// Pinhole camera. World is y-up; view space is x right, y up, z forward.
struct Camera {
    Vec3 pos;
    Vec3 fwd{0, 0, 1}, right{1, 0, 0}, up{0, 1, 0};
    float focal = 1000;      // pixels
    float cx = 0, cy = 0;    // principal point (cy is the horizon line while fwd is level)
    float width = 0, height = 0;
    float nearZ = 0.1f;

    void setForward(Vec3 f) {
        fwd = normalize(f);
        right = normalize(cross(Vec3{0, 1, 0}, fwd), {1, 0, 0});
        up = cross(fwd, right);
    }
    Vec3 toView(Vec3 p) const {
        Vec3 d = p - pos;
        return {dot(d, right), dot(d, up), dot(d, fwd)};
    }
    Vec3 dirToView(Vec3 d) const { return {dot(d, right), dot(d, up), dot(d, fwd)}; }
    Vec3 viewDirToWorld(Vec3 v) const { return right * v.x + up * v.y + fwd * v.z; }
    Vec2 project(Vec3 v) const { return {cx + focal * v.x / v.z, cy - focal * v.y / v.z}; }
};
