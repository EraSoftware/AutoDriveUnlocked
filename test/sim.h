// The simulated game behind the stand-in ViceHook.dll: what the tests set, and what they look at.
#pragma once
#include <cmath>
#include "main.h"
struct World {
    uint64_t model = 0xABCDEF0123456789ull;  // of the player's vehicle: the full 64-bit key
    const char* kind; float x, y, z, v, across, top; bool hasWp; float wx, wy;  // across: m/s to the side
    // The driver: his task, how fast and by which rules, and one of the game's own moves with the seconds it still takes. `byRoad`: to a point, along
    // the roads; `gpsTask`: along the GPS line; `leg`: over open ground.
    bool task, gpsTask, byRoad, landing; float tx, ty, tv; uint64_t style, styles; int tasks, leg; float straight;
    int action, actions[32]; float actionFor;
    float bold, raceMod; int bolds; bool racing, smooth;
    float gasNow, brakeNow, pull;  // his pedals (0: 0.75 of the gas), and m/s2 that he gains with it (0: 6)
    bool passer;                   // he gets past slower cars by himself, as long as he is asked for much more than they do
    bool blocked, reverseBroken; float wedge;  // he can't move; none of the moves backs up; he can't get past that x but by a way around
    bool deadEngine, engineOff, saysOff; int starts;  // it only rolls until the engine is started, and the game says so; it always says so; the starts
    bool nitrous, usedUp, boosted; int boosts;  // it has nitrous, and that is lit now; the presses
    bool strays, beeline;          // his own way leads away from his point; he goes straight for it, over open ground
    bool allRoad, noRoad;          // the game says that every point is on a road, or none
    // `turner`: it turns as a car does, not on the spot: `course` is the way it goes, and `slide` how far from that its nose points, which grows while its
    // tires are `loose`. `slides`: how often they were; `hops`: a wheel is off the ground.
    bool turner, loose, hops; int slides; float course, slide;
    // `hands`: the car is driven by its wheel and pedals, whoever moves them. In which ways a plugin can tell them something: the sum of 1 << way for each of
    // the plugin's own ways. `told` is that, for `toldFor` more seconds, and `toldWay` how; `taken` says its inputs are taken over. `plays`: the player drives.
    // `shy`: what the wheel reads is less than it was told when the car is fast, as in the game.
    // `car`: how much it turns for its steering (below 0: the other way round), what it holds, how it brakes and pulls, and its length, width and height.
    int hands; float told[4], toldFor[4]; bool taken, noBrakes, noSize, plays, shy; float steerNow, bend; int toldWay, clears;
    struct Made { float turns, holds, brakes, pulls, length, width, height; } car;
    // The road: `corner` is where it turns north, `way` a line of its own, `gap` how far short of the pin it ends, `wide` how far it goes to each side
    // where the game tells that, `loaded` how far from the car the game knows its roads (0: everywhere), `apart` how far its road points are from each
    // other, on a motorway with another side then, `twoWay`: others come towards him on the left.
    bool gps, roads, noRoute, cutLine, noMesh, twoWay; int slot; float corner, gap, line, limit, nodeLimit, slope, drop, wide, loaded, apart;
    struct Way { float x, y; } way[80]; int nway, onWay;
    // Around it: other cars (without a driver where they are parked), a roof, a car on the pin, water, a wall so far from the middle on both sides. The
    // game names the cars within `sight`; `otherList`: its list of all of them is something else.
    // Where a car has a `road` (1: the main one, 2: `side`, and below 0 against the way that the road's points go), somebody drives it along that, `off` m to the left of its middle and with `means` m/s, and brakes late for
    // who is in front of him. `along`: how far he is; `nx`, `ny`: which way he points; `touches`: he and the player's car do.
    struct Car { float x, y, vx, vy; int road; float off, means, along, nx, ny; bool touches; } cars[40]; int ncars; bool parked, pond, waterFar, roof, wreck, atLights, otherList; float sight, turning, wall;
    float roofX, roofY, roofR, carX, carY;
    // A guardrail across a median: everything further left than `railY` from `railFrom` to `railTo`, but only as far as `railEnd`. And things that stand on
    // the road, each 'c'one, 'p'erson or p'o'st.
    // `named`: rays name the cars only so far away (0: everywhere), and further off they are like a part of the map; `seated`: rays meet who sits in them too.
    // `edge`: so far to the left of the middle the ground ends, as beside a bridge; and further than `loadedTo` from the car there is only ground near the middle.
    // `tank`: how full the nitrous is, where that isn't endless: it burns down in 2.5 s and takes 20 s to fill up; `lowest`: how full it was at least when it was lit.
    float edge, loadedTo; bool tanked; float tank, lowest;
    float named; bool seated; float ghost;  // and from there on, for 14 m, rays across the road meet something that isn't there
    float railFrom, railTo, railY, railEnd;
    struct Thing { float x, y; char kind; } things[8]; int nthings;
    // Another road, `side`, that goes `sideWide` to each side and branches off the main one, which is `way` then. Where its end is by the main road it leads onto that.
    Way side[40]; int nside; float sideWide;
    // What stops a car: barriers from one point to another, and posts, where both are the same. How often the car drove into one, and how fast at most; how
    // often it and another car touched, and how often of these it was going backwards.
    struct Solid { float ax, ay, bx, by; } solids[40]; int nsolids, hits, carHits, backHits; float hardest;
    // The GPS line as the game has it, which is another thing than the road: `route`, of which the car has passed what is before `passed`. It stays as it is until the
    // car was more than 15 m from it for `patience` s (0: for good). Then it leads from the car along the road that it is on, and from its end along the main road
    // to the pin; with `turnBack` the other way, to where the side road begins. `jumps`: every so many s it moves over by 4 m, and back. `reroutes`: how often it was new.
    Way route[400]; int nroute, passed, reroutes; float patience, offFor, jumps, shift; bool turnBack;
    // The player and the game.
    bool seat, mission, dead, fade, frozen, focus, moved, allowed, gas, duckKey, exitOff;
    bool cine, native, nativeBlocked, refuse; float nativeV; int clock; uint64_t missing;
    VhPad pad; bool noPad, deaf;
    // What is on the screen. `list`: the speed in the brackets of the game's own list; 0 when that isn't there. `noWords`: the game's words aren't loaded.
    int rays; int errors, calls, notices, subtitles; char subtitle[128]; long sleep; bool noPrompt, noLabels, noWords, otherGame; int list;
    struct Shown { int handle; char text[96]; uint32_t buttons[4]; int count; } start, speeds, skip, takeOver; int prompts, nodeAsks;
};
constexpr float kOwnSide = -4, kOtherSide = 14;  // of a motorway: where the middle of each is, m to the left of the GPS line
// The stretch of a road with a line of its own that a point is on: the corner at its end.
inline int stretchOf(const World& w, float x, float y) {
    int end = 1;
    float nearest = 1e9f;
    for (int i = 1; i < w.nway; i++) {
        const float ax = w.way[i - 1].x, ay = w.way[i - 1].y, dx = w.way[i].x - ax, dy = w.way[i].y - ay;
        const float k = std::fmax(0.f, std::fmin(1.f, ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy))), away = std::hypot(ax + dx * k - x, ay + dy * k - y);
        if (away < nearest) nearest = away, end = i;
    }
    return end;
}
// A place on a line: m along it, m to the left of it (from its ends: how far away that is), and which way it goes there.
struct Spot { float along, off, gx, gy; };
inline Spot spotOn(const World::Way* p, int n, float x, float y) {
    Spot spot = {0, 1e9f, 1, 0};
    float s = 0;
    for (int i = 1; i < n; i++) {
        const float dx = p[i].x - p[i - 1].x, dy = p[i].y - p[i - 1].y, l = std::hypot(dx, dy), tx = x - p[i - 1].x, ty = y - p[i - 1].y;
        const float k = std::fmax(0.f, std::fmin(1.f, (tx * dx + ty * dy) / (l * l))), away = std::hypot(tx - dx * k, ty - dy * k);
        if (away < std::fabs(spot.off)) spot = {s + k * l, std::copysign(away, dx * ty - dy * tx), dx / l, dy / l};
        s += l;
    }
    return spot;
}
inline World::Way placeOn(const World::Way* p, int n, float along, float off, Spot* spot = nullptr) {
    int i = 1;
    float l = std::hypot(p[1].x - p[0].x, p[1].y - p[0].y);
    while (along > l && i < n - 1) along -= l, i++, l = std::hypot(p[i].x - p[i - 1].x, p[i].y - p[i - 1].y);
    const float gx = (p[i].x - p[i - 1].x) / l, gy = (p[i].y - p[i - 1].y) / l;
    if (spot) spot->gx = gx, spot->gy = gy;
    return {p[i - 1].x + gx * along - gy * off, p[i - 1].y + gy * along + gx * off};
}
inline float lengthOf(const World::Way* p, int n) {
    float l = 0;
    for (int i = 1; i < n; i++) l += std::hypot(p[i].x - p[i - 1].x, p[i].y - p[i - 1].y);
    return l;
}
inline bool onSide(const World& w, float x, float y) { return w.nside && std::fabs(spotOn(w.side, w.nside, x, y).off) < w.sideWide; }
inline double offRoad(const World& w, float x, float y) {  // m from the middle of the road
    if (!w.nway) return std::fabs(y);
    const World::Way *b = &w.way[stretchOf(w, x, y)], *a = b - 1;
    const double dx = b->x - a->x, dy = b->y - a->y, k = std::fmax(0, std::fmin(1, ((x - a->x) * dx + (y - a->y) * dy) / (dx * dx + dy * dy)));
    return std::hypot(a->x + dx * k - x, a->y + dy * k - y);
}
