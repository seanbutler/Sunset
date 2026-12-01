#pragma once
#include "vecmath.h"
#include <deque>
#include <random>
#include <vector>

struct RoadSample {
    Vec3 pos;
    Vec3 tangent{0, 0, 1};
    Vec3 right{1, 0, 0};
};

// An endless road: a Catmull-Rom spline through semi-random control points,
// resampled to uniform arc length so everything can be addressed by distance `s`.
class Road {
public:
    static constexpr float kStep = 1.0f;  // metres between arc-length samples

    void reset(uint32_t seed, float heading0);
    void ensure(float sEnd);   // generate road at least up to sEnd
    void prune(float sMin);    // drop samples before sMin
    void rebase(Vec3 shift);   // move the world origin (keeps float precision)
    RoadSample at(float s) const;

    float startS() const { return sBase_; }
    float endS() const { return sBase_ + float(samples_.size() - 1) * kStep; }
    float heading0() const { return heading0_; }

private:
    void addControlPoint();
    void emitSegment();

    std::deque<Vec3> samples_;
    float sBase_ = 0;

    std::vector<Vec3> ctrl_;
    float heading_ = 0, heading0_ = 0;
    int straightLeft_ = 0;
    std::mt19937 rng_;
    Vec3 lastDense_;
    float carry_ = 0;
};
