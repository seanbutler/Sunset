#include "renderer.h"
#include <random>

namespace {

constexpr float kDrawDist = 1500.0f;
constexpr float kRoadDist = 950.0f;
constexpr int kMaxClip = 72;
const Color kBlack{0.006f, 0.004f, 0.009f, 1};
const Color kHeadlight{1.0f, 0.93f, 0.8f, 1};
const Color kAmbient{0.22f, 0.13f, 0.24f, 1};

// ---- Fog and atmosphere
constexpr float kFogMaxOpacity = 0.93f;
constexpr float kFogDistance = 400.0f;  // distance at which fog reaches full opacity

// ---- Sun and sky
constexpr float kSunElevation = 0.004f;  // sun elevation angle (radians)
constexpr float kSkyGlowNear = 0.9f;     // close sun glow intensity
constexpr float kSkyGlowNearSpread = 0.004f;  // close sun glow spread
constexpr float kSkyGlowFar = 0.35f;     // distant sun glow intensity
constexpr float kSkyGlowFarSpread = 0.35f;   // distant sun glow spread

// ---- Headlights
constexpr float kHeadlightSpreadBase = 0.9f;   // base spread at car
constexpr float kHeadlightSpreadRate = 0.28f;  // spread per unit distance
constexpr float kHeadlightFalloffDist = 18.0f; // falloff distance
constexpr float kHeadlightSmoothStart = 0.0f;
constexpr float kHeadlightSmoothEnd = 4.0f;
constexpr float kHeadlightIntensity = 2.0f;

// ---- Street lights
constexpr float kStreetLightSearchRadius = 12.0f;

// ---- Windows and lights
constexpr float kTVFlickerMin = 0.6f;
constexpr float kTVFlickerMax = 0.4f;
constexpr float kTVFlickerFreq1 = 9.0f;
constexpr float kTVFlickerFreq2 = 2.3f;
constexpr float kWindowFogBlend = 0.6f;

// ---- Instance lights (glows)
constexpr float kLightDistanceFalloff = 2500.0f;
constexpr float kLightFacingMin = -0.15f;
constexpr float kLightFacingMax = 0.6f;
constexpr float kLightIntensityThreshold = 0.01f;
constexpr float kLightRadiusMin = 6.0f;
constexpr float kLightRadiusScale = 1.6f;
constexpr float kLightHaloScale = 3.5f;
constexpr float kLightHaloIntensity = 0.06f;
constexpr float kLightHaloMax = 0.3f;
constexpr float kLightGlowIntensity = 0.4f;
constexpr float kLightGlowMax = 1.0f;
constexpr float kLightHighlightScale = 0.12f;
constexpr float kLightHighlightMin = 2.2f;
constexpr float kLightHighlightIntensity = 0.5f;

// Sutherland-Hodgman against the near plane, in view space.
int clipNear(const Vec3* in, const Color* cin, int n, float nz, Vec3* out, Color* cout) {
    int m = 0;
    for (int i = 0; i < n && m < kMaxClip - 1; ++i) {
        Vec3 a = in[i], b = in[(i + 1) % n];
        bool ain = a.z >= nz, bin = b.z >= nz;
        if (ain) {
            out[m] = a;
            cout[m++] = cin[i];
        }
        if (ain != bin) {
            float t = (nz - a.z) / (b.z - a.z);
            out[m] = lerp(a, b, t);
            cout[m++] = lerp(cin[i], cin[(i + 1) % n], t);
        }
    }
    return m;
}

}  // namespace

SceneRenderer::SceneRenderer() {
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> U(0, 1);
    for (int i = 0; i < 700; ++i) {
        float az = U(rng) * 2 * kPi;
        float el = 0.04f + 1.4f * std::pow(U(rng), 0.8f);
        Star s;
        s.dir = {std::sin(az) * std::cos(el), std::sin(el), std::cos(az) * std::cos(el)};
        s.mag = 0.25f + 0.75f * std::pow(U(rng), 3.0f);
        s.phase = U(rng) * 100;
        s.rate = 1.5f + 4 * U(rng);
        stars_.push_back(s);
    }
}

float SceneRenderer::fog(float z) const { return kFogMaxOpacity * clamp01(1.0f - std::exp(-std::max(z, 0.0f) / kFogDistance)); }

Color SceneRenderer::silhouette(float z) const { return lerp(kBlack, scene_->haze, fog(z)); }

float SceneRenderer::flicker(const LightInst& L) const {
    float t = drive_->time;
    float wob = 0.5f + 0.5f * std::sin(t * 17.0f + L.phase) * std::sin(t * 5.3f + 2.0f * L.phase);
    return L.intensity * (1.0f - L.flicker * wob);
}

