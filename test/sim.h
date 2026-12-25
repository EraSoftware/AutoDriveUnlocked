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
    // The road: `corner` is where it turns north, `way` a line of its own, `gap` how far short of the pin it ends, `wide` how far it goes to each side
    // where the game tells that, `loaded` how far from the car the game knows its roads (0: everywhere), `apart` how far its road points are from each
    // other, on a motorway with another side then, `twoWay`: others come towards him on the left.
    bool gps, roads, noRoute, cutLine, noMesh, twoWay; int slot; float corner, gap, line, limit, nodeLimit, slope, drop, wide, loaded, apart;
    struct Way { float x, y; } way[80]; int nway, onWay;
    // Around it: other cars (without a driver where they are parked), a roof, a car on the pin, water, a wall so far from the middle on both sides. The
    // game names the cars within `sight`; `otherList`: its list of all of them is something else.
    struct Car { float x, y, vx, vy; } cars[24]; int ncars; bool parked, pond, waterFar, roof, wreck, atLights, otherList; float sight, turning, wall;
    float roofX, roofY, roofR, carX, carY;
    // The player and the game.
    bool seat, mission, dead, fade, frozen, focus, moved, allowed, gas, duckKey, exitOff;
    bool cine, native, nativeBlocked, refuse; float nativeV; int clock; uint64_t missing;
    VhPad pad; bool noPad, deaf;
    // What is on the screen. `list`: the speed in the brackets of the game's own list; 0 when that isn't there. `noWords`: the game's words aren't loaded.
    int errors, calls, notices, subtitles; char subtitle[128]; long sleep; bool noPrompt, noLabels, noWords, otherGame; int list;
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
inline double offRoad(const World& w, float x, float y) {  // m from the middle of the road
    if (!w.nway) return std::fabs(y);
    const World::Way *b = &w.way[stretchOf(w, x, y)], *a = b - 1;
    const double dx = b->x - a->x, dy = b->y - a->y, k = std::fmax(0, std::fmin(1, ((x - a->x) * dx + (y - a->y) * dy) / (dx * dx + dy * dy)));
    return std::hypot(a->x + dx * k - x, a->y + dy * k - y);
}
