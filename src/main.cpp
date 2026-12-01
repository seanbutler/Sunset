// Sunset: driving toward the horizon at dusk, all splines and vector shapes.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include "camera.h"
#include "canvas.h"
#include "renderer.h"
#include "road.h"
#include "scene_lang.h"
#include "world.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <random>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace {

constexpr float kVFov = 48.0f * kPi / 180.0f;
constexpr float kSpawnAhead = 1300.0f;
constexpr float kEyeHeight = 1.2f;

using FileTimes = std::vector<std::pair<std::string, fs::file_time_type>>;

FileTimes snapshot(const std::vector<std::string>& files) {
    FileTimes out;
    for (auto& f : files) {
        std::error_code ec;
        out.push_back({f, fs::last_write_time(f, ec)});
    }
    return out;
}

bool changed(const FileTimes& t) {
    for (auto& [f, time] : t) {
        std::error_code ec;
        if (fs::last_write_time(f, ec) != time) return true;
    }
    return false;
}

struct Sim {
    SceneDef scene;
    Road road;
    World world;
    uint32_t seed = 0;
    float carS = 30;
    float speed = 24;     // cruise setting (Up/Down)
    float curSpeed = 24;  // actual speed, after adaptive cruise
    float lateral = 0;    // offset from the centreline; positive = right
    float latVel = 0;
    float idle = 1;       // seconds since the last steering input
    float heldUp = 0;     // seconds spent stuck behind slower traffic
    bool overtaking = false;
    Vec3 camFwd{0, 0, 1};

    void start(uint32_t s) {
        seed = s;
        road.reset(seed, 0.0f);
        carS = 30;
        lateral = scene.homeLane();
        latVel = 0;
        heldUp = 0;
        overtaking = false;
        curSpeed = speed;
        road.ensure(carS + kSpawnAhead + 400);
        world.reset(&scene, &road, 0.0f, seed);
        camFwd = road.at(carS).tangent;
    }

    // Assisted driving: you steer, but the car can't leave the road, eases back
    // into its lane when you let go, follows slower traffic (and overtakes it when
    // the way is clear), and won't drive head-on into oncoming cars.
    void drive(float dt, float steer) {
        const float home = scene.homeLane();
        const float edge = scene.roadWidth * 0.5f - 1.0f;

        float want = speed;
        bool dodge = false, oncomingNear = false;
        float slowestPassed = 1e9f;  // nearest ahead-car we have not yet cleared
        for (const Vehicle& v : world.vehicles) {
            float gap = v.s - carS;
            if (!v.ahead && gap > -10 && gap < 550) oncomingNear = true;
            if (v.ahead && gap > -15 && gap < 80) slowestPassed = std::min(slowestPassed, gap);
            if (std::fabs(v.lateral - lateral) > 2.2f) continue;
            if (v.ahead) {
                if (gap > 0 && gap < 70) want = std::min(want, std::max(0.0f, v.speed + (gap - 22.0f) * 0.35f));
            } else if (gap > 0 && gap < (curSpeed + v.speed) * 3.0f + 15.0f) {
                dodge = true;  // under ~3 s to impact
            }
        }
        // Autopilot overtaking, only while the driver is hands-off.
        heldUp = want < speed - 2.0f ? heldUp + dt : 0.0f;
        if (!overtaking && heldUp > 2.5f && idle > 1.0f && !oncomingNear) overtaking = true;
        if (overtaking && (steer != 0 || dodge || slowestPassed > 1e8f)) overtaking = false;  // cleared or aborted
        const float target = overtaking ? -home : home;
        float rate = want < curSpeed ? 7.0f : 3.0f;
        curSpeed += std::clamp(want - curSpeed, -rate * dt, rate * dt);
        carS += curSpeed * dt;

        float maxLat = std::min(4.0f, 0.6f + curSpeed * 0.12f);
        float wantVel = 0;
        idle = steer != 0 ? 0.0f : idle + dt;
        if (dodge) wantVel = std::clamp((home - lateral) * 3.0f, -maxLat, maxLat);
        else if (steer != 0) wantVel = steer * maxLat;
        else if (idle > 0.25f) wantVel = std::clamp((target - lateral) * 0.9f, -maxLat * 0.6f, maxLat * 0.6f);
        latVel += (wantVel - latVel) * (1.0f - std::exp(-dt * 5.0f));
        lateral += latVel * dt;
        if (lateral > edge) { lateral = edge; latVel = std::min(latVel, 0.0f); }
        if (lateral < -edge) { lateral = -edge; latVel = std::max(latVel, 0.0f); }
    }
};

