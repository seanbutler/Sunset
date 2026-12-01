#include "world.h"

namespace {

// Local prop frame: x points toward the road, y up, z along the road.
struct Frame {
    Vec3 origin, X, Y, Z;
    Vec3 toWorld(Vec3 l) const { return origin + X * l.x + Y * l.y + Z * l.z; }
    Vec3 dirToWorld(Vec3 d) const { return X * d.x + Y * d.y + Z * d.z; }
};

const Frame kIdentity{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};

Instance transformed(const Instance& in, const Frame& fr) {
    Instance out = in;
    out.center = fr.toWorld(in.center);
    for (auto& s : out.strokes) for (auto& p : s.pts) p = fr.toWorld(p);
    for (auto& s : out.polys) for (auto& p : s.pts) p = fr.toWorld(p);
    for (auto& b : out.boxes)
        for (auto& f : b.faces) {
            for (auto& p : f.q) p = fr.toWorld(p);
            f.center = fr.toWorld(f.center);
            f.normal = fr.dirToWorld(f.normal);
            for (auto& w : f.windows) for (auto& p : w.q) p = fr.toWorld(p);
        }
    for (auto& l : out.lights) {
        l.pos = fr.toWorld(l.pos);
        l.dir = fr.dirToWorld(l.dir);
    }
    for (auto& a : out.anchors) a.second = fr.toWorld(a.second);
    return out;
}

const int kFace[6][4] = {{0, 2, 6, 4}, {1, 5, 7, 3}, {0, 4, 5, 1}, {2, 3, 7, 6}, {0, 1, 3, 2}, {4, 6, 7, 5}};

Vec3 corner(Vec3 mn, Vec3 mx, int i) {
    return {(i & 1) ? mx.x : mn.x, (i & 2) ? mx.y : mn.y, (i & 4) ? mx.z : mn.z};
}

BoxInst makeBox(Vec3 mn, Vec3 mx, const Frame& fr) {
    BoxInst b;
    Vec3 c[8];
    Vec3 center{};
    for (int i = 0; i < 8; ++i) {
        c[i] = fr.toWorld(corner(mn, mx, i));
        center += c[i] * 0.125f;
    }
    for (int f = 0; f < 6; ++f) {
        BoxFace& face = b.faces[f];
        face.center = {};
        for (int k = 0; k < 4; ++k) {
            face.q[k] = c[kFace[f][k]];
            face.center += face.q[k] * 0.25f;
        }
        face.normal = normalize(face.center - center);
    }
    return b;
}

// Grid of lit windows on the four vertical faces of a box.
void addWindows(BoxInst& box, Vec3 mn, Vec3 mx, float rate, Color base, const Frame& fr, EvalCtx& ctx) {
    const float floorH = 3.2f, sill = 1.0f, winH = 1.5f, colSpacing = 2.8f, winW = 1.4f, eps = 0.03f;
    struct Side { int face; bool alongZ; float plane; };
    const Side sides[4] = {{0, true, mn.x - eps}, {1, true, mx.x + eps}, {4, false, mn.z - eps}, {5, false, mx.z + eps}};
    for (const Side& sd : sides) {
        float u0 = sd.alongZ ? mn.z : mn.x, u1 = sd.alongZ ? mx.z : mx.x;
        int cols = int((u1 - u0 - 0.8f) / colSpacing);
        if (cols < 1) continue;
        float margin = (u1 - u0 - float(cols) * colSpacing) * 0.5f;
        for (float y = mn.y + sill; y + winH < mx.y - 0.4f; y += floorH) {
            for (int k = 0; k < cols; ++k) {
                if (ctx.rand01() >= rate) continue;
                float ua = u0 + margin + colSpacing * (float(k) + 0.5f) - winW * 0.5f, ub = ua + winW;
                auto P = [&](float u, float v) {
                    return fr.toWorld(sd.alongZ ? Vec3{sd.plane, v, u} : Vec3{u, v, sd.plane});
                };
                WindowInst w;
                w.q[0] = P(ua, y);
                w.q[1] = P(ub, y);
                w.q[2] = P(ub, y + winH);
                w.q[3] = P(ua, y + winH);
                w.tv = ctx.rand01() < 0.08f;
                w.color = w.tv ? Color{0.45f, 0.6f, 1.0f, 1} : base * (0.55f + 0.55f * ctx.rand01());
                w.phase = ctx.rand01() * 100.0f;
                box.faces[sd.face].windows.push_back(w);
            }
        }
    }
}

void instantiate(const PropDef& def, const Frame& fr, EvalCtx& ctx, Instance& out) {
    float width = 0.1f;
    int lastBox = -1;
    Vec3 lastMn, lastMx;
    for (const PropCmd& c : def.cmds) {
        if (c.chance && ctx.rand01() >= c.chance->eval(ctx)) {
            if (c.kind == CmdKind::Box) lastBox = -1;
            continue;
        }
        switch (c.kind) {
        case CmdKind::Param: ctx.vars[c.name] = c.args[0]->eval(ctx); break;
        case CmdKind::Stroke: width = std::max(0.0f, c.args[0]->eval(ctx)); break;
        case CmdKind::Line: {
            StrokeInst s;
            s.width = width;
            for (auto& p : c.pts) s.pts.push_back(fr.toWorld(p.eval(ctx)));
            out.strokes.push_back(std::move(s));
            break;
        }
        case CmdKind::Curve: {
            std::vector<Vec3> l;
            for (auto& p : c.pts) l.push_back(p.eval(ctx));
            StrokeInst s;
            s.width = width;
            const int kSeg = 14;
            for (int i = 0; i <= kSeg; ++i) {
                float t = float(i) / kSeg;
                Vec3 q = l.size() == 3 ? bezier(l[0], l[1], l[2], t) : bezier(l[0], l[1], l[2], l[3], t);
                s.pts.push_back(fr.toWorld(q));
            }
            out.strokes.push_back(std::move(s));
            break;
        }
        case CmdKind::Box: {
            Vec3 a = c.pts[0].eval(ctx), b = c.pts[1].eval(ctx);
            lastMn = {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)};
            lastMx = {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)};
            out.boxes.push_back(makeBox(lastMn, lastMx, fr));
            lastBox = int(out.boxes.size()) - 1;
            break;
        }
        case CmdKind::Windows:
            if (lastBox >= 0)
                addWindows(out.boxes[size_t(lastBox)], lastMn, lastMx, c.args[0]->eval(ctx), c.color, fr, ctx);
            break;
        case CmdKind::Poly: {
            PolyInst p;
            for (auto& q : c.pts) p.pts.push_back(fr.toWorld(q.eval(ctx)));
            out.polys.push_back(std::move(p));
            break;
        }
        case CmdKind::Cylinder: {  // also cones and frustums: a different end radius
            Vec3 a = c.pts[0].eval(ctx), b = c.pts[1].eval(ctx);
            float r0 = std::max(0.0f, c.args[0]->eval(ctx)), r1 = std::max(0.0f, c.args[1]->eval(ctx));
            int n = std::clamp(int(c.args[2]->eval(ctx)), 3, 32);
            Vec3 axis = b - a;
            if (length(axis) < 1e-5f) break;
            axis = normalize(axis);
            Vec3 u = normalize(cross(axis, std::fabs(axis.y) < 0.9f ? Vec3{0, 1, 0} : Vec3{1, 0, 0}));
            Vec3 v = cross(axis, u);
            std::vector<Vec3> ring0, ring1;
            for (int i = 0; i < n; ++i) {
                float t = 2 * kPi * float(i) / float(n);
                Vec3 d = u * std::cos(t) + v * std::sin(t);
                ring0.push_back(fr.toWorld(a + d * r0));
                ring1.push_back(fr.toWorld(b + d * r1));
            }
            for (int i = 0; i < n; ++i) {
                int j = (i + 1) % n;
                PolyInst side;
                side.pts = {ring0[size_t(i)], ring0[size_t(j)], ring1[size_t(j)], ring1[size_t(i)]};
                out.polys.push_back(std::move(side));
            }
            if (r0 > 0) out.polys.push_back(PolyInst{ring0});
            if (r1 > 0) out.polys.push_back(PolyInst{ring1});
            break;
        }
        case CmdKind::Light: {
            LightInst L;
            L.pos = fr.toWorld(c.pts[0].eval(ctx));
            L.radius = c.args[0]->eval(ctx);
            L.glow = c.args[1]->eval(ctx);
            L.intensity = c.args[2]->eval(ctx);
            L.flicker = c.args[3]->eval(ctx);
            L.color = c.color;
            L.phase = ctx.rand01() * 100.0f;
            if (c.pts.size() > 1) {
                L.directional = true;
                L.dir = normalize(fr.dirToWorld(c.pts[1].eval(ctx)));
            }
            out.lights.push_back(L);
            break;
        }
        case CmdKind::Anchor: out.anchors.push_back({c.name, fr.toWorld(c.pts[0].eval(ctx))}); break;
        }
    }

    // Bounding sphere for depth sorting and culling.
    Vec3 mn{1e9f, 1e9f, 1e9f}, mx{-1e9f, -1e9f, -1e9f};
    auto grow = [&](Vec3 p) {
        mn = {std::min(mn.x, p.x), std::min(mn.y, p.y), std::min(mn.z, p.z)};
        mx = {std::max(mx.x, p.x), std::max(mx.y, p.y), std::max(mx.z, p.z)};
    };
    grow(fr.origin);
    for (auto& s : out.strokes) for (auto& p : s.pts) grow(p);
    for (auto& s : out.polys) for (auto& p : s.pts) grow(p);
    for (auto& b : out.boxes) for (auto& f : b.faces) for (auto& p : f.q) grow(p);
    for (auto& l : out.lights) grow(l.pos);
    out.center = (mn + mx) * 0.5f;
    out.radius = length(mx - mn) * 0.5f + 0.5f;
}

}  // namespace

