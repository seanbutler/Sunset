#pragma once
// Live scene contents: prop instances spawned along the road from the zone rules.
#include "road.h"
#include "scene_lang.h"
#include <random>
#include <string>
#include <vector>

struct LightInst {
    Vec3 pos;
    Color color;
    float radius = 10, glow = 1.5f, intensity = 2, flicker = 0, phase = 0;
    Vec3 dir;                  // facing direction, if directional
    bool directional = false;  // glow only visible from in front
};
struct StrokeInst {
    std::vector<Vec3> pts;
    float width = 0.1f;
};
struct PolyInst {
    std::vector<Vec3> pts;
};
struct WindowInst {
    Vec3 q[4];
    Color color;
    bool tv = false;
    float phase = 0;
};
struct BoxFace {
    Vec3 q[4];
    Vec3 center, normal;
    std::vector<WindowInst> windows;
};
struct BoxInst {
    BoxFace faces[6];
};

struct Instance {
    float s = 0;
    Vec3 center;
    float radius = 1;
    std::vector<StrokeInst> strokes;
    std::vector<PolyInst> polys;
    std::vector<BoxInst> boxes;
    std::vector<LightInst> lights;
    std::vector<std::pair<std::string, Vec3>> anchors;
};

struct WireInst {
    Vec3 a, b;
    float sag = 1;
    float s = 0;
};

// A moving car: geometry kept in its local frame (x right, y up, z forward)
// and placed on the road every frame.
struct Vehicle {
    float s = 0, lateral = 0, speed = 20, cruise = 20;
    bool ahead = false;  // travelling our way (true) or oncoming (false)
    Instance local;
};

class World {
public:
    void reset(const SceneDef* scene, const Road* road, float fromS, uint32_t seed);
    void update(float carS, float aheadS, float dt);
    void rebase(Vec3 shift);
    const std::string& zoneNameAt(float s) const;

    std::vector<Instance> instances;
    std::vector<WireInst> wires;
    std::vector<Vehicle> vehicles;
    std::vector<Instance> movers;  // vehicles placed in the world for this frame

private:
    struct RuleState {
        float nextS[2] = {0, 0};
        bool hasPrev[2] = {false, false};
        std::vector<std::pair<std::string, Vec3>> prevAnchors[2];
    };
    struct ZoneSpan {
        float start, end;
        int idx;
    };
    void enterZone(int idx, float start);
    void spawnOne(const SpawnRule& rule, RuleState& st, int side, float s);
    void spawnVehicle(const SpawnRule& rule, float s);
    void moveVehicles(float carS, float aheadS, float dt);

    const SceneDef* scene_ = nullptr;
    const Road* road_ = nullptr;
    std::mt19937 rng_;
    int zoneIdx_ = -1;
    float zoneEnd_ = 0, spawnedTo_ = 0;
    std::vector<RuleState> rules_;
    std::vector<ZoneSpan> history_;
};
