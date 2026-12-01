#pragma once
// The scene description language: prop definitions (what things look like, as
// 3D splines/shapes in a local frame) and zones of spawn rules (where they go).
#include "vecmath.h"
#include <memory>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

struct EvalCtx {
    std::mt19937* rng = nullptr;
    std::unordered_map<std::string, float> vars;
    float rand01() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(*rng); }
};

struct Expr;
using ExprP = std::shared_ptr<const Expr>;
struct Expr {
    enum class K { Num, Var, Rand, Neg, Add, Sub, Mul, Div, Min, Max, Abs };
    K k = K::Num;
    float v = 0;
    std::string name;
    ExprP a, b;
    float eval(EvalCtx& c) const;
};
ExprP numExpr(float v);

struct PointExpr {
    ExprP x, y, z;
    Vec3 eval(EvalCtx& c) const {
        float px = x->eval(c), py = y->eval(c), pz = z->eval(c);
        return {px, py, pz};
    }
};

enum class CmdKind { Param, Stroke, Line, Curve, Box, Windows, Poly, Light, Anchor, Cylinder };

struct PropCmd {
    CmdKind kind{};
    ExprP chance;               // "maybe P" prefix, may be null
    std::string name;           // param / anchor name
    std::vector<ExprP> args;    // scalar arguments
    std::vector<PointExpr> pts; // point arguments
    Color color;
};

struct PropDef {
    std::string name;
    std::vector<PropCmd> cmds;
};

struct SpawnRule {
    std::string propName;
    int prop = -1;
    ExprP every, offset, chance, wireSag;
    bool left = true, right = true;
    // traffic rules spawn moving vehicles instead of scenery
    bool traffic = false, ahead = false;
    ExprP speed;
};

struct Zone {
    std::string name;
    ExprP length;
    std::vector<SpawnRule> rules;
};

struct SceneDef {
    std::vector<PropDef> props;
    std::vector<Zone> zones;

    float roadWidth = 7.4f, lane = 1.9f, shoulder = 3.0f;  // lane: centreline to lane centre
    bool driveLeft = true;
    float homeLane() const { return driveLeft ? -lane : lane; }  // our lane's lateral offset
    float speed = 24.0f;
    bool hasSeed = false;
    uint32_t seed = 0;

    // horizon -> zenith
    Color sky[5] = {hexColor(0xff8a3d), hexColor(0xf25c54), hexColor(0x8e3b74), hexColor(0x2a1846),
                    hexColor(0x0a0716)};
    Color haze = hexColor(0x2b1530);
    Color sun = hexColor(0xffd27a);
    float sunSize = 2.0f;  // degrees, diameter

    std::vector<std::string> files;  // every file read, for hot reload
};

// Parses `path` (and its includes). On failure returns false and sets `error`
// to "file:line: message"; `out` is left untouched.
bool loadScene(const std::string& path, SceneDef& out, std::string& error);