void World::reset(const SceneDef* scene, const Road* road, float fromS, uint32_t seed) {
    scene_ = scene;
    road_ = road;
    rng_.seed(seed);
    instances.clear();
    wires.clear();
    vehicles.clear();
    movers.clear();
    history_.clear();
    zoneIdx_ = -1;
    zoneEnd_ = spawnedTo_ = fromS;
}

void World::enterZone(int idx, float start) {
    zoneIdx_ = idx;
    const Zone& z = scene_->zones[size_t(idx)];
    EvalCtx ctx;
    ctx.rng = &rng_;
    zoneEnd_ = start + std::max(50.0f, z.length->eval(ctx));
    history_.push_back({start, zoneEnd_, idx});
    rules_.assign(z.rules.size(), RuleState{});
    for (size_t r = 0; r < z.rules.size(); ++r)
        for (int side = 0; side < 2; ++side)
            rules_[r].nextS[side] = start + ctx.rand01() * std::max(1.0f, z.rules[r].every->eval(ctx));
}

void World::update(float carS, float aheadS, float dt) {
    moveVehicles(carS, aheadS, dt);
    const float behind = carS - 40.0f;
    std::erase_if(instances, [&](const Instance& i) { return i.s < behind; });
    std::erase_if(wires, [&](const WireInst& w) { return w.s < behind; });
    std::erase_if(history_, [&](const ZoneSpan& z) { return z.end < behind - 1000.0f; });

    while (scene_ && !scene_->zones.empty() && spawnedTo_ < aheadS) {
        if (spawnedTo_ >= zoneEnd_) enterZone((zoneIdx_ + 1) % int(scene_->zones.size()), zoneEnd_);
        const Zone& z = scene_->zones[size_t(zoneIdx_)];
        float chunkEnd = std::min(aheadS, zoneEnd_);
        for (size_t r = 0; r < z.rules.size(); ++r) {
            const SpawnRule& rule = z.rules[r];
            RuleState& st = rules_[r];
            for (int side = 0; side < 2; ++side) {
                if ((side == 0 && !rule.left) || (side == 1 && !rule.right)) continue;
                while (st.nextS[side] < chunkEnd) {
                    spawnOne(rule, st, side, st.nextS[side]);
                    EvalCtx ctx;
                    ctx.rng = &rng_;
                    st.nextS[side] += std::max(1.0f, rule.every->eval(ctx));
                }
            }
        }
        spawnedTo_ = chunkEnd;
    }

    movers.clear();
    for (const Vehicle& v : vehicles) {
        float dir = v.ahead ? 1.0f : -1.0f;
        RoadSample rs = road_->at(v.s);
        Frame fr{rs.pos + rs.right * v.lateral, rs.right * dir, {0, 1, 0}, rs.tangent * dir};
        movers.push_back(transformed(v.local, fr));
        movers.back().s = v.s;
    }
}