Vec3 SceneRenderer::sunDir() const {
    return {std::sin(sunAz_) * std::cos(kSunElevation), std::sin(kSunElevation), std::cos(sunAz_) * std::cos(kSunElevation)};
}

Color SceneRenderer::skyColor(Vec3 dir) const {
    static const float stops[5] = {0.0f, 0.05f, 0.17f, 0.45f, 1.3f};
    const Color* sky = scene_->sky;
    float el = std::asin(std::clamp(dir.y, -1.0f, 1.0f));
    float e = std::max(el, 0.0f);
    Color base = sky[4];
    for (int i = 0; i < 4; ++i) {
        if (e < stops[i + 1]) {
            base = lerp(sky[i], sky[i + 1], smoothstep(stops[i], stops[i + 1], e));
            break;
        }
    }
    float a = std::acos(std::clamp(dot(dir, sunDir()), -1.0f, 1.0f));
    float glow = kSkyGlowNear * std::exp(-a * a / kSkyGlowNearSpread) + kSkyGlowFar * std::exp(-a / kSkyGlowFarSpread) * (1.0f - smoothstep(0.0f, 0.5f, e));
    return base + scene_->sun * glow;
}

Color SceneRenderer::lightAt(Vec3 p) const {
    Color E = kAmbient;
    // Headlights: a widening cone from the front of the car.
    Vec3 d = p - drive_->headPos;
    float along = dot(d, drive_->carFwd), lat = dot(d, drive_->carRight);
    if (along > 0) {
        float spread = kHeadlightSpreadBase + along * kHeadlightSpreadRate;
        float f = std::exp(-(lat * lat) / (spread * spread)) / (1.0f + (along / kHeadlightFalloffDist) * (along / kHeadlightFalloffDist)) *
                  smoothstep(kHeadlightSmoothStart, kHeadlightSmoothEnd, along);
        E = E + kHeadlight * (kHeadlightIntensity * f);
    }
    for (const ActiveLight& L : lights_) {
        float dx = p.x - L.pos.x, dz = p.z - L.pos.z;
        float q = (dx * dx + dz * dz) * L.invR2;
        if (q < kStreetLightSearchRadius) E = E + L.color * std::exp(-q);
    }
    return E;
}

Color SceneRenderer::shade(Vec3 p, float viewZ, float albedo, float roadness) const {
    Color E = lightAt(p);
    Color c{1 - std::exp(-albedo * E.r * 2.4f), 1 - std::exp(-albedo * E.g * 2.4f), 1 - std::exp(-albedo * E.b * 2.4f), 1};
    // Faint sheen of the sky on distant asphalt, so the road reads toward the horizon.
    c = c + scene_->sky[0] * (0.10f * roadness * smoothstep(30.0f, 450.0f, viewZ));
    return lerp(c, scene_->haze, fog(viewZ));
}

void SceneRenderer::render(Canvas& cv, const Camera& cam, const SceneDef& scene, const Road& road, const World& world,
                           const DriveState& drive) {
    cam_ = &cam;
    scene_ = &scene;
    drive_ = &drive;
    sunAz_ = road.heading0();

    lights_.clear();
    auto gather = [&](const std::vector<Instance>& list) {
        for (const Instance& in : list) {
            if (in.s < drive.carS - 40 || in.s > drive.carS + 500) continue;
            for (const LightInst& L : in.lights) {
                if (L.radius <= 0) continue;
                float r = L.radius * 0.55f;
                lights_.push_back({L.pos, L.color * flicker(L), 1.0f / (r * r)});
            }
        }
    };
    gather(world.instances);
    gather(world.movers);

    cv.setBlend(SDL_BLENDMODE_BLEND);
    drawSky(cv);
    drawRoad(cv, road);
    drawItems(cv, world);
    cv.flush();
}

