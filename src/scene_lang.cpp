#include "scene_lang.h"
#include <cctype>
#include <filesystem>
#include <fstream>
#include <set>
#include <unordered_set>

namespace fs = std::filesystem;

// ---------------------------------------------------------------- expressions

float Expr::eval(EvalCtx& c) const {
    switch (k) {
    case K::Num: return v;
    case K::Var: {
        auto it = c.vars.find(name);
        return it == c.vars.end() ? 0.0f : it->second;
    }
    case K::Rand: {
        float lo = a->eval(c), hi = b->eval(c);
        return lo + (hi - lo) * c.rand01();
    }
    case K::Neg: return -a->eval(c);
    case K::Add: return a->eval(c) + b->eval(c);
    case K::Sub: return a->eval(c) - b->eval(c);
    case K::Mul: return a->eval(c) * b->eval(c);
    case K::Div: {
        float n = a->eval(c), d = b->eval(c);
        return d != 0 ? n / d : 0.0f;
    }
    case K::Min: return std::min(a->eval(c), b->eval(c));
    case K::Max: return std::max(a->eval(c), b->eval(c));
    case K::Abs: return std::fabs(a->eval(c));
    }
    return 0;
}

ExprP numExpr(float v) {
    auto e = std::make_shared<Expr>();
    e->v = v;
    return e;
}

namespace {

ExprP mk(Expr::K k, ExprP a, ExprP b = nullptr) {
    auto e = std::make_shared<Expr>();
    e->k = k;
    e->a = std::move(a);
    e->b = std::move(b);
    return e;
}

struct ParseError {
    std::string msg;
    bool located = false;
};

// ---------------------------------------------------------------- lexer

enum class T { Ident, Num, Color, Str, LP, RP, Comma, Plus, Minus, Star, Slash, DotDot, End };
struct Tok {
    T t = T::End;
    std::string s;
    float v = 0;
    Color c;
};

bool isIdentChar(char c) { return std::isalnum((unsigned char)c) || c == '_'; }

std::vector<Tok> lex(const std::string& line) {
    std::vector<Tok> out;
    size_t i = 0, n = line.size();
    while (i < n) {
        char c = line[i];
        if (std::isspace((unsigned char)c)) { ++i; continue; }
        if (c == '/' && i + 1 < n && line[i + 1] == '/') break;  // comment
        if (c == '#') {
            size_t j = i + 1;
            while (j < n && std::isxdigit((unsigned char)line[j])) ++j;
            size_t len = j - i - 1;
            if (len == 6 && (j >= n || !isIdentChar(line[j]))) {
                Tok t{T::Color, line.substr(i, j - i)};
                t.c = hexColor(uint32_t(std::stoul(line.substr(i + 1, 6), nullptr, 16)));
                out.push_back(t);
                i = j;
                continue;
            }
            break;  // '#' not followed by a colour: comment
        }
        if (std::isdigit((unsigned char)c) || (c == '.' && i + 1 < n && std::isdigit((unsigned char)line[i + 1]))) {
            size_t j = i;
            while (j < n && std::isdigit((unsigned char)line[j])) ++j;
            if (j + 1 < n && line[j] == '.' && std::isdigit((unsigned char)line[j + 1])) {
                ++j;
                while (j < n && std::isdigit((unsigned char)line[j])) ++j;
            }
            Tok t{T::Num, line.substr(i, j - i)};
            t.v = std::stof(t.s);
            out.push_back(t);
            i = j;
            continue;
        }
        if (std::isalpha((unsigned char)c) || c == '_') {
            size_t j = i;
            while (j < n && isIdentChar(line[j])) ++j;
            out.push_back({T::Ident, line.substr(i, j - i)});
            i = j;
            continue;
        }
        if (c == '"') {
            size_t j = line.find('"', i + 1);
            if (j == std::string::npos) throw ParseError{"unterminated string"};
            out.push_back({T::Str, line.substr(i + 1, j - i - 1)});
            i = j + 1;
            continue;
        }
        if (c == '.' && i + 1 < n && line[i + 1] == '.') {
            out.push_back({T::DotDot, ".."});
            i += 2;
            continue;
        }
        T k;
        switch (c) {
        case '(': k = T::LP; break;
        case ')': k = T::RP; break;
        case ',': k = T::Comma; break;
        case '+': k = T::Plus; break;
        case '-': k = T::Minus; break;
        case '*': k = T::Star; break;
        case '/': k = T::Slash; break;
        default: throw ParseError{std::string("unexpected character '") + c + "'"};
        }
        out.push_back({k, std::string(1, c)});
        ++i;
    }
    out.push_back({T::End, ""});
    return out;
}

// ---------------------------------------------------------------- parser

struct Parser {
    std::vector<Tok> t;
    size_t i = 0;
    const std::unordered_set<std::string>* vars = nullptr;  // names usable in expressions

