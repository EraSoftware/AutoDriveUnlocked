// What the cases are made of: the clock and the driver of the simulated game, the player's buttons, and what is looked at afterwards.
#pragma once
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <type_traits>

#include "asi.h"
#include "sim.h"

static World* W;
static void (*simTick)();
static void (*simKey)(int, BOOL);
static void (*simPrompts)();
static const char* (*simLabel)(uint32_t);
static uint32_t (*simListLabel)(int);
static void (*simForget)();

static void connect(HMODULE hook) {
    const auto get = [&](auto& f, const char* name) {
        f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(reinterpret_cast<void*>(GetProcAddress(hook, name)));
    };
    World* (*simWorld)() = nullptr;
    get(simWorld, "simWorld"), get(simTick, "simTick"), get(simKey, "simKey"), get(simPrompts, "simPrompts");
    get(simLabel, "simLabel"), get(simListLabel, "simListLabel"), get(simForget, "simForget");
    W = simWorld();
}

// ---- The simulated game's driver -----------------------------------------------------------------------------------

static double T;                               // s
static const double g_fps = getenv("FPS") ? atof(getenv("FPS")) : 60;
static std::function<double()> g_gameMeans;    // how fast the game's own auto-drive means to go
static std::function<float(float)> g_limitAt;  // the limit along the road
static float g_lane;                           // across the road, m: where the driver is heading
static bool g_touched;                         // he has touched another car
static double g_waited;                        // s that he has stood behind another car

// He gets past slower cars in any lane that is free, and beside the road when he may, but only when he is asked for much more than they
// do. Otherwise he brakes for them, and stands behind one that stands for nine seconds first when he is told to swerve around cars (flag 4). That
// is how the recordings and ViceHook's tests show the game's driver. The road goes east here.
static double pastOthers(World& w, double dt) {
    const auto taken = [&](float lane, double seconds) {
        for (int i = 0; i < w.ncars; i++) {
            const double ahead = w.cars[i].x - w.x;
            if (std::fabs(w.cars[i].y - lane) < 2.6 && ahead > -8 && ahead < 14 + seconds * std::fmax(0, w.v - w.cars[i].vx)) return true;
        }
        return false;
    };
    double means = w.tv, slowest = 99;
    bool stands = false;
    for (int i = 0; i < w.ncars; i++) {
        const World::Car& c = w.cars[i];
        if (std::fabs(c.y - w.y) >= 2.1 || c.x <= w.x) continue;
        slowest = std::fmin(slowest, c.vx), stands |= c.vx < 1 && c.x < w.x + 14;
        means = std::fmin(means, c.vx + std::sqrt(12 * std::fmax(c.x - w.x - 11, 0)));
    }
    g_waited = stands && w.v < 3 && (w.style & 4) ? g_waited + dt : 0;
    if (taken(g_lane, 2.5) && w.tv > slowest + 5 && (g_waited == 0 || g_waited > 9))
        for (float lane : {0.f, 3.6f, -3.6f, 7.2f})
            if (!taken(lane, 2.5) && (lane < 5 || (w.style & 0x100)) && (lane <= 0 || !w.twoWay || (w.style & 0x8200) == 0x8200)) {
                g_lane = lane;
                break;
            }
    if (g_lane && !taken(0, 4)) g_lane = 0;
    if (stands && std::fabs(g_lane - w.y) > 0.5 && !taken(g_lane, 1)) means = std::fmin(w.tv, 3);  // round it, slowly
    const double most = std::fmin(3.5, stands ? 0.7 * w.v : w.v / 4), across = std::fmax(-most, std::fmin(most, (g_lane - w.y) / dt));
    w.y += float(across * dt), w.across = float(across);
    return means;
}

