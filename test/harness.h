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

// Whether one of the solid things is in the half of the car that goes first.
static bool drivesInto(const World& w, double v) {
    const double c = std::cos(w.course), s = std::sin(w.course), half = w.car.width / 2, front = v > 0 ? w.car.length / 2 : 0, back = v > 0 ? 0 : -w.car.length / 2;
    for (int i = 0; i < w.nsolids; i++) {
        const World::Solid& o = w.solids[i];
        const double ax = (o.ax - w.x) * c + (o.ay - w.y) * s, ay = (o.ay - w.y) * c - (o.ax - w.x) * s, bx = (o.bx - w.x) * c + (o.by - w.y) * s, by = (o.by - w.y) * c - (o.bx - w.x) * s;
        double from = 0, to = 1;  // how much of it is inside
        const auto within = [&](double a, double b, double low, double high) {
            if (std::fabs(b - a) < 1e-9) { if (a < low || a > high) from = 2; return; }
            const double k = (low - a) / (b - a), m = (high - a) / (b - a);
            from = std::fmax(from, std::fmin(k, m)), to = std::fmin(to, std::fmax(k, m));
        };
        within(ax, bx, back, front), within(ay, by, -half, half);
        if (from <= to) return true;
    }
    return false;
}

// A car with a wheel and pedals: what a plugin tells them counts, and else the game's driver moves them, when he has a task. He follows the road, and slows
// down for its corners. The player drives like him, but with a heavy foot. Gas below 0 is the reverse gear.
static void handDrive(World& w, double dt) {
    if (w.task && (w.action || w.leg)) return drive(w, dt);
    const auto told = [&](int i) { return w.toldFor[i] > 0; };
    const bool his = w.task || w.plays;
    if (w.nway && std::hypot(w.way[w.onWay].x - w.x, w.way[w.onWay].y - w.y) < 6 + std::fabs(w.v) / 3 && w.onWay < w.nway - 1) w.onWay++;
    const double tx = w.nway ? w.way[w.onWay].x : w.x + 20 + w.v, ty = w.nway ? w.way[w.onWay].y : w.plays ? 3 * std::sin(T) : 0;
    const double k[] = {0.2, 0.18, 0.15, 0.085, 0.065, 0.06, 0.057, 0.055, 0.052, 0.05, 0.05, 0.05}, at = std::fmin(std::fabs(w.v) / 5, 10.99);  // as in pilot.h
    const double full = (k[int(at)] + (k[int(at) + 1] - k[int(at)]) * (at - int(at))) * w.car.turns, off = std::remainder(std::atan2(ty - w.y, tx - w.x) - w.course, 2 * std::acos(-1.));
    const double wheel = std::fmax(-1, std::fmin(1, 2 * std::sin(off) / std::fmin(20 + std::fabs(w.v), std::fmax(20, std::hypot(tx - w.x, ty - w.y))) / full));
    const double steer = told(0) ? w.told[0] : his ? wheel : 0, most = w.car.holds / std::fmax(w.v * w.v, 9);
    const double means = w.plays ? 32 + 6 * std::sin(T / 3) : std::fmin(w.tv, w.nway ? 25 : 99);
    const double gas = told(1) ? w.told[1] : !his ? 0 : w.v < means ? 1 : 0, brake = w.noBrakes ? 0 : told(2) ? w.told[2] : !his ? 0 : w.v > means + 1 ? .6 : 0;
    w.steerNow = float(steer), w.gasNow = float(gas), w.brakeNow = float(brake);
    w.bend += float((std::fmax(-most, std::fmin(most, steer * full)) - w.bend) * std::fmin(1, dt / .13));
    const double strong = brake < .25 ? 1.6 * brake : brake < .5 ? .4 + 1.8 * (brake - .25) : .85 + .3 * (brake - .5);
    const double stops = (w.car.brakes * strong + (told(3) && w.told[3] > .5 ? 6 : 0) + .4) * dt, pulls = gas >= 0 ? 5.5 * std::fmax(0.05, 1 - std::fabs(w.v) / 62) * w.car.pulls * gas * (w.boosted ? 2.5 : 1) : w.v > -7 ? 4 * gas : 0;
    double v = w.v + pulls * dt;
    v = gas == 0 && std::fabs(v) < stops ? 0 : v - std::copysign(std::fmin(stops, std::fabs(v)), v);
    // What stands in its way stops it.
    if (w.railEnd && v * std::cos(w.course) != 0) {
        const double nose = w.x + std::copysign(w.car.length / 2, v) * std::cos(w.course), side = w.y + std::copysign(w.car.length / 2, v) * std::sin(w.course);
        if (nose > w.railFrom && nose < w.railTo && side + w.car.width / 2 > w.railY && side - w.car.width / 2 < w.railEnd) v = 0, w.v = 0;
    }
    if (v != 0 && drivesInto(w, v)) {
        if (std::fabs(w.v) > 1) w.hits++, w.hardest = std::fmax(w.hardest, std::fabs(w.v));
        v = 0;
    }
    w.v = float(v), w.turning = float(w.bend * v), w.course += float(w.turning * dt);
    w.x += float(std::cos(w.course) * v * dt), w.y += float(std::sin(w.course) * v * dt);
    for (float& f : w.toldFor) f = float(f - dt);
}