    bool at(T k) const { return t[i].t == k; }
    bool atWord(const char* w) const { return t[i].t == T::Ident && t[i].s == w; }
    bool done() const { return at(T::End); }
    std::string describe() const { return at(T::End) ? "end of line" : "'" + t[i].s + "'"; }
    [[noreturn]] void fail(const std::string& m) const { throw ParseError{m}; }

    void expect(T k, const char* what) {
        if (!at(k)) fail(std::string("expected ") + what + ", found " + describe());
        ++i;
    }
    std::string word(const char* what) {
        if (!at(T::Ident)) fail(std::string("expected ") + what + ", found " + describe());
        return t[i++].s;
    }
    std::string str() {
        if (!at(T::Str)) fail("expected a \"quoted path\", found " + describe());
        return t[i++].s;
    }
    Color color() {
        if (!at(T::Color)) fail("expected a colour like #ff8800, found " + describe());
        return t[i++].c;
    }

    // expr := additive ('..' additive)?      a..b is a uniform random value in [a,b]
    ExprP expr() {
        ExprP a = additive();
        if (at(T::DotDot)) {
            ++i;
            return mk(Expr::K::Rand, a, additive());
        }
        return a;
    }
    ExprP additive() {
        ExprP a = term();
        while (at(T::Plus) || at(T::Minus)) {
            Expr::K k = at(T::Plus) ? Expr::K::Add : Expr::K::Sub;
            ++i;
            a = mk(k, a, term());
        }
        return a;
    }
    ExprP term() {
        ExprP a = unary();
        while (at(T::Star) || at(T::Slash)) {
            Expr::K k = at(T::Star) ? Expr::K::Mul : Expr::K::Div;
            ++i;
            a = mk(k, a, unary());
        }
        return a;
    }
    ExprP unary() {
        if (at(T::Minus)) {
            ++i;
            return mk(Expr::K::Neg, unary());
        }
        return primary();
    }
    ExprP primary() {
        if (at(T::Num)) return numExpr(t[i++].v);
        if (at(T::LP)) {
            ++i;
            ExprP e = expr();
            expect(T::RP, "')'");
            return e;
        }
        if (at(T::Ident)) {
            std::string name = t[i++].s;
            if (at(T::LP)) {
                ++i;
                std::vector<ExprP> args;
                while (!at(T::RP)) {
                    args.push_back(expr());
                    if (at(T::Comma)) ++i;
                    else break;
                }
                expect(T::RP, "')'");
                auto need = [&](size_t n) {
                    if (args.size() != n)
                        fail(name + "() takes " + std::to_string(n) + " argument" + (n == 1 ? "" : "s"));
                };
                if (name == "rand") { need(2); return mk(Expr::K::Rand, args[0], args[1]); }
                if (name == "min") { need(2); return mk(Expr::K::Min, args[0], args[1]); }
                if (name == "max") { need(2); return mk(Expr::K::Max, args[0], args[1]); }
                if (name == "abs") { need(1); return mk(Expr::K::Abs, args[0]); }
                fail("unknown function '" + name + "'");
            }
            if (!vars || !vars->count(name)) fail("unknown name '" + name + "'");
            auto e = std::make_shared<Expr>();
            e->k = Expr::K::Var;
            e->name = name;
            return e;
        }
        fail("expected a number or expression, found " + describe());
    }
    PointExpr point() {
        PointExpr p;
        expect(T::LP, "a point like (x, y, z)");
        p.x = expr();
        expect(T::Comma, "','");
        p.y = expr();
        expect(T::Comma, "','");
        p.z = expr();
        expect(T::RP, "')'");
        return p;
    }
};

// ---------------------------------------------------------------- loader

struct Loader {
    SceneDef& scene;
    std::unordered_map<std::string, int> propIndex;
    std::set<std::string> included;
    int curProp = -1, curZone = -1;
    std::unordered_set<std::string> known;
    std::mt19937 rng{12345};

    explicit Loader(SceneDef& s) : scene(s) {}

    float constant(ExprP e) {
        EvalCtx c;
        c.rng = &rng;
        return e->eval(c);
    }

