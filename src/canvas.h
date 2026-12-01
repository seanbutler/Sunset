#pragma once
#include "vecmath.h"
#include <SDL3/SDL.h>
#include <vector>

// Minimal 2D vector rasterizer on top of SDL_RenderGeometry.
// Everything is triangles with per-vertex colour; batches are flushed on blend change.
class Canvas {
public:
    explicit Canvas(SDL_Renderer* r);

    void setBlend(SDL_BlendMode m);
    void flush();

    void fillConvex(const Vec2* p, const Color* c, int n);
    void fillConvex(const Vec2* p, int n, Color c);
    void fillPolygon(const std::vector<Vec2>& p, Color c);  // any simple polygon (ear clipping)
    // Polyline with per-point width. Strokes thinner than minWidth are drawn at
    // minWidth with proportionally lower alpha, so distant wires fade instead of shimmering.
    void stroke(const std::vector<Vec2>& p, const std::vector<float>& widths, Color c, float minWidth = 1.3f);
    void glow(Vec2 center, float radius, Color c);  // radial falloff; use with additive blend
    void disc(Vec2 center, float radius, Color inner, Color outer, int segments = 40);
    void gradientRect(float x0, float y0, float x1, float y1, Color top, Color bottom);

private:
    void reserve(size_t verts);
    int vert(Vec2 p, Color c);
    void tri(int a, int b, int c) { i_.push_back(a); i_.push_back(b); i_.push_back(c); }

    SDL_Renderer* r_;
    std::vector<SDL_Vertex> v_;
    std::vector<int> i_;
    SDL_BlendMode blend_ = SDL_BLENDMODE_BLEND;
};
