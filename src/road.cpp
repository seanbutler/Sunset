#include "road.h"

namespace {
Vec3 headingDir(float h) { return {std::sin(h), 0, std::cos(h)}; }
}

void Road::reset(uint32_t seed, float heading0) {
    rng_.seed(seed);
    samples_.clear();
    ctrl_.clear();
    sBase_ = 0;
    heading_ = heading0_ = heading0;
    straightLeft_ = 3;  // start on a straight
    carry_ = 0;

    ctrl_.push_back(headingDir(heading_) * -60.0f);
    ctrl_.push_back({0, 0, 0});
    addControlPoint();
    addControlPoint();
    samples_.push_back(ctrl_[1]);
    lastDense_ = ctrl_[1];
    emitSegment();
}

void Road::addControlPoint() {
    std::uniform_real_distribution<float> U(0.0f, 1.0f);
    std::normal_distribution<float> N(0.0f, 1.0f);
    float dh = 0;
    if (straightLeft_ > 0) {
        --straightLeft_;
    } else {
        if (U(rng_) < 0.15f) straightLeft_ = 2 + int(rng_() % 4);
        // Mean-reverting random walk: wander, but keep heading roughly into the sunset.
        dh = -0.2f * (heading_ - heading0_) + 0.28f * N(rng_);
        dh = std::clamp(dh, -0.5f, 0.5f);
    }
    heading_ += dh;
    float len = 45.0f + 50.0f * U(rng_);
    ctrl_.push_back(ctrl_.back() + headingDir(heading_) * len);
}

// Tessellate the newest complete spline span (between ctrl[n-3] and ctrl[n-2])
// and emit uniform arc-length samples from it.
void Road::emitSegment() {
    size_t n = ctrl_.size();
    Vec3 p0 = ctrl_[n - 4], p1 = ctrl_[n - 3], p2 = ctrl_[n - 2], p3 = ctrl_[n - 1];
    const int kSub = 96;
    for (int i = 1; i <= kSub; ++i) {
        Vec3 q = catmullRom(p0, p1, p2, p3, float(i) / kSub);
        float dist = length(q - lastDense_);
        while (carry_ + dist >= kStep) {
            float t = (kStep - carry_) / dist;
            Vec3 np = lerp(lastDense_, q, t);
            samples_.push_back(np);
            lastDense_ = np;
            dist = length(q - lastDense_);
            carry_ = 0;
        }
        carry_ += dist;
        lastDense_ = q;
    }
}

void Road::ensure(float sEnd) {
    while (endS() < sEnd) {
        addControlPoint();
        emitSegment();
        if (ctrl_.size() > 4) ctrl_.erase(ctrl_.begin());
    }
}

void Road::prune(float sMin) {
    while (samples_.size() > 4 && sBase_ + kStep < sMin) {
        samples_.pop_front();
        sBase_ += kStep;
    }
}

void Road::rebase(Vec3 shift) {
    for (auto& p : samples_) p -= shift;
    for (auto& p : ctrl_) p -= shift;
    lastDense_ -= shift;
}

RoadSample Road::at(float s) const {
    RoadSample r;
    size_t n = samples_.size();
    if (n < 3) return r;
    float f = std::clamp((s - sBase_) / kStep, 0.0f, float(n - 1) - 0.001f);
    size_t i = size_t(f);
    float t = f - float(i);
    auto tan = [&](size_t k) {
        size_t a = k > 0 ? k - 1 : 0, b = std::min(k + 1, n - 1);
        return normalize(samples_[b] - samples_[a]);
    };
    r.pos = lerp(samples_[i], samples_[i + 1], t);
    r.tangent = normalize(lerp(tan(i), tan(i + 1), t));
    r.right = normalize(cross(Vec3{0, 1, 0}, r.tangent), {1, 0, 0});
    return r;
}