uint32_t pickSeed(const SceneDef& s) { return s.hasSeed ? s.seed : std::random_device{}(); }

// Prefer assets/ beside the executable (a packaged build); fall back to the
// source tree so development builds hot-reload the files you are editing.
std::string defaultScenePath() {
    if (const char* base = SDL_GetBasePath()) {
        std::error_code ec;
        fs::path p = fs::path(base) / "assets" / "scenes" / "default.scene";
        if (fs::exists(p, ec)) return p.string();
    }
    return std::string(SUNSET_ASSET_DIR) + "/scenes/default.scene";
}

// Startup errors go to the console and a message box, since a tester
// double-clicking the exe may never see the console.
int fatal(const std::string& msg) {
    std::fprintf(stderr, "%s\n", msg.c_str());
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Sunset", msg.c_str(), nullptr);
    return 1;
}

// App: the normal window. Saver/Preview/Config: the Windows screensaver
// protocol (/s fullscreen, /p HWND draw inside the settings dialog's little
// monitor, /c configure).
enum class Mode { App, Saver, Preview, Config };

// Matches "/s", "-S", "/p:1234" etc. Returns the letter (lower case) or 0.
char saverSwitch(const std::string& a) {
    if (a.size() < 2 || (a[0] != '/' && a[0] != '-')) return 0;
    char c = char(std::tolower((unsigned char)a[1]));
    if (c != 's' && c != 'p' && c != 'c') return 0;
    if (a.size() > 2 && a[2] != ':') return 0;
    return c;
}

#ifdef _WIN32
// Our own child window inside the preview HWND (which belongs to another
// process, so we can't hand it to SDL directly).
SDL_Window* createPreviewWindow(HWND parent) {
    RECT rc{};
    if (!IsWindow(parent) || !GetClientRect(parent, &rc)) return nullptr;
    WNDCLASSW wc{};
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"SunsetPreview";  // no background brush: we paint every pixel
    RegisterClassW(&wc);
    HWND child = CreateWindowExW(0, wc.lpszClassName, L"", WS_CHILD | WS_VISIBLE | WS_DISABLED, 0, 0, rc.right,
                                 rc.bottom, parent, nullptr, wc.hInstance, nullptr);
    if (!child) return nullptr;
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetPointerProperty(props, SDL_PROP_WINDOW_CREATE_WIN32_HWND_POINTER, child);
    SDL_Window* w = SDL_CreateWindowWithProperties(props);
    SDL_DestroyProperties(props);
    return w;
}
#endif

}  // namespace

