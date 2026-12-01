#pragma once
#include "camera.h"
#include "canvas.h"
#include "road.h"
#include "scene_lang.h"
#include "world.h"
#include <vector>

struct DriveState {
    float carS = 0;
    float time = 0;
    Vec3 headPos;  // headlight origin (front of car)
    Vec3 carFwd{0, 0, 1}, carRight{1, 0, 0};
};

class SceneRenderer {
public:
    SceneRenderer();
    void render(Canvas& cv, const Camera& cam, const SceneDef& scene, const Road& road, const World& world,
                const DriveState& drive);

private:
    struct Star {
        Vec3 dir;
        float mag, phase, rate;
    };
    struct ActiveLight {
        Vec3 pos;
        Color color;  // colour * current intensity
        float invR2;
    };

    void drawSky(Canvas& cv);
    void drawRoad(Canvas& cv, const Road& road);
    void drawItems(Canvas& cv, const World& world);
    void drawInstance(Canvas& cv, const Instance& in, float z);

    void drawInstanceSilhouette(Canvas& cv, const Instance& in, float z);
    void drawInstanceLights(Canvas& cv, const Instance& in, float z);

    void fillWorld(Canvas& cv, const Vec3* pts, const Color* cols, int n);
    void fillWorldPolygon(Canvas& cv, const std::vector<Vec3>& pts, Color c);
    void strokeWorld(Canvas& cv, const std::vector<Vec3>& pts, float width, Color c);

    Color skyColor(Vec3 dir) const;
    Color lightAt(Vec3 p) const;
    Color shade(Vec3 p, float viewZ, float albedo, float roadness) const;
    float fog(float z) const;
    Color silhouette(float z) const;
    float flicker(const LightInst& L) const;
    Vec3 sunDir() const;

    std::vector<Star> stars_;
    std::vector<ActiveLight> lights_;
    const Camera* cam_ = nullptr;
    const SceneDef* scene_ = nullptr;
    const DriveState* drive_ = nullptr;
    float sunAz_ = 0;
};