static void drive(World& w, double dt) {
    static double way;
    const auto roll = [&](double direction) {
        w.x += float(std::cos(way) * direction * w.v * dt), w.y += float(std::sin(way) * direction * w.v * dt);
    };
    if (w.action) {  // one of the game's own moves
        if (w.action == 27) w.v = float(std::fmax(0, w.v - 12 * dt)), roll(1);
        else if (w.blocked || w.reverseBroken) w.v = 0;
        else w.v = float(std::fmin(4, w.v + 5 * dt)), roll(-1);
        if ((w.actionFor -= float(dt)) <= 0) w.action = 0, w.task = false, w.v = 0;
        return;
    }
    if (w.blocked || (w.wedge && w.leg != 1 && w.x > w.wedge - .5f && w.x < w.wedge + 3)) {
        w.v = 0;
        return;
    }
    float tx = w.tx, ty = w.ty;
    if (w.gpsTask && !w.gps) tx = w.x + 1000, ty = w.y + 1000;  // he wanders about
    else if (w.gpsTask) tx = w.hasWp ? w.wx - w.gap : w.x, ty = w.hasWp ? w.wy : w.y;
    bool last = w.byRoad;  // he is on the stretch of road where his point is, and slows down for that
    if ((w.gpsTask && w.gps) || w.byRoad) {
        const World::Way& next = w.way[w.onWay];
        if (w.nway && std::hypot(next.x - w.x, next.y - w.y) < 3 + w.v / 30 && w.onWay < w.nway - 1) w.onWay++;
        if (w.nway && (w.gpsTask || w.onWay < stretchOf(w, tx, ty))) tx = w.way[w.onWay].x, ty = w.way[w.onWay].y, last = false;
        if (w.corner && w.x < w.corner - 1.5 && tx > w.corner - 1.5) tx = w.corner, ty = 0, last = false;
    }
    if (w.leg == 1 && w.noMesh) tx = w.x, ty = w.y, w.v = 0;
    double means = w.passer ? pastOthers(w, dt) : w.tv;
    if (w.byRoad && w.strays) tx = w.x - 1000, ty = w.y, last = false;
    if (w.byRoad && w.beeline) tx = w.tx, ty = w.ty;
    if (last) means = std::fmin(means, std::sqrt(2 * 6 * std::hypot(tx - w.x, ty - w.y)));
    if (w.deadEngine || w.engineOff) means = std::fmin(means, w.v - 1.5 * dt);
    const double pull = (w.pull ? w.pull : 6) * (w.boosted ? 2 : 1);
    w.v += float(std::fmin(std::fmax(means - w.v, -24 * dt), pull * dt));  // his full brakes when he is told to go slower
    if (w.landing) {
        w.v = 0, w.z = float(std::fmax(10, w.z - 20 * dt));
        return;
    }
    if (std::hypot(tx - w.x, ty - w.y) <= 1) return;
    way = w.passer ? 0 : std::atan2(ty - w.y, tx - w.x);
    if (w.turner) {
        const double left = std::remainder(way - w.course, 2 * std::acos(-1.)), most = (w.loose ? 0.7 : 1.5) * dt;
        w.course += float(std::fmax(-most, std::fmin(most, left)));
        w.slide = w.loose ? w.slide + float(std::copysign(0.9 * dt, left)) : w.slide * float(1 - 4 * dt);
        way = w.course;
    }
    roll(1);
}

// The game's own auto-drive, in the cinematic camera.
static void gameDrives(World& w, double dt) {
    if (g_gameMeans) w.v = float(std::fmin(std::fmax(g_gameMeans(), w.v - 2.5 * dt), w.v + 2.5 * dt));
    else w.v = w.nativeV;
    w.x += float(w.v * dt);
}

// ---- Time ----------------------------------------------------------------------------------------------------------

static double g_until[256];  // when a key goes up again

static void key(int vk, bool down) { g_down[vk] = down, simKey(vk, down); }
static void press(int vk) { key(vk, true), g_until[vk] = T + .95; }  // a 0.95 s hold

// Lets some time pass, or less when a condition comes true before that. Returns whether it did.
static bool step(double seconds, std::function<bool()> condition = nullptr) {
    static double ducked = 0;
    static bool done = false;
    for (int i = 0, n = int(std::ceil(seconds * g_fps - 1e-6)); i < n; i++) {
        const double dt = 1 / g_fps;
        World& w = *W;
        T += dt, g_time += LONGLONG(6000000 * dt);
        if (w.frozen) w.v = 0;
        else if (w.task) drive(w, dt);
        else if (w.blocked) w.v = 0;
        else if (w.native) gameDrives(w, dt);
        if (g_limitAt) w.limit = g_limitAt(w.x);
        for (int k = 0; k < 256; k++)
            if (g_until[k] && T >= g_until[k]) g_until[k] = 0, key(k, false);
        // The game starts and stops its own auto-drive by itself after a hold in its cinematic camera.
        if (w.cine && !w.refuse && !w.nativeBlocked && ((w.pad.buttons & 0x2000) || w.duckKey)) {
            ducked += dt;
            if (ducked >= .8 && !done) done = true, w.native = !w.native;
        } else {
            ducked = 0, done = false;
        }
        w.exitOff = false;
        for (int c = 0; c < w.ncars; c++) {
            w.cars[c].x += float(w.cars[c].vx * dt), w.cars[c].y += float(w.cars[c].vy * dt);
            g_touched |= std::fabs(w.cars[c].x - w.x) < 4.6 && std::fabs(w.cars[c].y - w.y) < 1.9;
        }
        simTick();
        if (condition && i % int(g_fps / 10) == 0 && condition()) return true;
    }
    return !condition || condition();
}

// ---- The log, and running a case -----------------------------------------------------------------------------------

static size_t g_mark;  // where the case's part of the log begins
static bool has(const char* words) { return logText().find(words, g_mark) != std::string::npos; }
static bool log(double seconds, const char* words) { return step(seconds, [=] { return has(words); }); }
static int many(const std::string& in, const char* what) {
    int n = 0;
    for (size_t at = 0; (at = in.find(what, at)) != std::string::npos; at++) n++;
    return n;
}