void World::moveVehicles(float carS, float aheadS, float dt) {
    std::erase_if(vehicles, [&](const Vehicle& v) { return v.s < carS - 60.0f || v.s > aheadS + 300.0f; });
    // Simple car-following per direction: slow down when closing on the car in front.
    for (int group = 0; group < 2; ++group) {
        bool ahead = group == 1;
        float dir = ahead ? 1.0f : -1.0f;
        std::vector<Vehicle*> lane;
        for (auto& v : vehicles) if (v.ahead == ahead) lane.push_back(&v);
        std::sort(lane.begin(), lane.end(), [&](Vehicle* a, Vehicle* b) { return a->s * dir > b->s * dir; });
        for (size_t i = 0; i < lane.size(); ++i) {
            Vehicle& v = *lane[i];
            float want = v.cruise;
            if (i > 0) {
                float gap = (lane[i - 1]->s - v.s) * dir;
                if (gap < 35.0f) want = std::max(0.0f, std::min(want, lane[i - 1]->speed - (35.0f - gap) * 0.3f));
            }
            float rate = want < v.speed ? 6.0f : 2.5f;  // brake harder than accelerate
            v.speed += std::clamp(want - v.speed, -rate * dt, rate * dt);
            v.s += dir * v.speed * dt;
        }
    }
}

