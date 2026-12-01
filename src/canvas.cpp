#include "canvas.h"
#include <numeric>

Canvas::Canvas(SDL_Renderer* r) : r_(r) {
    v_.reserve(65536);
    i_.reserve(196608);
}

void Canvas::setBlend(SDL_BlendMode m) {
    if (m != blend_) {
        flush();
        blend_ = m;
    }
}

void Canvas::flush() {
    if (!i_.empty()) {
        SDL_SetRenderDrawBlendMode(r_, blend_);
        SDL_RenderGeometry(r_, nullptr, v_.data(), int(v_.size()), i_.data(), int(i_.size()));
    }
    v_.clear();
    i_.clear();
}

void Canvas::reserve(size_t verts) {
    if (v_.size() + verts > 60000) flush();
}

int Canvas::vert(Vec2 p, Color c) {
    SDL_Vertex v;
    v.position = {p.x, p.y};
    v.color = {clamp01(c.r), clamp01(c.g), clamp01(c.b), clamp01(c.a)};
    v.tex_coord = {0, 0};
    v_.push_back(v);
    return int(v_.size()) - 1;
}

void Canvas::fillConvex(const Vec2* p, const Color* c, int n) {
    if (n < 3) return;
    reserve(size_t(n));
    int base = vert(p[0], c[0]);
    for (int k = 1; k < n; ++k) vert(p[k], c[k]);
    for (int k = 1; k + 1 < n; ++k) tri(base, base + k, base + k + 1);
}

void Canvas::fillConvex(const Vec2* p, int n, Color c) {
    if (n < 3) return;
    reserve(size_t(n));
    int base = vert(p[0], c);
    for (int k = 1; k < n; ++k) vert(p[k], c);
    for (int k = 1; k + 1 < n; ++k) tri(base, base + k, base + k + 1);
}

void Canvas::fillPolygon(const std::vector<Vec2>& p, Color c) {
    int n = int(p.size());
    if (n < 3) return;
    if (n == 3) { fillConvex(p.data(), 3, c); return; }
    reserve(size_t(n));

    float area = 0;
    for (int k = 0; k < n; ++k) area += cross(p[k], p[(k + 1) % n]);
    bool ccw = area > 0;

    int base = int(v_.size());
    for (auto& q : p) vert(q, c);

    std::vector<int> idx(static_cast<size_t>(n));
    std::iota(idx.begin(), idx.end(), 0);
    auto inside = [](Vec2 q, Vec2 a, Vec2 b, Vec2 d) {
        float c1 = cross(b - a, q - a), c2 = cross(d - b, q - b), c3 = cross(a - d, q - d);
        return (c1 >= 0 && c2 >= 0 && c3 >= 0) || (c1 <= 0 && c2 <= 0 && c3 <= 0);
    };
    int guard = 0;
    while (idx.size() > 3 && guard++ < 4 * n) {
        bool clipped = false;
        size_t m = idx.size();
        for (size_t k = 0; k < m; ++k) {
            int a = idx[(k + m - 1) % m], b = idx[k], d = idx[(k + 1) % m];
            float cr = cross(p[b] - p[a], p[d] - p[b]);
            if (std::fabs(cr) < 1e-6f) {  // collinear: drop vertex
                idx.erase(idx.begin() + std::ptrdiff_t(k));
                clipped = true;
                break;
            }
            if ((cr > 0) != ccw) continue;  // reflex
            bool ear = true;
            for (size_t j = 0; j < m && ear; ++j) {
                int q = idx[j];
                if (q == a || q == b || q == d) continue;
                if (inside(p[q], p[a], p[b], p[d])) ear = false;
            }
            if (!ear) continue;
            tri(base + a, base + b, base + d);
            idx.erase(idx.begin() + std::ptrdiff_t(k));
            clipped = true;
            break;
        }
        if (!clipped) break;  // degenerate input: fan the rest
    }
    for (size_t k = 1; k + 1 < idx.size(); ++k) tri(base + idx[0], base + idx[k], base + idx[k + 1]);
}