void SceneRenderer::drawSky(Canvas& cv) {
    const Camera& c = *cam_;
    const int cols = 32, rows = 40;
    std::vector<Vec2> pos(size_t((cols + 1) * (rows + 1)));
    std::vector<Color> col(pos.size());
    for (int j = 0; j <= rows; ++j) {
        float y = (c.cy + 4.0f) - (c.cy + 6.0f) * std::pow(float(j) / rows, 1.7f);
        for (int i = 0; i <= cols; ++i) {
            float x = c.width * float(i) / cols;
            Vec3 dir = normalize(c.viewDirToWorld({(x - c.cx) / c.focal, (c.cy - y) / c.focal, 1.0f}));
            pos[size_t(j * (cols + 1) + i)] = {x, y};
            col[size_t(j * (cols + 1) + i)] = skyColor(dir);
        }
    }
    for (int j = 0; j < rows; ++j)
        for (int i = 0; i < cols; ++i) {
            size_t a = size_t(j * (cols + 1) + i), b = a + 1, d = a + size_t(cols + 1), e = d + 1;
            Vec2 p[4] = {pos[a], pos[b], pos[e], pos[d]};
            Color k[4] = {col[a], col[b], col[e], col[d]};
            cv.fillConvex(p, k, 4);
        }

    // Stars, fading in as the sky darkens overhead.
    cv.setBlend(SDL_BLENDMODE_ADD);
    for (const Star& s : stars_) {
        Vec3 v = c.dirToView(s.dir);
        if (v.z < 0.05f) continue;
        Vec2 p = c.project(v);
        if (p.x < 0 || p.x > c.width || p.y < 0 || p.y > c.cy) continue;
        float b = s.mag * smoothstep(0.08f, 0.5f, s.dir.y) * (0.7f + 0.3f * std::sin(drive_->time * s.rate + s.phase));
        if (b < 0.02f) continue;
        float r = 1.1f;
        Vec2 q[4] = {{p.x - r, p.y - r}, {p.x + r, p.y - r}, {p.x + r, p.y + r}, {p.x - r, p.y + r}};
        cv.fillConvex(q, 4, Color{0.85f, 0.9f, 1.0f, 1} * b);
    }

    // Sun disc, half-sunk: the ground drawn next covers the lower part.
    Vec3 sv = c.dirToView(sunDir());
    if (sv.z > 0.05f) {
        Vec2 p = c.project(sv);
        float r = c.focal * std::tan(scene_->sunSize * 0.5f * kPi / 180.0f);
        cv.glow(p, r * 7.0f, scene_->sun * 0.35f);
        cv.setBlend(SDL_BLENDMODE_BLEND);
        cv.disc(p, r, lerp(scene_->sun, Color{1, 1, 0.92f, 1}, 0.6f), scene_->sun);
    }
    cv.setBlend(SDL_BLENDMODE_BLEND);

    // Flat ground to the horizon.
    cv.gradientRect(0, c.cy, c.width, c.height, scene_->haze, kBlack);
}

void SceneRenderer::fillWorld(Canvas& cv, const Vec3* pts, const Color* cols, int n) {
    Vec3 v[kMaxClip], cv3[kMaxClip];
    Color c[kMaxClip], cc[kMaxClip];
    n = std::min(n, kMaxClip / 2);
    bool anyBehind = false;
    for (int i = 0; i < n; ++i) {
        v[i] = cam_->toView(pts[i]);
        c[i] = cols[i];
        anyBehind |= v[i].z < cam_->nearZ;
    }
    const Vec3* src = v;
    const Color* srcC = c;
    if (anyBehind) {
        n = clipNear(v, c, n, cam_->nearZ, cv3, cc);
        src = cv3;
        srcC = cc;
    }
    if (n < 3) return;
    Vec2 p[kMaxClip];
    for (int i = 0; i < n; ++i) p[i] = cam_->project(src[i]);
    cv.fillConvex(p, srcC, n);
}

void SceneRenderer::fillWorldPolygon(Canvas& cv, const std::vector<Vec3>& pts, Color col) {
    Vec3 v[kMaxClip], out[kMaxClip];
    Color c[kMaxClip], cc[kMaxClip];
    int n = std::min(int(pts.size()), kMaxClip / 2);
    for (int i = 0; i < n; ++i) {
        v[i] = cam_->toView(pts[size_t(i)]);
        c[i] = col;
    }
    n = clipNear(v, c, n, cam_->nearZ, out, cc);
    if (n < 3) return;
    std::vector<Vec2> p(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) p[size_t(i)] = cam_->project(out[i]);
    cv.fillPolygon(p, col);
}