void World::spawnVehicle(const SpawnRule& rule, float s) {
    EvalCtx ctx;
    ctx.rng = &rng_;
    if (rule.chance && ctx.rand01() >= rule.chance->eval(ctx)) return;
    Vehicle v;
    v.s = s;
    v.ahead = rule.ahead;
    v.lateral = rule.ahead ? scene_->homeLane() : -scene_->homeLane();
    v.cruise = v.speed = std::max(0.0f, rule.speed->eval(ctx));
    ctx.vars["side"] = 0;
    ctx.vars["offset"] = v.lateral;
    ctx.vars["s"] = s;
    instantiate(scene_->props[size_t(rule.prop)], kIdentity, ctx, v.local);
    vehicles.push_back(std::move(v));
}

void World::spawnOne(const SpawnRule& rule, RuleState& st, int side, float s) {
    if (rule.traffic) {
        spawnVehicle(rule, s);
        return;
    }
    EvalCtx ctx;
    ctx.rng = &rng_;
    if (rule.chance && ctx.rand01() >= rule.chance->eval(ctx)) {
        st.hasPrev[side] = false;
        return;
    }
    float sideSign = side == 0 ? -1.0f : 1.0f;
    float offset = rule.offset->eval(ctx);
    RoadSample rs = road_->at(s);
    Vec3 origin = rs.pos + rs.right * (sideSign * offset);

    // Reject spots where another stretch of the road passes closer than intended.
    float reach = std::fabs(offset) * 2.0f + 40.0f;
    for (float t = s - reach; t <= s + reach; t += 2.0f) {
        Vec3 d = road_->at(t).pos - origin;
        if (d.x * d.x + d.z * d.z < offset * offset * 0.81f) {
            st.hasPrev[side] = false;
            return;
        }
    }

    Frame fr{origin, rs.right * -sideSign, {0, 1, 0}, rs.tangent};
    ctx.vars["side"] = sideSign;
    ctx.vars["offset"] = offset;
    ctx.vars["s"] = s;

    Instance inst;
    inst.s = s;
    instantiate(scene_->props[size_t(rule.prop)], fr, ctx, inst);

    if (rule.wireSag && st.hasPrev[side]) {
        for (auto& [name, p] : inst.anchors) {
            for (auto& [pname, pp] : st.prevAnchors[side]) {
                if (pname == name && length(p - pp) < 200.0f) {
                    wires.push_back({pp, p, rule.wireSag->eval(ctx), s});
                    break;
                }
            }
        }
    }
    st.hasPrev[side] = true;
    st.prevAnchors[side] = inst.anchors;
    instances.push_back(std::move(inst));
}

void World::rebase(Vec3 shift) {
    for (auto& in : instances) {
        in.center -= shift;
        for (auto& s : in.strokes) for (auto& p : s.pts) p -= shift;
        for (auto& s : in.polys) for (auto& p : s.pts) p -= shift;
        for (auto& b : in.boxes)
            for (auto& f : b.faces) {
                for (auto& p : f.q) p -= shift;
                f.center -= shift;
                for (auto& w : f.windows) for (auto& p : w.q) p -= shift;
            }
        for (auto& l : in.lights) l.pos -= shift;
        for (auto& a : in.anchors) a.second -= shift;
    }
    for (auto& w : wires) {
        w.a -= shift;
        w.b -= shift;
    }
    for (auto& r : rules_)
        for (auto& side : r.prevAnchors)
            for (auto& a : side) a.second -= shift;
}

const std::string& World::zoneNameAt(float s) const {
    static const std::string none;
    for (auto& z : history_)
        if (s >= z.start && s < z.end) return scene_->zones[size_t(z.idx)].name;
    return none;
}