    void loadFile(const fs::path& path) {
        std::error_code ec;
        fs::path canon = fs::weakly_canonical(path, ec);
        if (ec) canon = path;
        std::string key = canon.string();
        if (included.count(key)) return;
        std::ifstream in(canon);
        if (!in) throw ParseError{"cannot open '" + path.string() + "'"};
        included.insert(key);
        scene.files.push_back(key);

        std::string text;
        int lineNo = 0;
        while (std::getline(in, text)) {
            ++lineNo;
            if (lineNo == 1 && text.rfind("\xEF\xBB\xBF", 0) == 0) text.erase(0, 3);  // UTF-8 BOM
            try {
                Parser p;
                p.t = lex(text);
                line(p, canon.parent_path());
            } catch (ParseError& e) {
                if (!e.located) {
                    e.msg = canon.filename().string() + ":" + std::to_string(lineNo) + ": " + e.msg;
                    e.located = true;
                }
                throw;
            }
        }
    }

    void line(Parser& p, const fs::path& dir) {
        if (p.done()) return;
        std::string w = p.word("a command");

        if (w == "include") {
            fs::path f = p.str();
            endLine(p);
            loadFile(f.is_absolute() ? f : dir / f);
            return;
        }
        if (w == "prop") {
            std::string name = p.word("a prop name");
            if (propIndex.count(name)) p.fail("prop '" + name + "' is already defined");
            propIndex[name] = int(scene.props.size());
            scene.props.push_back({name, {}});
            curProp = int(scene.props.size()) - 1;
            curZone = -1;
            known = {"side", "offset", "s"};
            endLine(p);
            return;
        }
        if (w == "zone") {
            Zone z;
            z.name = p.word("a zone name");
            z.length = numExpr(1000);
            while (!p.done()) {
                std::string k = p.word("'length'");
                if (k == "length") z.length = p.expr();
                else p.fail("unknown zone option '" + k + "'");
            }
            scene.zones.push_back(std::move(z));
            curZone = int(scene.zones.size()) - 1;
            curProp = -1;
            return;
        }
        if (w == "spawn") {
            if (curZone < 0) p.fail("'spawn' must come after a 'zone' line");
            SpawnRule r;
            r.propName = p.word("a prop name");
            r.every = numExpr(50);
            r.offset = numExpr(10);
            while (!p.done()) {
                std::string k = p.word("a spawn option");
                if (k == "every") r.every = p.expr();
                else if (k == "offset") r.offset = p.expr();
                else if (k == "chance") r.chance = p.expr();
                else if (k == "wires") r.wireSag = p.expr();
                else if (k == "side") {
                    std::string s = p.word("left, right or both");
                    if (s == "left") { r.left = true; r.right = false; }
                    else if (s == "right") { r.left = false; r.right = true; }
                    else if (s == "both") { r.left = r.right = true; }
                    else p.fail("side must be left, right or both");
                } else p.fail("unknown spawn option '" + k + "' (every, offset, side, chance, wires)");
            }
            scene.zones[size_t(curZone)].rules.push_back(std::move(r));
            return;
        }
        if (w == "traffic") {
            if (curZone < 0) p.fail("'traffic' must come after a 'zone' line");
            SpawnRule r;
            r.traffic = true;
            r.left = true;
            r.right = false;  // one spawn stream per rule
            r.propName = p.word("a prop name");
            r.every = numExpr(300);
            r.speed = numExpr(20);
            while (!p.done()) {
                std::string k = p.word("a traffic option");
                if (k == "every") r.every = p.expr();
                else if (k == "speed") r.speed = p.expr();
                else if (k == "chance") r.chance = p.expr();
                else if (k == "dir") {
                    std::string d = p.word("oncoming or ahead");
                    if (d == "oncoming") r.ahead = false;
                    else if (d == "ahead") r.ahead = true;
                    else p.fail("dir must be oncoming or ahead");
                } else p.fail("unknown traffic option '" + k + "' (every, speed, dir, chance)");
            }
            scene.zones[size_t(curZone)].rules.push_back(std::move(r));
            return;
        }
        if (w == "drive") {
            std::string s = p.word("left or right");
            if (s == "left") scene.driveLeft = true;
            else if (s == "right") scene.driveLeft = false;
            else p.fail("drive must be left or right");
            endLine(p);
            return;
        }
        if (w == "road") {
            while (!p.done()) {
                std::string k = p.word("a road option");
                float v = constant(p.expr());
                if (k == "width") scene.roadWidth = v;
                else if (k == "lane") scene.lane = std::fabs(v);
                else if (k == "shoulder") scene.shoulder = v;
                else p.fail("unknown road option '" + k + "' (width, lane, shoulder)");
            }
            return;
        }
        if (w == "speed") { scene.speed = constant(p.expr()); endLine(p); return; }
        if (w == "seed") {
            scene.seed = uint32_t(constant(p.expr()));
            scene.hasSeed = true;
            endLine(p);
            return;
        }
        if (w == "sky") {
            for (auto& c : scene.sky) c = p.color();
            endLine(p);
            return;
        }
        if (w == "haze") { scene.haze = p.color(); endLine(p); return; }
        if (w == "sun") {
            scene.sun = p.color();
            if (p.atWord("size")) {
                ++p.i;
                scene.sunSize = constant(p.expr());
            }
            endLine(p);
            return;
        }
        propCommand(p, w);
        endLine(p);
    }