void SceneRenderer::strokeWorld(Canvas& cv, const std::vector<Vec3>& pts, float width, Color col) {
    const Camera& c = *cam_;
    std::vector<Vec2> run;
    std::vector<float> ws;
    auto push = [&](Vec3 v) {
        run.push_back(c.project(v));
        ws.push_back(width * c.focal / v.z);
    };
    auto flushRun = [&] {
        if (run.size() >= 2) cv.stroke(run, ws, col);
        run.clear();
        ws.clear();
    };
    if (pts.empty()) return;
    Vec3 prev = c.toView(pts[0]);
    bool prevIn = prev.z > c.nearZ;
    if (prevIn) push(prev);
    for (size_t i = 1; i < pts.size(); ++i) {
        Vec3 cur = c.toView(pts[i]);
        bool curIn = cur.z > c.nearZ;
        if (prevIn != curIn) {
            float t = (c.nearZ - prev.z) / (cur.z - prev.z);
            Vec3 x = lerp(prev, cur, t);
            x.z = c.nearZ + 1e-4f;
            push(x);
            if (prevIn) flushRun();
        }
        if (curIn) push(cur);
        prev = cur;
        prevIn = curIn;
    }
    flushRun();
}

void SceneRenderer::drawRoad(Canvas& cv, const Road& road) {
    const float W = scene_->roadWidth, S = scene_->shoulder;
    const float xs[] = {-W / 2 - S, -W / 2 - S * 0.45f, -W / 2, -W * 0.375f, -W * 0.25f, -W * 0.125f, 0,
                        W * 0.125f, W * 0.25f, W * 0.375f, W / 2, W / 2 + S * 0.45f, W / 2 + S};
    const int nc = 13;
    auto albedo = [&](int c) { return (c <= 1 || c >= nc - 2) ? 0.04f : 0.10f; };
    auto roadness = [&](int c) { return (c <= 1 || c >= nc - 2) ? 0.0f : 1.0f; };
    auto alpha = [&](int c) { return (c == 0 || c == nc - 1) ? 0.0f : 1.0f; };

    const float carS = drive_->carS;
    std::vector<float> rows;
    for (float s = carS - 2.0f; s < carS + kRoadDist;) {
        rows.push_back(s);
        float d = s - carS;
        s += std::clamp(0.35f + d * 0.035f, 0.35f, 25.0f);
    }
    size_t nr = rows.size();
    std::vector<RoadSample> rs(nr);
    std::vector<Vec3> wp(nr * nc);
    std::vector<Color> col(nr * nc);
    for (size_t r = 0; r < nr; ++r) {
        rs[r] = road.at(rows[r]);
        for (int c = 0; c < nc; ++c) {
            Vec3 p = rs[r].pos + rs[r].right * xs[c];
            float z = cam_->toView(p).z;
            wp[r * nc + size_t(c)] = p;
            col[r * nc + size_t(c)] = withAlpha(shade(p, z, albedo(c), roadness(c)), alpha(c));
        }
    }
    for (size_t r = nr - 1; r-- > 0;)
        for (int c = 0; c + 1 < nc; ++c) {
            size_t a = r * nc + size_t(c), b = a + 1, d = a + nc, e = d + 1;
            Vec3 q[4] = {wp[a], wp[b], wp[e], wp[d]};
            Color k[4] = {col[a], col[b], col[e], col[d]};
            fillWorld(cv, q, k, 4);
        }

    // Markings: solid edge lines and a dashed centre line, lit like the asphalt.
    auto markQuad = [&](float s0, float s1, float x0, float x1) {
        RoadSample a = road.at(s0), b = road.at(s1);
        Vec3 q[4] = {a.pos + a.right * x0, a.pos + a.right * x1, b.pos + b.right * x1, b.pos + b.right * x0};
        Color k[4];
        for (int i = 0; i < 4; ++i) {
            float z = cam_->toView(q[i]).z;
            k[i] = withAlpha(shade(q[i], z, 0.45f, 0.3f), smoothstep(420.0f, 220.0f, z));
        }
        fillWorld(cv, q, k, 4);
    };
    for (float e : {-W / 2 + 0.3f, W / 2 - 0.3f})
        for (size_t r = 0; r + 1 < nr && rows[r] < carS + 420; ++r) markQuad(rows[r], rows[r + 1], e - 0.075f, e + 0.075f);
    for (float s0 = std::ceil((carS - 3) / 12.0f) * 12.0f; s0 < carS + 420; s0 += 12.0f) {
        markQuad(s0, s0 + 1.5f, -0.06f, 0.06f);
        markQuad(s0 + 1.5f, s0 + 3.0f, -0.06f, 0.06f);
    }
}