// The game's own auto-drive, in the cinematic camera.
static void gameDrives(World& w, double dt) {
    if (g_gameMeans) w.v = float(std::fmin(std::fmax(g_gameMeans(), w.v - 2.5 * dt), w.v + 2.5 * dt));
    else w.v = w.nativeV;
    w.x += float(w.v * dt);
}

// ---- Others who drive, and the GPS line --------------------------------------------------------------------------

static const World::Way* roadOf(const World& w, int road, int* n) { return *n = std::abs(road) == 2 ? w.nside : w.nway, std::abs(road) == 2 ? w.side : w.way; }

// Whether two cars touch, each with its middle, the way it points, and half its length and width.
struct Box { double x, y, gx, gy, l, w; };
static bool touch(const Box& a, const Box& b) {
    for (const auto& [x, y] : {std::pair{a.gx, a.gy}, {-a.gy, a.gx}, {b.gx, b.gy}, {-b.gy, b.gx}}) {
        const auto reach = [&](const Box& c) { return c.l * std::fabs(c.gx * x + c.gy * y) + c.w * std::fabs(c.gx * y - c.gy * x); };
        if (std::fabs((b.x - a.x) * x + (b.y - a.y) * y) > reach(a) + reach(b)) return false;
    }
    return true;
}
static Box boxOf(const World& w) { return {w.x, w.y, std::cos(w.course), std::sin(w.course), w.car.length / 2, w.car.width / 2}; }

// They keep to their lane, and brake for who is in front of them only when it takes 6 m/s2 by then. That is always enough for one who stands there or brakes,
// and not for one who gets in their way.
static void othersDrive(World& w, double dt) {
    const Box own = boxOf(w);
    for (int i = 0; i < w.ncars; i++) {
        World::Car& c = w.cars[i];
        if (!c.road) continue;
        int n = 0;
        const World::Way* p = roadOf(w, c.road, &n);
        if (!c.along) c.along = spotOn(p, n, c.x, c.y).along;
        const int goes = c.road > 0 ? 1 : -1;
        double v = std::hypot(c.vx, c.vy), needs = 0;
        bool close = false;
        const auto ahead = [&](double along, double fast, double halfLength) {
            const double far2 = goes * (along - c.along), gap = std::fmax(far2 - halfLength - 2.4 - 1.5, 0.05);
            if (far2 > 0 && v > fast) needs = std::fmax(needs, (v * v - std::fmax(fast, 0) * std::fmax(fast, 0)) / (2 * gap));
            if (far2 > 0 && gap < .3) needs = 99;
            close |= far2 > 0 && gap < 1 + v / 2;
        };
        for (int j = 0; j < w.ncars; j++)
            if (const World::Car& o = w.cars[j]; j != i && o.road == c.road && std::fabs(o.off - c.off) < 1.8) ahead(o.along, std::hypot(o.vx, o.vy), 2.4);
        if (w.hands && std::hypot(w.x - c.x, w.y - c.y) < 200) {
            const Spot me = spotOn(p, n, w.x, w.y);
            const double along = std::fabs(me.gx * own.gx + me.gy * own.gy), across = std::fabs(me.gx * own.gy - me.gy * own.gx);
            if (std::fabs(me.off - c.off) < own.w * along + own.l * across + 1.2) ahead(me.along, goes * w.v * (me.gx * own.gx + me.gy * own.gy), own.l * along + own.w * across);
        }
        v = needs > 6 ? std::fmax(v - std::fmin(1.1 * needs, 10) * dt, 0) : needs > 1 || close ? v : std::fmin(v + 2.5 * dt, std::fmax(c.means, v - 2.5 * dt));
        c.along += float(goes * v * dt);
        if (c.along <= 0 || c.along >= lengthOf(p, n)) {  // the road's end: on along the main one, or away
            const Spot next = spotOn(w.way, w.nway, c.x, c.y);
            if (c.road == 2 && std::fabs(next.off) < w.wide + 3) c.road = 1, c.along = next.along, c.off = next.off, p = roadOf(w, 1, &n);
            else { c = {-9000, -900, 0, 0}; continue; }
        }
        Spot way;
        const World::Way at = placeOn(p, n, c.along, c.off, &way);
        c.x = at.x, c.y = at.y, c.nx = goes * way.gx, c.ny = goes * way.gy, c.vx = float(c.nx * v), c.vy = float(c.ny * v);
    }
}