int main(int argc, char* argv[]) {
    std::string scenePath = defaultScenePath();
    std::string shotPath;   // --shot FILE.bmp [SECONDS]: simulate, save one frame, exit
    float shotAt = 20.0f, shotSteer = 0.0f;
    uint32_t forcedSeed = 0;
#ifdef SUNSET_SCREENSAVER
    Mode mode = Mode::Config;  // Windows runs a .scr with no arguments to configure it
#else
    Mode mode = Mode::App;
#endif
    uintptr_t previewHandle = 0;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (char sw = saverSwitch(a)) {
            mode = sw == 's' ? Mode::Saver : sw == 'p' ? Mode::Preview : Mode::Config;
            if (sw == 'p') {
                const char* h = a.size() > 3 ? a.c_str() + 3 : (i + 1 < argc ? argv[++i] : "0");
                previewHandle = uintptr_t(std::strtoull(h, nullptr, 10));
            } else if (sw == 'c' && a.size() <= 2 && i + 1 < argc && std::isdigit((unsigned char)argv[i + 1][0])) {
                ++i;  // "/c HWND": owner window for the dialog; unused
            }
        } else if (a == "--shot" && i + 1 < argc) {
            shotPath = argv[++i];
            if (i + 1 < argc && std::isdigit((unsigned char)argv[i + 1][0])) shotAt = float(std::atof(argv[++i]));
        } else if (a == "--seed" && i + 1 < argc) {
            forcedSeed = uint32_t(std::strtoul(argv[++i], nullptr, 10));
        } else if (a == "--steer" && i + 1 < argc) {  // held steering input during --shot (-1..1)
            shotSteer = float(std::atof(argv[++i]));
        } else {
            scenePath = a;
        }
    }
    const bool shotMode = !shotPath.empty();
    const bool saver = mode == Mode::Saver, preview = mode == Mode::Preview;

    if (mode == Mode::Config) {
        std::string msg = "Sunset screensaver\n\nThere are no settings yet. The drive is described by:\n" + scenePath +
                          "\n\nEdit that file (and the props it includes) to change it.";
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Sunset", msg.c_str(), nullptr);
        return 0;
    }
#ifndef _WIN32
    if (preview) return 0;  // the preview protocol is Windows-only
#endif

    Sim sim;
    std::string err;
    if (!loadScene(scenePath, sim.scene, err)) return fatal("Scene error: " + err);
    sim.speed = sim.scene.speed;
    sim.start(forcedSeed ? forcedSeed : pickSeed(sim.scene));
    FileTimes watched = snapshot(sim.scene.files);

    if (!SDL_Init(SDL_INIT_VIDEO)) return fatal(std::string("SDL_Init failed: ") + SDL_GetError());
    SDL_Window* window = nullptr;
    if (preview) {
#ifdef _WIN32
        window = createPreviewWindow(reinterpret_cast<HWND>(previewHandle));
        if (!window) return 0;  // nothing to draw into; fail quietly, the dialog just stays blank
#endif
    } else if (saver) {
        SDL_Rect r{0, 0, 1280, 720};
        SDL_GetDisplayBounds(SDL_GetPrimaryDisplay(), &r);
        window = SDL_CreateWindow("Sunset", r.w, r.h, SDL_WINDOW_FULLSCREEN | SDL_WINDOW_HIGH_PIXEL_DENSITY);
        SDL_HideCursor();
    } else {
        window = SDL_CreateWindow("Sunset", 1280, 720, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    }
    // GPU swap chains are unreliable in a child of another process's window; the
    // preview is tiny, so draw it in software.
    SDL_Renderer* renderer = window ? SDL_CreateRenderer(window, preview ? SDL_SOFTWARE_RENDERER : nullptr) : nullptr;
    if (!renderer) return fatal(std::string("Window/renderer creation failed: ") + SDL_GetError());
    SDL_SetRenderVSync(renderer, 1);

    Canvas canvas(renderer);
    SceneRenderer sceneRenderer;
    Camera cam;
    SDL_Texture* target = nullptr;
    int targetW = 0, targetH = 0;

    const bool interactive = !saver && !preview;
    bool running = true, paused = false, hud = interactive, fullscreen = false;
    std::string status;
    float statusTime = 0, reloadCheck = 0, time = 0, fps = 60;
    float startMouseX = 0, startMouseY = 0;
    uint64_t prev = SDL_GetPerformanceCounter();

    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_EVENT_QUIT) running = false;
            if (saver) {  // any key or click ends the screensaver (mouse movement: see below)
                if (e.type == SDL_EVENT_KEY_DOWN || e.type == SDL_EVENT_MOUSE_BUTTON_DOWN ||
                    e.type == SDL_EVENT_MOUSE_WHEEL)
                    running = false;
                continue;
            }
            if (!interactive) continue;
            if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
                switch (e.key.key) {
                case SDLK_ESCAPE: running = false; break;
                case SDLK_SPACE: paused = !paused; break;
                case SDLK_H: hud = !hud; break;
                case SDLK_N: sim.start(std::random_device{}()); status = "new road"; statusTime = 2; break;
                case SDLK_R: reloadCheck = -1; watched.clear(); break;  // force reload below
                case SDLK_F11:
                    fullscreen = !fullscreen;
                    SDL_SetWindowFullscreen(window, fullscreen);
                    break;
                default: break;
                }
            }
        }