void Canvas::stroke(const std::vector<Vec2>& p, const std::vector<float>& widths, Color c, float minWidth) {
    std::vector<Vec2> pts;
    std::vector<float> ws;
    pts.reserve(p.size());
    ws.reserve(p.size());
    for (size_t k = 0; k < p.size(); ++k) {
        if (pts.empty() || length(p[k] - pts.back()) > 0.05f) {
            pts.push_back(p[k]);
            ws.push_back(widths[k]);
        }
    }
    size_t m = pts.size();
    if (m < 2) return;
    reserve(2 * m);

    std::vector<Vec2> dir(m - 1), nrm(m - 1);
    for (size_t k = 0; k + 1 < m; ++k) {
        Vec2 d = pts[k + 1] - pts[k];
        d = d * (1.0f / length(d));
        dir[k] = d;
        nrm[k] = {-d.y, d.x};
    }
    int base = int(v_.size());
    for (size_t k = 0; k < m; ++k) {
        Vec2 off;
        if (k == 0) off = nrm[0];
        else if (k == m - 1) off = nrm[m - 2];
        else {
            Vec2 s = nrm[k - 1] + nrm[k];
            float l = length(s);
            if (l < 1e-4f) off = nrm[k];
            else {
                s = s * (1.0f / l);
                off = s * (1.0f / std::max(dot(s, nrm[k]), 0.35f));  // miter, limited
            }
        }
        float w = ws[k];
        Color col = c;
        if (w < minWidth) {
            col.a *= std::max(w, 0.0f) / minWidth;
            w = minWidth;
        }
        float hw = w * 0.5f;
        Vec2 pc = pts[k];
        if (k == 0) pc = pc - dir[0] * hw;          // square caps
        if (k == m - 1) pc = pc + dir[m - 2] * hw;
        vert(pc + off * hw, col);
        vert(pc - off * hw, col);
    }
    for (size_t k = 0; k + 1 < m; ++k) {
        int a = base + int(2 * k);
        tri(a, a + 1, a + 2);
        tri(a + 1, a + 3, a + 2);
    }
}

void Canvas::glow(Vec2 center, float radius, Color c) {
    static const float kR[] = {0.0f, 0.06f, 0.16f, 0.35f, 0.65f, 1.0f};
    static const float kI[] = {1.0f, 0.8f, 0.42f, 0.16f, 0.04f, 0.0f};
    const int rings = 6, seg = 24;
    reserve(size_t(1 + (rings - 1) * seg));
    int centerIdx = vert(center, withAlpha(c * kI[0], 1));
    int prevStart = -1;
    for (int r = 1; r < rings; ++r) {
        int start = int(v_.size());
        for (int s = 0; s < seg; ++s) {
            float a = 2 * kPi * float(s) / seg;
            vert(center + Vec2{std::cos(a), std::sin(a)} * (radius * kR[r]), withAlpha(c * kI[r], 1));
        }
        for (int s = 0; s < seg; ++s) {
            int s1 = (s + 1) % seg;
            if (r == 1) tri(centerIdx, start + s, start + s1);
            else {
                tri(prevStart + s, start + s, start + s1);
                tri(prevStart + s, start + s1, prevStart + s1);
            }
        }
        prevStart = start;
    }
}

void Canvas::disc(Vec2 center, float radius, Color inner, Color outer, int segments) {
    reserve(size_t(segments + 1));
    int ci = vert(center, inner);
    int start = int(v_.size());
    for (int s = 0; s < segments; ++s) {
        float a = 2 * kPi * float(s) / float(segments);
        vert(center + Vec2{std::cos(a), std::sin(a)} * radius, outer);
    }
    for (int s = 0; s < segments; ++s) tri(ci, start + s, start + (s + 1) % segments);
}

void Canvas::gradientRect(float x0, float y0, float x1, float y1, Color top, Color bottom) {
    Vec2 p[4] = {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}};
    Color c[4] = {top, top, bottom, bottom};
    fillConvex(p, c, 4);
}