static void countHits(World& w) {
    const Box own = boxOf(w);
    for (int i = 0; i < w.ncars; i++) {
        World::Car& c = w.cars[i];
        const double v = std::hypot(c.vx, c.vy);
        const bool touches = touch(own, {c.x, c.y, c.road ? c.nx : v > .5 ? c.vx / v : 1, c.road ? c.ny : v > .5 ? c.vy / v : 0, 2.4, 1});
        if (touches && !c.touches) w.carHits++, w.backHits += w.v < -.3f;
        c.touches = touches;
    }
}

// The GPS line from a place on one of the roads to the pin, a point every 15 m: along that road, or back along the side road, and then along the main one.
static void leads(World& w, int road, float along, bool back = false) {
    w.nroute = w.passed = 0, w.offFor = 0;
    const auto add = [&](const World::Way* p, int n, float from, float to) {
        for (float s = from; w.nroute < int(std::size(w.route)); s += to > from ? 15.f : -15.f) {
            const bool last = to > from ? s >= to : s <= to;
            const World::Way at = placeOn(p, n, last ? to : s, 0);
            if (!w.nroute || std::hypot(at.x - w.route[w.nroute - 1].x, at.y - w.route[w.nroute - 1].y) > 1) w.route[w.nroute++] = at;
            if (last) break;
        }
    };
    if (road == 2) {
        const float end = back ? 0 : lengthOf(w.side, w.nside);
        add(w.side, w.nside, along, end);
        const World::Way at = placeOn(w.side, w.nside, end, 0);
        along = spotOn(w.way, w.nway, at.x, at.y).along;
        if (std::hypot(at.x - w.wx, at.y - w.wy) < 20) return;  // the pin is at its end
    }
    add(w.way, w.nway, along, spotOn(w.way, w.nway, w.wx, w.wy).along);
}

static void gpsGoesOn(World& w, double dt) {
    if (!w.nroute && (w.patience || w.jumps) && w.nway) leads(w, 1, spotOn(w.way, w.nway, w.x, w.y).along);
    if (!w.nroute) return;
    const float off = std::fabs(spotOn(w.route + w.passed, w.nroute - w.passed, w.x, w.y).off);
    while (w.passed < w.nroute - 2 && std::fabs(spotOn(w.route + w.passed + 1, w.nroute - w.passed - 1, w.x, w.y).off) <= off + .01f &&
           std::hypot(w.route[w.passed + 1].x - w.x, w.route[w.passed + 1].y - w.y) < 60) w.passed++;
    w.shift = w.jumps ? float(4 * std::lround(std::sin(std::floor(T / w.jumps) * std::acos(0.)))) : 0;
    w.offFor = off > 15 ? w.offFor + float(dt) : 0;
    if (!w.patience || w.offFor < w.patience) return;
    const Spot main = spotOn(w.way, w.nway, w.x, w.y), side = w.nside ? spotOn(w.side, w.nside, w.x, w.y) : Spot{0, 1e9f, 1, 0};
    const bool bySide = std::fabs(side.off) - w.sideWide < std::fabs(main.off) - w.wide;
    leads(w, bySide ? 2 : 1, bySide ? side.along : main.along, w.turnBack), w.reroutes++;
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
        else if (w.hands) handDrive(w, dt);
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
        othersDrive(w, dt), gpsGoesOn(w, dt);
        for (int c = 0; c < w.ncars; c++) {
            if (!w.cars[c].road) w.cars[c].x += float(w.cars[c].vx * dt), w.cars[c].y += float(w.cars[c].vy * dt);
            g_touched |= std::fabs(w.cars[c].x - w.x) < 4.6 && std::fabs(w.cars[c].y - w.y) < 1.9;
        }
        if (w.hands) countHits(w);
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
    if (const char* all = getenv("LOGS")) if (FILE* out = fopen(all, "a")) fprintf(out, "== %s\n%s\n", name, logText().c_str()), fclose(out);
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