    void endLine(Parser& p) {
        if (!p.done()) p.fail("unexpected " + p.describe());
    }

    void propCommand(Parser& p, std::string w) {
        if (curProp < 0) p.fail("unknown command '" + w + "' (prop commands must follow 'prop NAME')");
        p.vars = &known;
        PropCmd c;
        if (w == "maybe") {
            c.chance = p.expr();
            w = p.word("a command after 'maybe P'");
        }
        auto points = [&](size_t lo, size_t hi) {
            while (!p.done()) c.pts.push_back(p.point());
            if (c.pts.size() < lo || c.pts.size() > hi) {
                std::string want = lo == hi ? std::to_string(lo) : hi > 1000 ? std::to_string(lo) + " or more"
                                                                              : std::to_string(lo) + " or " + std::to_string(hi);
                p.fail("'" + w + "' needs " + want + " points");
            }
        };
        if (w == "param") {
            if (c.chance) p.fail("'param' cannot be used with 'maybe'");
            c.kind = CmdKind::Param;
            c.name = p.word("a parameter name");
            c.args = {p.expr()};
            known.insert(c.name);
        } else if (w == "stroke") {
            c.kind = CmdKind::Stroke;
            c.args = {p.expr()};
        } else if (w == "line") {
            c.kind = CmdKind::Line;
            points(2, 100000);
        } else if (w == "curve") {
            c.kind = CmdKind::Curve;
            points(3, 4);
        } else if (w == "box") {
            c.kind = CmdKind::Box;
            points(2, 2);
        } else if (w == "poly") {
            c.kind = CmdKind::Poly;
            points(3, 100000);
        } else if (w == "cylinder") {  // cylinder P P RADIUS [end RADIUS] [sides N]
            c.kind = CmdKind::Cylinder;
            c.pts = {p.point(), p.point()};
            ExprP r = p.expr();
            c.args = {r, r, numExpr(16)};
            while (!p.done()) {
                std::string k = p.word("'end' or 'sides'");
                if (k == "end") c.args[1] = p.expr();
                else if (k == "sides") c.args[2] = p.expr();
                else p.fail("unknown cylinder option '" + k + "' (end, sides)");
            }
        } else if (w == "windows") {
            c.kind = CmdKind::Windows;
            c.args = {p.expr()};
            c.color = hexColor(0xffcf7a);
            while (!p.done()) {
                std::string k = p.word("'color'");
                if (k == "color") c.color = p.color();
                else p.fail("unknown windows option '" + k + "'");
            }
        } else if (w == "light") {
            c.kind = CmdKind::Light;
            c.pts = {p.point()};
            c.args = {numExpr(10), numExpr(1.5f), numExpr(2), numExpr(0)};
            c.color = hexColor(0xffb86b);
            while (!p.done()) {
                std::string k = p.word("a light option");
                if (k == "radius") c.args[0] = p.expr();
                else if (k == "glow") c.args[1] = p.expr();
                else if (k == "intensity") c.args[2] = p.expr();
                else if (k == "flicker") c.args[3] = p.expr();
                else if (k == "color") c.color = p.color();
                else if (k == "dir") {
                    c.pts.resize(2);
                    c.pts[1] = p.point();
                }
                else p.fail("unknown light option '" + k + "' (radius, glow, intensity, flicker, color, dir)");
            }
        } else if (w == "anchor") {
            c.kind = CmdKind::Anchor;
            c.name = p.word("an anchor name");
            c.pts = {p.point()};
        } else {
            p.fail("unknown command '" + w + "'");
        }
        scene.props[size_t(curProp)].cmds.push_back(std::move(c));
    }

    void resolve() {
        if (scene.zones.empty()) throw ParseError{"the scene has no zones", true};
        for (auto& z : scene.zones) {
            for (auto& r : z.rules) {
                auto it = propIndex.find(r.propName);
                if (it == propIndex.end())
                    throw ParseError{"zone '" + z.name + "': unknown prop '" + r.propName + "'", true};
                r.prop = it->second;
            }
        }
    }
};

}  // namespace

bool loadScene(const std::string& path, SceneDef& out, std::string& error) {
    SceneDef scene;
    try {
        Loader L(scene);
        L.loadFile(path);
        L.resolve();
    } catch (ParseError& e) {
        error = e.msg;
        return false;
    } catch (std::exception& e) {
        error = e.what();
        return false;
    }
    out = std::move(scene);
    return true;
}