#ifdef _WIN32
        if (preview && !IsWindow(reinterpret_cast<HWND>(previewHandle))) running = false;  // dialog closed
#endif
        // Mouse movement ends the screensaver. Poll the global cursor rather than
        // using motion events: the first event's xrel is measured from (0,0).
        if (saver) {
            float mx = 0, my = 0;
            SDL_GetGlobalMouseState(&mx, &my);
            if (time < 0.5f) { startMouseX = mx; startMouseY = my; }
            else if (std::fabs(mx - startMouseX) + std::fabs(my - startMouseY) > 12) running = false;
        }
        const bool* keys = SDL_GetKeyboardState(nullptr);

        uint64_t now = SDL_GetPerformanceCounter();
        float dt = std::min(float(double(now - prev) / double(SDL_GetPerformanceFrequency())), 0.05f);
        if (shotMode) dt = 1.0f / 60.0f;
        prev = now;
        fps = lerpf(fps, 1.0f / std::max(dt, 1e-4f), 0.05f);
        time += dt;
        statusTime -= dt;

        float steer = 0;
        if (interactive) {
            if (keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_W]) sim.speed = std::min(sim.speed + 15.0f * dt, 70.0f);
            if (keys[SDL_SCANCODE_DOWN] || keys[SDL_SCANCODE_S]) sim.speed = std::max(sim.speed - 15.0f * dt, 0.0f);
            if (keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_A]) steer -= 1;
            if (keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D]) steer += 1;
        }
        if (shotMode) steer = shotSteer;

        // Hot reload: poll scene files twice a second (or on R).
        reloadCheck -= dt;
        if (interactive && reloadCheck <= 0) {
            reloadCheck = 0.5f;
            if (watched.empty() || changed(watched)) {
                SceneDef next;
                std::string error;
                if (loadScene(scenePath, next, error)) {
                    bool reseed = next.hasSeed != sim.scene.hasSeed || (next.hasSeed && next.seed != sim.scene.seed);
                    sim.scene = std::move(next);
                    if (reseed) sim.start(pickSeed(sim.scene));
                    else sim.world.reset(&sim.scene, &sim.road, sim.carS - 30, sim.seed + uint32_t(time * 1000));
                    status = "scene reloaded";
                    statusTime = 2;
                    std::printf("Scene reloaded.\n");
                } else {
                    status = error;
                    statusTime = 8;
                    std::fprintf(stderr, "Scene error: %s\n", error.c_str());
                }
                // Snapshot after the attempt either way so a broken file is not re-parsed every tick.
                watched = snapshot(sim.scene.files);
            }
        }

        // ---- simulate
        const float simDt = paused ? 0.0f : dt;
        sim.drive(simDt, steer);
        sim.road.ensure(sim.carS + kSpawnAhead + 400);
        sim.road.prune(sim.carS - 300);
        sim.world.update(sim.carS, sim.carS + kSpawnAhead, simDt);

        RoadSample cs = sim.road.at(sim.carS);
        if (cs.pos.x * cs.pos.x + cs.pos.z * cs.pos.z > 4000.0f * 4000.0f) {  // keep coordinates small
            Vec3 shift{cs.pos.x, 0, cs.pos.z};
            sim.road.rebase(shift);
            sim.world.rebase(shift);
            cs = sim.road.at(sim.carS);
        }
        const float lane = sim.lateral;
        // Disabled: distance-based sine bob read as jitter on near road markings.
        // To be replaced by a spring-damper suspension (see TODO.md).
        // float bump = 0.012f * std::sin(sim.carS * 1.3f) + 0.007f * std::sin(sim.carS * 3.7f + 1.0f);
        const float bump = 0.0f;
        Vec3 eye = cs.pos + cs.right * lane + Vec3{0, kEyeHeight + bump, 0};
        RoadSample ahead = sim.road.at(sim.carS + 14.0f);
        float lookLat = lane + sim.latVel * (14.0f / std::max(sim.curSpeed, 3.0f));  // turn into the steer
        Vec3 look = ahead.pos + ahead.right * lookLat + Vec3{0, kEyeHeight, 0} - eye;
        look.y = 0;
        sim.camFwd = normalize(lerp(sim.camFwd, normalize(look), 1.0f - std::exp(-dt * 6.0f)));

        if (shotMode && time < shotAt) continue;  // fast-forward without drawing

        // ---- render target (supersampled for small displays, native for large)
        int outW = 0, outH = 0;
        SDL_GetRenderOutputSize(renderer, &outW, &outH);
        float ss = std::min(1.3f, 2560.0f / float(std::max(outW, 1)));
        int tw = std::max(1, int(float(outW) * ss)), th = std::max(1, int(float(outH) * ss));
        if (!target || tw != targetW || th != targetH) {
            if (target) SDL_DestroyTexture(target);
            target = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA8888, SDL_TEXTUREACCESS_TARGET, tw, th);
            SDL_SetTextureScaleMode(target, SDL_SCALEMODE_LINEAR);
            SDL_SetTextureBlendMode(target, SDL_BLENDMODE_NONE);
            targetW = tw;
            targetH = th;
        }

        cam.width = float(tw);
        cam.height = float(th);
        cam.cx = cam.width * 0.5f;
        cam.cy = cam.height * 0.47f;
        cam.focal = (cam.height * 0.5f) / std::tan(kVFov * 0.5f);
        cam.pos = eye;
        cam.setForward(sim.camFwd);

        DriveState drive;
        drive.carS = sim.carS;
        drive.time = time;
        drive.carFwd = normalize(cs.tangent * std::max(sim.curSpeed, 3.0f) + cs.right * sim.latVel);
        drive.carRight = normalize(cross(Vec3{0, 1, 0}, drive.carFwd));
        drive.headPos = cs.pos + cs.right * lane + drive.carFwd * 1.8f + Vec3{0, 0.65f, 0};

        SDL_SetRenderTarget(renderer, target);
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        sceneRenderer.render(canvas, cam, sim.scene, sim.road, sim.world, drive);
        if (shotMode) {
            SDL_Surface* shot = SDL_RenderReadPixels(renderer, nullptr);
            if (!shot || !SDL_SaveBMP(shot, shotPath.c_str()))
                std::fprintf(stderr, "Screenshot failed: %s\n", SDL_GetError());
            SDL_DestroySurface(shot);
            running = false;
        }

        SDL_SetRenderTarget(renderer, nullptr);
        SDL_RenderTexture(renderer, target, nullptr, nullptr);

        if (hud || statusTime > 0) {
            float scale = std::max(1.0f, std::round(float(outH) / 720.0f));
            SDL_SetRenderScale(renderer, scale, scale);
            if (hud) {
                char buf[256];
                std::snprintf(buf, sizeof buf, "%3.0f km/h (cruise %3.0f)   %s   %.0f fps", sim.curSpeed * 3.6f,
                              sim.speed * 3.6f, sim.world.zoneNameAt(sim.carS).c_str(), fps);
                SDL_SetRenderDrawColor(renderer, 255, 220, 190, 200);
                SDL_RenderDebugText(renderer, 12, 12, buf);
                SDL_SetRenderDrawColor(renderer, 255, 220, 190, 120);
                SDL_RenderDebugText(renderer, 12, 26,
                                    "arrows/WASD drive  space pause  N new road  R reload  H hud  F11 full");
            }
            if (statusTime > 0) {
                SDL_SetRenderDrawColor(renderer, 255, 140, 120, 255);
                SDL_RenderDebugText(renderer, 12, 44, status.c_str());
            }
            SDL_SetRenderScale(renderer, 1, 1);
        }
        SDL_RenderPresent(renderer);
    }

    if (target) SDL_DestroyTexture(target);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