// A fresh world with a vehicle at 0, 0. What the plugin holds on to is still there.
static void world(const char* kind, bool wp = true, float wx = 0, float wy = 0) {
    World w = {};
    w.kind = kind, w.z = !strcmp(kind, "plane") ? 300 : 10, w.hasWp = wp, w.wx = wx, w.wy = wy;
    w.gps = w.seat = w.roads = w.waterFar = w.allowed = true;
    w.sleep = W->sleep, w.errors = W->errors, w.nativeBlocked = W->nativeBlocked, w.prompts = W->prompts;
    w.start = W->start, w.speeds = W->speeds, w.skip = W->skip, w.takeOver = W->takeOver;
    *W = w;
    g_lane = 0, g_touched = false, g_waited = 0, g_mark = logText().size();
}

static int g_pass, g_fail;
static const char* g_why;
#define CHECK(x) do { if (!(x)) { g_why = #x; return; } } while (0)

static void run(const char* name, void (*f)()) {
    char only[600] = {};
    if (GetEnvironmentVariableA("ONLY", only, sizeof only)) {  // parts of names, with | between them
        bool wanted = false;
        for (char* part = strtok(only, "|"); part; part = strtok(nullptr, "|")) wanted |= strstr(name, part) != nullptr;
        if (!wanted) return;
    }
    g_why = nullptr, W->errors = 0;
    f();
    g_gameMeans = nullptr, g_limitAt = nullptr;
    if (!g_why && W->errors) g_why = "bad native calls";
    if (!g_why && !W->missing && has("FAILED")) g_why = "FAILED in the log";
    printf("%s %s%s%s\n", g_why ? "FAIL" : "PASS", name, g_why ? "  " : "", g_why ? g_why : "");
    g_why ? g_fail++ : g_pass++;
    if (g_why) printf("     at %.0f, %.0f, %.1f m/s of %.1f, style %llX\n%s\n", W->x, W->y, W->v, W->tv, static_cast<unsigned long long>(W->style), logText().substr(g_mark).c_str());
    fflush(stdout);
    // Nothing of it stays for the next one.
    for (int k = 0; k < 256; k++)
        if (g_down[k]) g_until[k] = 0, key(k, false);
    W->pad = {}, W->duckKey = W->cine = W->native = false, W->missing = 0, W->list = 0;
    step(.1);
    if (W->task) W->pad.thumbLX = 30000, step(.1), W->pad = {};
    W->takeOver = {};
    step(1);
}

// ---- What the cases press and look at ------------------------------------------------------------------------------

enum { DRIVE = VK_OEM_1, SKIP = VK_OEM_5, B = 0x2000, RIGHT = 8, Y = 0x8000 };

static void r2(BYTE v = 200) { W->pad.rightTrigger = v, step(.1), W->pad.rightTrigger = 0, step(.1); }
static void l2() { W->pad.leftTrigger = 200, step(.1), W->pad.leftTrigger = 0, step(.1); }
static void steer() { W->pad.thumbLX = 30000, step(.1), W->pad = {}, step(1.5); }
static void startAt(int speed) {  // the drive
    press(DRIVE), step(1);
    for (int i = 2; i < speed; i++) r2();
    if (speed == 1) l2();
}
static double at(double x, double y) { return std::hypot(W->x - x, W->y - y); }
static bool says(const char* words) { return W->start.handle && !strcmp(W->start.text, words); }
static bool lists(const char* words) { return W->speeds.handle && !strcmp(W->speeds.text, words); }
static bool clean() { return !W->fade && !W->focus && !W->frozen; }
static bool asks(double v) { return std::fabs(W->tv - v) < .15; }  // m/s
static bool settles(double v) { return step(12, [=] { return asks(v); }); }

static std::string iniPath() {
    char dir[MAX_PATH];
    GetCurrentDirectoryA(sizeof dir, dir);
    return std::string(dir) + "\\AutoDriveUnlocked.ini";
}
static void setting(const char* name, const char* value) { WritePrivateProfileStringA("AutoDriveUnlocked", name, value, iniPath().c_str()); }
static std::string setting(const char* name) {
    char text[1500];
    GetPrivateProfileStringA("AutoDriveUnlocked", name, "", text, sizeof text, iniPath().c_str());
    return text;
}
static void restart() { simForget(), reload(), step(.2), g_mark = 0; }

// A new start of the game that has never seen the game's own auto-drive.
static void unlearn() {
    for (const char* name : {"game_speed1_car", "game_speed2_car", "game_speed3_car", "game_speed1_boat", "game_speed2_boat", "game_speed3_boat",
                             "game_gas1", "game_gas2", "game_gas3", "usual_gas", "road_nodes", "list_label0", "list_label1", "list_label2",
                             "list_label3"})
        setting(name, nullptr);
    SetEnvironmentVariableA("AUTODRIVEUNLOCKED_HELD", nullptr);
    world("car", false);
    restart();
}