void SceneRenderer::drawItems(Canvas& cv, const World& world) {
    struct Item {
        float z;
        int kind;
        size_t idx;
    };
    const Camera& c = *cam_;
    float tanX = (c.width * 0.5f) / c.focal * 1.3f;
    std::vector<Item> items;
    auto visible = [&](Vec3 v, float radius) {
        if (v.z + radius < c.nearZ || v.z - radius > kDrawDist) return false;
        return std::fabs(v.x) - radius < (std::max(v.z, 0.0f) + radius) * tanX;
    };
    for (size_t i = 0; i < world.instances.size(); ++i) {
        const Instance& in = world.instances[i];
        Vec3 v = c.toView(in.center);
        if (visible(v, in.radius)) items.push_back({v.z, 0, i});
    }
    for (size_t i = 0; i < world.movers.size(); ++i) {
        const Instance& in = world.movers[i];
        Vec3 v = c.toView(in.center);
        if (visible(v, in.radius)) items.push_back({v.z, 2, i});
    }
    for (size_t i = 0; i < world.wires.size(); ++i) {
        const WireInst& w = world.wires[i];
        Vec3 v = c.toView((w.a + w.b) * 0.5f);
        if (visible(v, length(w.b - w.a) * 0.5f + 2)) items.push_back({v.z, 1, i});
    }
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.z > b.z; });

    for (const Item& it : items) {
        if (it.kind == 0) {
            drawInstance(cv, world.instances[it.idx], it.z);
        } else if (it.kind == 2) {
            drawInstance(cv, world.movers[it.idx], it.z);
        } else {
            const WireInst& w = world.wires[it.idx];
            std::vector<Vec3> pts;
            const int kSeg = 18;
            for (int i = 0; i <= kSeg; ++i) {
                float t = float(i) / kSeg;
                Vec3 p = lerp(w.a, w.b, t);
                p.y -= w.sag * 4.0f * t * (1 - t);
                pts.push_back(p);
            }
            strokeWorld(cv, pts, 0.03f, silhouette(it.z));
        }
    }
}

void SceneRenderer::drawInstance(Canvas& cv, const Instance& in, float z) {
    drawInstanceSilhouette(cv, in, z);
    drawInstanceLights(cv, in, z);
}

void SceneRenderer::drawInstanceSilhouette(Canvas& cv, const Instance& in, float z) {
    const Camera& c = *cam_;
    Color sil = silhouette(z);
    float t = drive_->time;
    for (const BoxInst& b : in.boxes) {
        for (const BoxFace& f : b.faces) {
            if (dot(c.pos - f.center, f.normal) <= 0) continue;  // back face
            Color k[4] = {sil, sil, sil, sil};
            fillWorld(cv, f.q, k, 4);
            for (const WindowInst& w : f.windows) {
                Color wc = w.color;
                if (w.tv) wc = wc * (kTVFlickerMin + kTVFlickerMax * std::sin(t * kTVFlickerFreq1 + w.phase) * std::sin(t * kTVFlickerFreq2 + w.phase));
                wc = lerp(wc, scene_->haze, fog(z) * kWindowFogBlend);
                Color wk[4] = {wc, wc, wc, wc};
                fillWorld(cv, w.q, wk, 4);
            }
        }
    }
    for (const PolyInst& p : in.polys) fillWorldPolygon(cv, p.pts, sil);
    for (const StrokeInst& s : in.strokes) strokeWorld(cv, s.pts, s.width, sil);
}

void SceneRenderer::drawInstanceLights(Canvas& cv, const Instance& in, float z) {
    if (in.lights.empty()) return;
    const Camera& c = *cam_;
    cv.setBlend(SDL_BLENDMODE_ADD);
    for (const LightInst& L : in.lights) {
        if (L.glow <= 0) continue;  // road-light only
        Vec3 v = c.toView(L.pos);
        if (v.z < 0.5f) continue;
        Vec2 p = c.project(v);
        float I = flicker(L) * std::exp(-v.z / kLightDistanceFalloff);
        float facing = 1.0f;
        if (L.directional) facing = smoothstep(kLightFacingMin, kLightFacingMax, dot(L.dir, normalize(c.pos - L.pos)));
        I *= facing;
        if (I <= kLightIntensityThreshold) continue;
        float R = std::max(L.glow * kLightRadiusScale * c.focal / v.z, kLightRadiusMin);
        if (L.directional) cv.glow(p, R * kLightHaloScale, L.color * std::min(kLightHaloMax, kLightHaloIntensity * I));  // glare halo
        cv.glow(p, R, L.color * std::min(kLightGlowMax, kLightGlowIntensity * I));
        cv.glow(p, std::max(R * kLightHighlightScale, kLightHighlightMin), Color{1, 0.95f, 0.85f, 1} * std::min(kLightGlowMax, kLightHighlightIntensity * I));
    }
    cv.setBlend(SDL_BLENDMODE_BLEND);
}
