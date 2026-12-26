// A stand-in for ViceHook.dll with a small simulated world, so the finished .asi can be run without the game. The natives answer from that world
// and check what they are given; one that isn't here, or that has other arguments in the game, is an error.
#define VICEHOOK_BUILDING
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include "sim.h"
static const struct { uint64_t id; int cells; } kCells[] = {
#include "cells.inc"
};
static World W;
static std::map<uint64_t, int> g_cells;
static std::map<uint64_t, std::function<void(uint64_t*, uint64_t*)>> N;
static void* g_main; static void* g_fiber; static void (*g_entry)();
static KeyboardHandler g_kb;
static uint64_t g_id, g_args[64], g_ret[16]; static int g_n;
static float F(uint64_t c) { float f; memcpy(&f, &c, 4); return f; }
static uint64_t C(float f) { uint64_t c = 0; memcpy(&c, &f, 4); return c; }
static void V(uint64_t* a, float* x, float* y, float* z) { memcpy(x, a, 4); memcpy(y, (char*)a + 4, 4); memcpy(z, a + 1, 4); }
static bool PED(uint64_t* a) { return a[0] == 0x11 && a[1] == 0x12; }
static bool VEH(uint64_t* a) { return a[0] == 0x21 && a[1] == 0x22; }
static void need(bool ok, const char* what) { if (!ok) { W.errors++; printf("  BAD CALL %016llx: %s\n", (unsigned long long)g_id, what); } }
static float H(float x) { return W.slope * x; }  // a hill along the road
static bool land(float, float y) { return y > -1000; }
static double dist(float x, float y) { return std::hypot(W.x - x, W.y - y); }
static void task(float x, float y, float v, bool landing = false) { W.tasks++; W.task = true, W.gpsTask = W.byRoad = false, W.action = 0, W.tx = x, W.ty = y, W.tv = v, W.landing = landing, W.leg = 0; }
static bool pond(float x, float y) { return W.pond && std::hypot(x - W.wx, y - W.wy) < 20; }
// Control names from the game's enum dump, by the hash its control natives take: the joaat of the name in lower case.
static uint32_t joaat(const char* s) { uint32_t h = 0; for (; *s; s++) h += uint32_t(tolower(*s)), h += h << 10, h ^= h >> 6; h += h << 3, h ^= h >> 11; return h + (h << 15); }
static std::map<uint32_t, std::string> kControls;
static void controls() {
    for (const char* n : {
#include "controls.inc"
         }) kControls[joaat(n)] = n;
    // The hashes VISE and ViceHook use in the real game.
    const struct { uint32_t hash; const char* name; } known[] = {{0x22A3B800, "INPUT_SCRIPT_RRIGHT"}, {0x1AF81D9E, "INPUT_SCRIPT_PAD_LEFT"}, {0x3B24C470, "INPUT_CONTEXT_B"}, {0x63A0D258, "INPUT_VEH_HORN"}, {0xFEFAB9B4, "INPUT_VEH_EXIT"}, {0x5181713D, "INPUT_CONTEXT_A"}};
    for (auto& k : known) need(kControls.count(k.hash) && kControls[k.hash] == k.name, k.name);
}
// By the names in the game's list: StopForCars, StopForPeds, SteerForCars, 8 as in GTA V, SteerForPeds, SteerForObjects, StopAtLights, GoOffRoadWhenAvoiding, DriveIntoOncomingTraffic,
// 0x4000 RespectSpeedLimits, 0x8000 GoOncomingWhenAvoiding, 0x80000 UseShortCutLinks, ChangeLanes. RespectSpeedLimits is for roads whose limit the game doesn't tell. Out of a jam, Speeds 1 to 3 may swerve and leave the road as well.
// Speed 4 may always be told to use the lanes of oncoming traffic and the roadside. Lots and alleys only belong to the GPS route.
static const uint64_t kCalm = 1 | 2 | 8 | 32 | 0x80 | 0x80000 | 0x100000, kKeepsLimit = 0x4000, kOutOfIt = 4 | 0x100, kWild = 4 | 8 | 32 | 0x100000, kAnywhere = 0x100 | 0x8200, kRoute = 0x4000000;
static bool STYLE(uint64_t style) {
    if (!(style & 1)) {
        style |= 0x100000;  // between two walls he isn't told to change lanes
        if (!(style & 4) && W.v > 11) return false;  // that one is only left out where he is slow
        return ((style | 4) & ~kAnywhere) == (style & kRoute ? kWild | kRoute | 0x80000 : kWild);
    }
    style &= ~kRoute;
    return style == kCalm || style == (kCalm | kOutOfIt) || (W.limit <= 0 && (style == (kCalm | kKeepsLimit) || style == (kCalm | kKeepsLimit | kOutOfIt)));
}
// Over open ground: for cars and people he stops, but at Speed 4 people don't count.
static bool OFFROAD(uint64_t style) { return style == 0x13F || style == (0x13F & ~(2 | 16)); }
static int lineCount() {  // of the GPS line's points: no more than 450, and it ends at the pin
    const float from = W.cutLine ? std::floor(W.x / W.line) * W.line : 0;
    return W.cutLine && W.wx - from < 449 * W.line ? std::max(2, int((W.wx - from) / W.line) + 1) : 450;
}
static bool g_pressed;
static float g_ray[6];
static uint64_t g_without[2];
static int THING(uint64_t* a) { return a[1] == 0x22 && a[0] >= 0x500 && a[0] < 0x500u + W.nthings ? int(a[0] - 0x500) : -1; }
static uint64_t g_list[5 + 2 * 32];
static int CAR(uint64_t* a) { return a[1] == 0x22 && a[0] >= 0x100 && a[0] < 0x100u + W.ncars ? int(a[0] - 0x100) : -1; }
static int DRIVER(uint64_t* a) { return a[1] == 0x22 && a[0] >= 0x300 && a[0] < 0x300u + W.ncars ? int(a[0] - 0x300) : -1; }
static void forward(float* f) {  // the way the car faces: along the road
    float x = W.wx, y = W.wy;
    if (W.corner && W.x < W.corner - 1.5f) x = W.x + 1, y = W.y;
    if (W.nway) x = W.way[W.onWay].x, y = W.way[W.onWay].y;
    const float d = std::fmax(0.01f, std::hypot(x - W.x, y - W.y));
    f[0] = (x - W.x) / d, f[1] = (y - W.y) / d, f[2] = f[3] = 0;
}
static void facing(float* f, float off) {  // the way the car itself points, `off` from the way it goes
    if (!W.turner) return forward(f);
    f[0] = std::cos(W.course + off), f[1] = std::sin(W.course + off), f[2] = f[3] = 0;
}
static float heading(float x, float y) {  // of the road by a point, the way that the trip goes
    if (!W.nway) return W.corner && x > W.corner - 1 ? 0 : -1.5708f;
    const World::Way* const end = &W.way[stretchOf(W, x, y)];
    return std::atan2(end[-1].x - end->x, end->y - end[-1].y);
}
static void motorway(float x, float* point) {  // the nearest of its road points, which may be one of the other side
    if (!W.apart) return;
    const float own = std::round(x / W.apart) * W.apart, other = own + (x > own ? .5f : -.5f) * W.apart;
    const bool across = std::hypot(other - x, kOtherSide) < std::hypot(own - x, kOwnSide);
    point[0] = across ? other : own, point[1] = across ? kOtherSide : kOwnSide;
}
// Where there is a side road, both roads have their points in the middle, 20 m from each other as in the game, and so near no other: the `nth` nearest, and its heading.
static World::Way node(float x, float y, int nth, float* heading) {
    std::map<float, std::pair<World::Way, float>> all;
    for (const auto& [p, n] : {std::pair{W.way, W.nway}, std::pair{W.side, W.nside}})
        for (float s = 0, l = lengthOf(p, n); s <= l; s += 20) {
            Spot goes;
            const World::Way at = placeOn(p, n, s, 0, &goes);
            all[std::hypot(at.x - x, at.y - y)] = {at, std::atan2(-goes.gx, goes.gy)};
        }
    auto it = all.begin();
    while (--nth > 0 && std::next(it) != all.end()) it++;
    *heading = it->second.second;
    return it->second.first;
}
static World::Way routePoint(int i) {  // of the GPS line where that is one of its own
    const World::Way p = W.route[W.passed + i];
    if (!W.shift) return p;
    const World::Way a = W.route[std::max(W.passed + i - 1, 0)], b = W.route[std::min(W.passed + i + 1, W.nroute - 1)];
    const float dx = b.x - a.x, dy = b.y - a.y, l = std::hypot(dx, dy);
    return {p.x - dy / l * W.shift, p.y + dx / l * W.shift};
}
// The game's own list of speeds: a prompt whose words stand behind a label, and the prompts on the screen as the game keeps them in its memory.
static std::map<uint32_t, std::string> g_labels, g_changed;
static const uint32_t kListLabels[4] = {0, 0x5A3C11E1, 0x7B20F4D2, 0x1C9E8893};
static const char* const kListWords[4] = {"", "Speed ~h~[1]~s~ 2 3", "Speed 1 ~h~[2]~s~ 3", "Speed 1 2 ~h~[3]~s~"};
static uint8_t* g_image;
alignas(16) static uint8_t g_manager[0x1000], g_rows[8][0x400], g_linked[8][0xD00];
static uint64_t g_onScreen[64];
template <class T> static void put(void* at, size_t offset, T value) { memcpy(static_cast<uint8_t*>(at) + offset, &value, sizeof value); }
static void memory() {
    if (!g_image) {
        static const uint8_t code[] = {0x48, 0x8B, 0x05, 0xAA, 0xFC, 0x78, 0x06, 0x8B, 0x88, 0xF4, 0x0B, 0x00, 0x00, 0x48, 0x8B, 0x90, 0xF8, 0x0B, 0x00, 0x00, 0xE8, 0xC0, 0xF0, 0x99, 0xFC};
        g_image = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0xAC00000, MEM_RESERVE, PAGE_NOACCESS));
        for (size_t page : {0x4224000, 0xA9B3000, 0xABBE000}) VirtualAlloc(g_image + page, 0x1000, MEM_COMMIT, PAGE_READWRITE);
        memcpy(g_image + 0x4224167, code, sizeof code);
        put(g_image, 0xA9B3E18, static_cast<void*>(g_manager));
        put(g_manager, 0xBF0, 64u), put(g_manager, 0xBF8, static_cast<void*>(g_onScreen));
    }
    uint32_t count = 0;
    const auto add = [&](uint32_t hash, const char* words, uint32_t label, const uint32_t* buttons, int many) {
        uint8_t *row = g_rows[count], *linked = g_linked[count];
        memset(row, 0, sizeof g_rows[0]), memset(linked, 0, sizeof g_linked[0]);
        put(row, 0x24, hash), put(row, 0xDC, uint8_t(0x10)), put(row, 0x1F0, static_cast<void*>(linked));
        memcpy(linked + 0x30, buttons, 4 * many), put(linked, 0x40, many), put(linked, 0xB48, label);
        strcpy(reinterpret_cast<char*>(linked) + 0xB50, words);
        g_onScreen[count++] = reinterpret_cast<uint64_t>(row);
    };
    const uint32_t both[] = {joaat("INPUT_CONTEXT_LT"), joaat("INPUT_CONTEXT_RT")};
    if (W.list) add(0x2222, g_changed.count(kListLabels[W.list]) ? g_changed[kListLabels[W.list]].c_str() : kListWords[W.list], W.noLabels ? 0 : kListLabels[W.list], both, 2);
    for (const World::Shown* p : {&W.start, &W.speeds, &W.skip, &W.takeOver}) if (p->handle) add(0x3333, p->text, 0, p->buttons, p->count);
    g_onScreen[count] = 0, put(g_manager, 0xBF4, count);
}
// The game's own list of all vehicles, as VISE's notes and ViceHook have it: 0x100 bytes for each, and a position in sectors of 32 m. Two of
// three places are free; the one after each vehicle still has what was there: the same one, 80 m further.
static uint8_t g_vehicles[0x40], g_places[140][0x100], g_models[2][0x80];
static uint32_t g_states[140];
// A car's wheel and pedals are told something in one of the plugin's ways.
static void told(int i, float v, float seconds, int way) { if (W.hands >> way & 1) W.told[i] = v, W.toldFor[i] = seconds, W.toldWay = way; }
static void inputTold(uint64_t action, float value, int ms) {
    const uint32_t keys[] = {0x74D5E091, 0xEA0151DC, 0x0E83633C, 0x281E61A5};
    for (int i = 0; i < 4; i++) if (uint32_t(action >> 32) == keys[i]) told(i, value, ms / 1000.f, 1);
}
#include "fake_inputs.inc"
static void vehicles() {
    inputsMemory();
    put(g_image, 0xABBE8C8, static_cast<void*>(g_vehicles));
    put(g_vehicles, 0, static_cast<void*>(g_places)), put(g_vehicles, 8, 0x100u), put(g_vehicles, 0xC, uint32_t(std::size(g_places))), put(g_vehicles, 0x10, 1u + W.ncars);
    put(g_vehicles, 0x28, static_cast<void*>(g_states)), put(g_vehicles, 0x30, 0x1FFFFu);
    put(g_models[0], 0x60, W.model), put(g_models[1], 0x60, uint64_t(0xCA5));
    for (uint32_t i = 0; i < std::size(g_states); i++) g_states[i] = i + 1;
    for (int i = -1; i < W.ncars; i++) {
        uint8_t* const place = g_places[3 * (i + 2)];
        g_states[3 * (i + 2)] = 0x20000u * uint32_t(i + 2) | 0x1FFFF;
        const float x = i < 0 ? W.x : W.cars[i].x, y = i < 0 ? W.y : W.cars[i].y, sx = std::floor(x / 32), sy = std::floor(y / 32);
        put(place, 0x20, static_cast<void*>(g_models[i >= 0]));
        put(place, 0x70, x - 32 * sx + (W.otherList ? 500 : 0)), put(place, 0x74, y - 32 * sy), put(place, 0x78, W.z + H(x)), put(place, 0x7C, int16_t(sx)), put(place, 0x7E, int16_t(sy));
        memcpy(place + 0x100, place, 0x100), put(place + 0x100, 0x70, x - 32 * sx + 80);
    }
}
static void setup() {
    controls();
    for (int i = 1; i <= 3; i++) g_labels[kListLabels[i]] = kListWords[i];
    g_labels[0x44556677] = "Drive 1 mile", g_labels[0x3333] = "Speed";
    memory();
    for (auto& c : kCells) g_cells[c.id] = c.cells;
#define ON(id) N[id] = [](uint64_t* a, uint64_t* r)
#define U (void)a, (void)r
    ON(0xCE552407408387F8) { U; r[0] = W.cine; };
    ON(0xBD224F14ACBC17C1) { U; r[0] = W.native; };
    ON(0xDE8BEF85898FC871) { U; W.nativeBlocked = a[0]; if (a[1]) W.native = false; };
    ON(0x6A8DA5B50C5DE432) { U; need(a[0] == 0, "pad 0");
        const auto c = kControls.find(uint32_t(a[1])); need(c != kControls.end(), "a control the game doesn't have");
        if (c == kControls.end()) return;
        const std::string& n = c->second; const VhPad& p = W.pad;
        if (W.deaf) return;  // the game keeps the buttons to itself
        if (n == "INPUT_VEH_DUCK") r[0] = W.duckKey || (p.buttons & 0x2000);
        else if (n == "INPUT_VEH_ACCELERATE") r[0] = W.gas || p.rightTrigger > 127;
        else if (n == "INPUT_VEH_BRAKE") r[0] = p.leftTrigger > 127;
        else if (n == "INPUT_SCRIPT_RRIGHT") r[0] = (p.buttons & 0x2000) != 0;
        else if (n == "INPUT_SCRIPT_RUP") r[0] = (p.buttons & 0x8000) != 0;
        else if (n == "INPUT_SCRIPT_RT") r[0] = p.rightTrigger > 127;
        else if (n == "INPUT_SCRIPT_LT") r[0] = p.leftTrigger > 127; };
    ON(0xACD84A9C13C36472) { U; const auto c = kControls.find(uint32_t(a[1])); need(a[0] == 0 && c != kControls.end(), "a control the game doesn't have");
        if (c != kControls.end() && !W.deaf) r[0] = C((c->second == "INPUT_SCRIPT_LEFT_AXIS_X" ? W.pad.thumbLX : W.pad.thumbLY) / 32767.f); };
    ON(0xEC17F3A2877D9F8F) { U; r[0] = W.allowed; };
    // These have no effect here, or no result to speak of.
    for (uint64_t id : {0xBA3B9AE430D463F9ull, 0xFBD03A3C4E6A0057ull, 0x3888A0D530BA20AFull, 0xAD6886E212DF34E0ull, 0x63C1863CA574FEE6ull, 0x9D5FCC36F5C8DF0Eull, 0xEF04CB3267A60B06ull,
                        0xFE1F80AD8D9CCCDAull})
        N[id] = [](uint64_t*, uint64_t*) {};
    ON(0x6471F11FF69D8A77) { U; r[0] = 0x11, r[1] = 0x12; };
    ON(0x7736AFC7CCE82124) { U; need(PED(a), "ped"); r[0] = W.dead; };
    ON(0xE5D157829F6B52FE) { U; need(PED(a) || DRIVER(a) >= 0 || THING(a) >= 0, "ped"); if (THING(a) >= 0) return; r[0] = PED(a) ? 0x21 : 0x100 + DRIVER(a), r[1] = 0x22; };
    ON(0x8F49AC9944BF22DD) { U; need((VEH(a) || CAR(a) >= 0) && int(a[2]) == -1, "seat"); if (VEH(a) ? W.seat : !W.parked) r[0] = VEH(a) ? 0x11 : 0x300 + CAR(a), r[1] = VEH(a) ? 0x12 : 0x22; };
    ON(0xD1F0E9882BD42914) { U; r[0] = PED(a) || VEH(a) || CAR(a) >= 0 || THING(a) >= 0 || (DRIVER(a) >= 0 && !W.parked); };
    ON(0x6DEF2C9A2589560C) { U; need(VEH(a) || CAR(a) >= 0 || THING(a) >= 0 || DRIVER(a) >= 0, "veh"); r[0] = DRIVER(a) >= 0 ? 0x7000 + 0x70 : VEH(a) ? W.model : CAR(a) >= 0 ? 0xCA5 : 0x7000 + W.things[THING(a)].kind; };
    ON(0xA03313B33C26950B) { U; r[0] = VEH(a) || CAR(a) >= 0; };
    ON(0xD225B15A307E896E) { U; r[0] = PED(a) || DRIVER(a) >= 0 || (THING(a) >= 0 && W.things[THING(a)].kind == 'p'); };
#define MODEL(id, k) ON(id) { U; need(a[0] == W.model, "the full 64-bit model key"); r[0] = !strcmp(W.kind, k); }
    MODEL(0x535078529427C5E3, "plane"); MODEL(0x6241EB3F464A92E9, "heli"); MODEL(0xB9874E62FB539C94, "jetski"); MODEL(0xA48BC4EA86630383, "boat"); MODEL(0x3E120E8B03F73707, "train");
    MODEL(0x53852E42645E00E9, "car"); MODEL(0xDEDA33888CCE42E0, "bike"); MODEL(0xEAFCEB0E8164EABF, "quad"); MODEL(0xD7CA5AE9D45F5198, "cycle");
    ON(0x53BB98DC221A3EDA) { U; r[0] = !land(W.x, W.y) || (!strcmp(W.kind, "boat") && !W.moved); };
    ON(0x6C660BB25792A0F9) { U; const int i = CAR(a); need(VEH(a) || i >= 0, "veh"); const float x = i < 0 ? W.x : W.cars[i].x; float p[4] = {x, i < 0 ? W.y : W.cars[i].y, W.z + H(x), 0}; memcpy(r, p, 16); };
    ON(0x91D0AAF83DCF226A) { U; r[0] = C(1); };
    ON(0x5ACC207E04945AEF) { U; const int i = CAR(a); need(VEH(a) || i >= 0, "veh"); r[0] = C(i < 0 ? std::fabs(W.v) : std::hypot(W.cars[i].vx, W.cars[i].vy)); };
    ON(0xBE5526B5EF621C25) { U; need(VEH(a), "veh"); r[0] = W.roof; };
    ON(0x5F709C16F2C4A451) { U; r[0] = C(W.z - 10); };
    ON(0x6EAD60F401AD0CBB) { U; r[0] = C(W.top ? W.top : 60.f); };
    ON(0x3954A11BDFD4E440) { U; r[0] = W.hasWp; };
    ON(0x3C0878C4D64CF2F8) { U; float p[4] = {W.wx, W.wy, 0, 0}; memcpy(r, p, 16); };
    ON(0x12754704D63DB404) { U; r[0] = C(land(F(a[0]), F(a[1])) ? 10 : -5); };
    ON(0x9CE61954D5D63565) { U; need(!(a[2] & 15) && !(a[3] & 15), "aligned"); float x, y, z; V(a, &x, &y, &z); if (!W.focus && dist(x, y) > 300) return; const bool roof = W.roofR && std::hypot(x - W.roofX, y - W.roofY) < W.roofR && z > 18; const float g = 10 + H(x) - (std::fabs(y) > 4 ? W.drop : 0); if (z < g || (W.edge && (W.nway ? spotOn(W.way, W.nway, x, y).off : y) > W.edge) || (W.loadedTo && dist(x, y) > W.loadedTo && offRoad(W, x, y) > 3)) return; *(float*)a[2] = roof ? 18 : land(x, y) ? g : -5, r[0] = 1; };
    ON(0x03AC94F6EDA40B54) { U; need(VEH(a + 2), "veh"); float x, y, z; V(a, &x, &y, &z); r[0] = !W.noRoad && (W.allRoad || offRoad(W, x, y) < W.wide || onSide(W, x, y)); };
    ON(0x9749C5EA51F1FB46) { U; need(VEH(a), "veh"); float p[4] = {0, 0, W.turning, 0}; memcpy(r, p, 16); };
    ON(0x2FAB58182347222A) { U; need(a[0] && !(a[1] & 15) && !(a[2] & 15), "a model, aligned"); if (W.noSize) return; float *low = (float*)a[1], *high = (float*)a[2]; low[0] = -1, low[1] = -2.4f, low[2] = -.5f, high[0] = 1, high[1] = 2.4f, high[2] = 1; if (a[0] > 0x7000 && a[0] < 0x7080) low[0] = low[1] = -.2f, high[0] = high[1] = .2f, low[2] = 0, high[2] = a[0] == 0x7000 + 'c' ? 1 : 3; if (a[0] == W.model && W.car.length) low[0] = -W.car.width / 2, low[1] = -W.car.length / 2, high[0] = W.car.width / 2, high[1] = W.car.length / 2, high[2] = W.car.height - .5f; };
    ON(0x2FB102F52A8CC950) { U; need(VEH(a) && !(a[3] & 15), "the car, aligned"); const uint64_t k = a[2]; need(k == 0x74D5E091 || k == 0xEA0151DC || k == 0x0E83633C || k == 0x281E61A5, "an input"); *(float*)a[3] = k == 0x74D5E091 && W.hands ? (W.shy && W.v > 25 ? std::copysign(std::fmax(.55f * std::fabs(W.steerNow) - .025f, 0.f), W.steerNow) : W.steerNow) : k == 0x0E83633C ? W.brakeNow : k != 0xEA0151DC ? 0 : W.hands ? W.gasNow : W.gasNow ? W.gasNow : W.brakeNow ? 0 : .75f; r[0] = 1; };
    ON(0x67ECBD982B3D09A5) { U; const uint64_t keys[] = {0x74D5E091, 0xEA0151DC, 0x0E83633C, 0x281E61A5}; int i = 0; while (i < 4 && keys[i] != a[2]) i++; const float v = F(a[3]);
        need(VEH(a) && i < 4 && v <= 1 && v >= (i > 1 ? 0 : -1) && a[4] <= 1, "one of the car's inputs");
if (i >= 4) return;
        if (a[4]) told(i, v, .001f, 6);
        else if (W.taken) told(i, v, .001f, 5);
        else told(i, v, .001f, 2), i == 2 ? void() : told(i, v, .001f, 3); };
    ON(0xA1F1DEE0AEDBD5CF) { U; const float v = F(a[2]); need(VEH(a) && v >= 0 && v <= 1, "brakes"); if (v > 0) told(2, v, .001f, 3); };
    ON(0x045C4FA1175DA798) { U; need(a[0] == 0 && kControls.count(uint32_t(a[1])), "a control the game doesn't have"); const std::string& n = kControls[uint32_t(a[1])]; const float v = F(a[2]); if (W.task) return;
        if (n == "INPUT_VEH_MOVE_LR") told(0, -v, .001f, 4); else if (n == "INPUT_VEH_ACCELERATE") told(1, v, .001f, 4), W.gas = v > .5f; else if (n == "INPUT_VEH_BRAKE") told(2, v, .001f, 4); r[0] = 1; };
    ON(0x25E1A7CCE49C0CF5) { U; need(VEH(a) && a[2] <= 1, "veh"); W.taken = a[2]; };
    ON(0x5BEB396E809C3855) { U; need(!(a[2] & 15) && !(a[3] & 15), "aligned"); float *low = (float*)a[2], *high = (float*)a[3]; const bool m = VEH(a) && W.car.length; const float l = m ? W.car.length : 4.8f, w = m ? W.car.width : 2, h = m ? W.car.height : 1.5f; low[0] = -w / 2, low[1] = -l / 2, low[2] = -.5f, high[0] = w / 2, high[1] = l / 2, high[2] = h - .5f; };
    ON(0xF09D8C864792D64E) { U; need(VEH(a) && !a[2] && !a[3], "driveable"); r[0] = !W.wreck; };
    ON(0x3465D18749B305EB) { U; need(VEH(a) && a[2] == 1, "veh"); W.deadEngine = W.engineOff = false, W.starts++; };
    ON(0xD33613CFE552CF8A) { U; need(VEH(a), "veh"); r[0] = !W.engineOff && !W.saysOff; };
    ON(0xD69AB11FF2A2EE6A) { U; need(VEH(a), "veh"); r[0] = !W.hops; };
    ON(0x119635536CC86D8E) { U; need(VEH(a) && a[2] <= 1, "veh"); W.loose = a[2], W.slides += int(a[2]); };
    ON(0xBC58A442E1F84703) { U; need(VEH(a) && a[2] <= 1, "veh"); };
    ON(0xBC4DDF7E6F240053) { U; need(VEH(a), "veh"); r[0] = C(.87f); };
    ON(0xCAC43A3DF62352DD) { U; need(VEH(a), "veh"); r[0] = W.nitrous; };
    ON(0x6A3A984C13B3B0E7) { U; need(VEH(a), "veh"); r[0] = W.boosted; };
    ON(0xB400FB7162A3A5BE) { U; need(VEH(a) && a[2] == 0x0ED3880E && a[3] == 2 && !a[4] && W.nitrous, "the nitrous of a car that has it"); if (!W.boosted && W.tanked) W.lowest = std::fmin(W.lowest, W.tank); W.boosted = !W.usedUp && (!W.tanked || W.tank > 0), W.boosts++, g_pressed = true; };
    ON(0xBC7CEFEA7DA35C12) { U; float x, y, z; V(a, &x, &y, &z); need(F(a[2]) == 2.5f && !a[3] && a[4] && !a[5] && !a[6] && !a[7] && !a[8] && !a[9], "occupied"); r[0] = W.carX && std::hypot(x - W.carX, y - W.carY) < 4; };
    ON(0xC3101D11E6A5114E) { U; need(PED(a) && VEH(a + 2), "ped, vehicle"); need(OFFROAD(a[7]) || (!(a[7] & 4) && STYLE(a[7])), "style"); float x, y, z; V(a + 4, &x, &y, &z); need(std::fabs(z - 10) < 1, "height"); task(x, y, F(a[6])); W.leg = 1, W.style = a[7]; };
    ON(0x34DBCCABDC3002B3) { U; need(!(a[2] & 15) && int(a[4]) == 1 && F(a[5]) == 3.f, "node args"); float x, y, z; V(a, &x, &y, &z); if (!W.roads || (W.loaded && dist(x, y) > W.loaded)) return; if (W.nside) { float* p = (float*)a[2]; const World::Way at = node(x, y, 1, (float*)a[3]); p[0] = at.x, p[1] = at.y, p[2] = 10 + H(at.x), r[0] = 1; return; } const float h = heading(x, y), on = std::hypot(x - W.wx, y - W.wy) >= 1 ? 5 : W.gap ? -W.gap : -5; float* p = (float*)a[2]; p[0] = x - std::sin(h) * on, p[1] = y + std::cos(h) * on, motorway(x, p), p[2] = 10 + H(p[0]); *(float*)a[3] = h; r[0] = 1; };
    ON(0x5D9D3FC0230C96F5) { U; float x, y, z; V(a, &x, &y, &z); if (land(x, y) || (!W.waterFar && dist(x, y) > 1500 && !W.focus)) return; *(float*)a[2] = 0; r[0] = 1; };
    { const auto sea = N[0x5D9D3FC0230C96F5]; N[0x5D9D3FC0230C96F5] = [sea](uint64_t* a, uint64_t* r) { float x, y, z; V(a, &x, &y, &z); if (pond(x, y)) *(float*)a[2] = 11, r[0] = 1; else sea(a, r); }; }
    ON(0x62CC82FFB7FEBD6A) { U; need(PED(a) && VEH(a + 2), "ped, vehicle"); need((a[5] & 0x4000000) && STYLE(a[5]), "style"); task(0, 0, F(a[4])); W.gpsTask = true; W.style = a[5], W.styles |= a[5]; };
    ON(0x827750982531E41C) { U; need(STYLE(a[2]), "style"); W.style = a[2], W.styles |= a[2]; };
    ON(0x35EFB1C358CE09F7) { U; need(PED(a) && F(a[2]) >= 0 && F(a[2]) <= 1, "how boldly"); W.bold = F(a[2]), W.bolds++; };
    ON(0x58088992BEEB1557) { U; need(int(a[2]) >= 1 && !(a[3] & 15) && !(a[4] & 15) && int(a[5]) == 1 && F(a[6]) == 3.f, "node args"); W.nodeAsks++; if (W.nside) { float x, y, z; V(a, &x, &y, &z); node(x, y, int(a[2]), (float*)a[3]), *(int*)a[4] = 2, r[0] = 700 + a[2]; return; } float f[4]; forward(f); *(float*)a[3] = float(std::remainder(std::atan2(-f[0], f[1]) + (int(a[2]) == 1 ? 1.5708 : 3.1416), 6.28319)), *(int*)a[4] = 2, r[0] = 700 + a[2]; };  // the nearest is of the road across
    ON(0x0B0F4C34A7D65FD5) { U; r[0] = a[0] > 700 && a[0] < 704; };
    ON(0x59394921903842F9) { U; need((a[0] == 702 || W.turner) && !a[1], "the node of its own road"); r[0] = C(W.nodeLimit > 0 ? W.nodeLimit : -1); };
    ON(0xF863094301664992) { U; need(a[0] == 0 && kControls.count(uint32_t(a[1])), "a control the game doesn't have"); if (kControls[uint32_t(a[1])] == "INPUT_VEH_EXIT") W.exitOff = true; };
    ON(0x0E2EAF351DD42328) { U; need(VEH(a), "veh"); r[0] = C(W.limit > 0 ? W.limit : -1); };
    ON(0xA44F6468DBED263F) { U; float* f = (float*)r; if (const int i = CAR(a); i >= 0) { if (W.cars[i].road) { f[0] = W.cars[i].nx, f[1] = W.cars[i].ny; return; } const float x = W.cars[i].vx, y = W.cars[i].vy, l = std::hypot(x, y); f[0] = l > .5f ? x / l : 1, f[1] = l > .5f ? y / l : 0; return; } need(VEH(a), "veh"); facing(f, W.slide); f[2] = W.slope; };
    ON(0x27306B56B7FA2D4E) { U; const int i = CAR(a); need(VEH(a) || i >= 0, "veh"); float* f = (float*)r; if (i >= 0) f[0] = W.cars[i].vx, f[1] = W.cars[i].vy; else facing(f, 0), f[0] *= W.v, f[1] *= W.v, f[1] += W.across; };
    ON(0x05DEF27D30079634) { U; need(PED(a) && !(a[2] & 15), "ped, aligned"); int n = 1; g_list[5] = 0x21, g_list[6] = 0x22;
        for (int i = 0; i < W.ncars && n < 32; i++) if (!W.sight || dist(W.cars[i].x, W.cars[i].y) < W.sight) g_list[5 + 2 * n] = 0x100 + i, g_list[6 + 2 * n] = 0x22, n++;
        g_list[1] = uint64_t(32) << 32 | n, g_list[2] = 16, *(uint64_t*)a[2] = (uint64_t)g_list; };
    ON(0x5CE1AA79C886F927) { U; need(int(a[4]) == -1 && (VEH(a + 5) || CAR(a + 5) >= 0 || THING(a + 5) >= 0 || DRIVER(a + 5) >= 0) && a[7] == 7, "probe"); W.rays++; V(a, g_ray, g_ray + 1, g_ray + 2); V(a + 2, g_ray + 3, g_ray + 4, g_ray + 5); g_without[0] = a[5], g_without[1] = a[6]; r[0] = 5; };
    ON(0xAEF704E212175383) { U; need(a[0] == 5 && !((a[1] | a[2] | a[3] | a[4]) & 15) && a[5] <= 1, "result"); r[0] = 2; float *end = (float*)a[2], *n = (float*)a[3]; uint64_t* what = (uint64_t*)a[4];
        const float dx = g_ray[3] - g_ray[0], dy = g_ray[4] - g_ray[1], l2 = std::fmax(1e-6f, dx * dx + dy * dy);
        float best = 2; uint64_t entity = 0;  // how far along it, and what is there: the nearest counts
        if (W.wall && std::fmax(offRoad(W, g_ray[0], g_ray[1]), offRoad(W, g_ray[3], g_ray[4])) > W.wall) best = offRoad(W, g_ray[0], g_ray[1]) > W.wall ? 0 : 1;
        for (int i = 0; i <= 50 && W.railEnd; i++) { const float k = i / 50.f, x = g_ray[0] + dx * k, y = g_ray[1] + dy * k; if (k < best && x > W.railFrom && x < W.railTo && y > W.railY && y < W.railEnd) { best = k, entity = 0; break; } }
        if (W.ghost && std::fabs(dy) > std::fabs(dx) && g_ray[0] > W.ghost && g_ray[0] < W.ghost + 14) best = 0, entity = 0;
        const auto stands = [&](float x, float y, float r, uint64_t e) { if (e == g_without[0]) return; const float k = ((x - g_ray[0]) * dx + (y - g_ray[1]) * dy) / l2; if (k > 0 && k < 1 && k < best && std::hypot(g_ray[0] + dx * k - x, g_ray[1] + dy * k - y) < r) best = k, entity = e; };
        for (int i = 0; i < W.ncars; i++) { stands(W.cars[i].x, W.cars[i].y, 1, W.named && dist(W.cars[i].x, W.cars[i].y) > W.named ? 0 : 0x100 + i); if (W.seated) stands(W.cars[i].x + .7f, W.cars[i].y, .4f, 0x300 + i); }
        for (int i = 0; i < W.nthings; i++) stands(W.things[i].x, W.things[i].y, .3f, 0x500 + i);
        for (int i = 0; i < W.nsolids; i++) {
            const World::Solid& s = W.solids[i];
            const float ex = s.bx - s.ax, ey = s.by - s.ay, across = dx * ey - dy * ex, tx = s.ax - g_ray[0], ty = s.ay - g_ray[1];
            if (!ex && !ey) stands(s.ax, s.ay, .2f, 0);
            else if (std::fabs(across) > 1e-6f) { const float k = (tx * ey - ty * ex) / across, m = (tx * dy - ty * dx) / across; if (k >= 0 && k <= 1 && m >= 0 && m <= 1 && k < best) best = k, entity = 0; }
        }
        if (best <= 1) { *(uint64_t*)a[1] = 1, n[0] = -1; for (int i = 0; i < 3; i++) end[i] = g_ray[i] + (g_ray[i + 3] - g_ray[i]) * best; if (entity && a[5]) what[0] = entity, what[1] = 0x22; }
        else if (W.slope) *(uint64_t*)a[1] = 1, n[2] = 1; };  // up a hill it only meets the ground
    ON(0x5A9D873E78161EBA) { U; r[0] = W.noRoute || !W.hasWp || int(a[0]) != W.slot ? 0 : W.nroute ? W.nroute - W.passed : W.nway ? W.nway : W.line ? lineCount() : W.corner ? 3 : 2; };
    ON(0xD60E129B40A3CD50) { U; const int i = *(int*)a[1]; need(int(a[0]) == W.slot && i >= 0 && i < (W.nroute ? W.nroute - W.passed : W.nway ? W.nway : W.line ? lineCount() : 3) && !(a[2] & 15), "route point"); float* f = (float*)a[2]; if (W.nroute) { const World::Way p = routePoint(i); f[0] = p.x, f[1] = p.y, f[2] = 10 + H(f[0]), r[0] = 1; return; } if (W.nway) { f[0] = W.way[i].x, f[1] = W.way[i].y, f[2] = 10 + H(f[0]), r[0] = 1; return; } if (W.line) { f[0] = (i + (W.cutLine ? std::floor(W.x / W.line) : 0)) * W.line - 1, f[1] = 0, f[2] = 10 + H(f[0]), r[0] = 1; return; } f[0] = i == 0 ? -1.f : i == 1 && W.corner ? W.corner : W.wx - W.gap, f[1] = i == 0 ? 0.f : i == 1 && W.corner ? 0.f : W.wy, f[2] = 10; r[0] = 1; };
    ON(0x9A6288581D5D55D0) { U; need(PED(a) && VEH(a + 2), "ped, vehicle"); need(STYLE(a[9]) || OFFROAD(a[9]), "style"); float x, y, z; V(a + 4, &x, &y, &z); task(x, y, F(a[6])); W.style = a[9], W.styles |= a[9], W.byRoad = !OFFROAD(a[9]); if (!W.byRoad) W.leg = 2, W.straight = F(a[11]), need(W.straight > dist(x, y), "straight all the way"); };
#define MISSION need(PED(a) && VEH(a + 2) && !a[4] && !a[5] && !a[6] && !a[7], "ped, vehicle, none, none"); float x, y, z; V(a + 8, &x, &y, &z); need(a[10] == 4 || a[10] == 20, "mission"); task(x, y, F(a[11]), a[10] == 20)
    ON(0xED8319C0EA379FEC) { U; MISSION; };
    ON(0x785D414B252FD61E) { U; MISSION; };
    ON(0xAB17C477DC8FC32E) { U; MISSION; };
    ON(0x82CE26F7A3647B42) { U; need(PED(a) && (W.task || W.missing), "a driver with a task"); W.tv = F(a[2]); };
    ON(0x4CC61ED63BD62311) { U; need(PED(a) && VEH(a + 2) && (a[4] == 27 || a[4] == 28 || a[4] == 3 || a[4] == 22) && a[5] >= 1000 && a[5] <= 6000, "one of the game's moves"); W.task = true, W.gpsTask = W.byRoad = false, W.action = int(a[4]), W.actions[a[4]]++, W.actionFor = a[5] / 1000.f; };
    ON(0xF15B4D68212A50A5) { U; need(PED(a) && (F(a[2]) == 0 || F(a[2]) == 1), "how much of a racer"); W.raceMod = F(a[2]); };
    ON(0x8B9E8081D61EC556) { U; need(VEH(a) && a[2] <= 1, "veh"); W.racing = a[2]; };
    ON(0x8604DA1A956F997C) { U; need(VEH(a) && a[2] <= 1, "veh"); W.smooth = a[2]; };
    ON(0xA6F8F9EADD35F464) { U; need(VEH(a), "veh"); r[0] = W.atLights; };
    ON(0x6B5F7DA74ACAD48B) { U; World::Shown& p = W.speeds; need(p.handle && int(a[0]) == p.handle && p.count == 1 && uint32_t(a[1]) == joaat("INPUT_CONTEXT_RT"), "a second button for the list of speeds"); p.buttons[p.count++] = uint32_t(a[1]); memory(); };
    ON(0xE9500D321E10C3ED) { U; need(PED(a), "ped"); W.task = false, W.action = 0, W.clears++; };
    ON(0x60ED09180606D50B) { U; need(VEH(a) && W.fade && !strcmp(W.kind, "plane"), "a push, other than for a plane that was put down in the air"); W.v = F(a[2]); };
    ON(0x53E25C7ADC65CCAE) { U; need(VEH(a), "veh"); V(a + 2, &W.x, &W.y, &W.z); W.z -= H(W.x); W.moved = true; };
    ON(0x294E68AB82610485) { U; need(VEH(a), "veh"); W.frozen = a[2]; };
    ON(0xF9D89F596FC8A650) { U; need(a[1] == 600 && a[7] == 21, "fade"); W.fade = true; };
    ON(0x4CEEDCC24AA10604) { U; need(a[1] == 600 && a[2] == 21, "fade"); W.fade = false; };
    ON(0x20D007B80AB8D37F) { U; r[0] = W.fade; };
    ON(0x99BABF1DDA091077) { U; W.focus = true; };
    ON(0x1B6C104179335083) { U; W.focus = false; };
    ON(0x40D0E830AEC0755A) { U; r[0] = 1; };
    ON(0xA3F8F868F6F608E4) { U; r[0] = 1; };
    ON(0x88FE2CC95483DAE3) { U; W.clock = int(a[0]) * 3600 + int(a[1]) * 60 + int(a[2]); };
}
extern "C" {
__declspec(dllexport) World* simWorld() { return &W; }
__declspec(dllexport) void simSetup() { setup(); }
__declspec(dllexport) void simKey(int vk, BOOL down) { if (g_kb) g_kb(vk, 1, 0, FALSE, FALSE, FALSE, !down); }
__declspec(dllexport) void simTick() {
    if (!g_main) g_main = ConvertThreadToFiber(nullptr), setup();
    if (!g_fiber && g_entry) g_fiber = CreateFiber(0x10000, [](void*) { g_entry(); }, nullptr);  // a small stack, on purpose
    static const long frame = long(1000 / (getenv("FPS") ? atof(getenv("FPS")) : 60));  // ms
    if (W.sleep > 0) { W.sleep -= frame; return; }
    vehicles(), W.boosted = g_pressed && !W.usedUp && (!W.tanked || W.tank > 0), g_pressed = false;
    if (W.tanked) W.tank = std::fmax(0.f, std::fmin(1.f, W.tank + frame / 1000.f * (W.boosted ? -.4f : .05f)));
    put(g_carEngine, 0xA4, 100 * (W.tanked ? W.tank : 1.f)), put(g_carEngine, 0xA8, W.nitrous ? 100.f : 0.f), g_carEngine[0xAC] = W.boosted;
    (void)0;  // it goes out when it isn't held
    if (g_fiber) SwitchToFiber(g_fiber);
}
VH_API void scriptRegister(HMODULE, void (*f)()) { g_entry = f; }
VH_API void scriptUnregister(HMODULE) { if (g_fiber) DeleteFiber(g_fiber); g_fiber = nullptr, g_entry = nullptr; W.sleep = 0; }
VH_API void scriptWait(DWORD ms) { W.sleep = ms; SwitchToFiber(g_main); }
VH_API void nativeInit(uint64_t id) { g_id = id, g_n = 0; }
VH_API void nativePush64(uint64_t c) { g_args[g_n++] = c; }
VH_API uint64_t* nativeCall() {
    W.calls++;
    memset(g_ret, 0, sizeof g_ret);
    auto c = g_cells.find(g_id);
    if (c == g_cells.end()) need(false, "unknown native");
    else if (c->second != g_n) need(false, ("argument cells: gave " + std::to_string(g_n) + ", wants " + std::to_string(c->second)).c_str());
    const auto f = N.find(g_id);
    if (f != N.end()) f->second(g_args, g_ret);
    else need(false, "a native that isn't simulated");
    return g_ret;
}
VH_API BOOL nativeExists(uint64_t id) { return id != W.missing; }
VH_API void keyboardHandlerRegister(KeyboardHandler h) { g_kb = h; }
VH_API void keyboardHandlerUnregister(KeyboardHandler) { g_kb = nullptr; }
VH_API BOOL getPadState(VhPad* p) { *p = W.noPad ? VhPad() : W.pad; return !W.noPad; }
VH_API void showNotification(const char*) { W.notices++; }
__declspec(dllexport) void simPrompts() { memory(); }  // after a change of W.list
__declspec(dllexport) const char* simLabel(uint32_t label) { return g_changed.count(label) ? g_changed[label].c_str() : g_labels.count(label) ? g_labels[label].c_str() : ""; }
__declspec(dllexport) uint32_t simListLabel(int speed) { return kListLabels[speed]; }
__declspec(dllexport) void simForget() { g_changed.clear(); }  // what ViceHook does with a plugin's labels when that goes
#ifndef OLD_VICEHOOK
VH_API uint32_t hudSubtitle(const char* text, int) { W.subtitles++; snprintf(W.subtitle, sizeof W.subtitle, "%s", text); return 1; }
VH_API int hudPromptFor(const char* text, uint32_t action) {
    const std::string words = text;
    World::Shown* p = nullptr;
    if (words == "Hold: Enable Auto Drive" || words == "Hold: Disable Auto Drive") p = &W.start, need(action == 0x3B24C470u, "Circle for the hold");
    else if (words == "Skip Trip") p = &W.skip, need(action == joaat("INPUT_CONTEXT_Y"), "Triangle for the skip");
    else if (words == "Take Over") p = &W.takeOver, need(action == joaat("INPUT_CONTEXT_RT"), "R2 to take over");
    else p = &W.speeds, need(words.rfind("Speed", 0) == 0 && action == joaat("INPUT_CONTEXT_LT"), "the list of speeds");
    need(!p->handle, "two of the same prompt");
    if (W.noPrompt) return 0;
    snprintf(p->text, sizeof p->text, "%s", text);
    p->buttons[0] = action, p->count = 1, p->handle = 100 + ++W.prompts;
    memory();
    return p->handle;
}
VH_API BOOL hudPromptShown(int h) { return h && (h == W.start.handle || h == W.speeds.handle || h == W.skip.handle || h == W.takeOver.handle); }
VH_API void hudPromptDelete(int h) { for (World::Shown* p : {&W.start, &W.speeds, &W.skip, &W.takeOver}) if (h && h == p->handle) *p = World::Shown(); memory(); }
VH_API BOOL getFlowState(VhFlow* f) { *f = {TRUE, !W.mission, FALSE, 1}; return TRUE; }
VH_API BOOL textLabelSet(uint32_t label, const char* text) { if (!W.noWords) g_changed[label] = text, memory(); return TRUE; }
VH_API int textLabelGet(uint32_t label, char* out, int cap) {  // a plugin's words for as long as it has set any, as in VISE's ViceHook
    const std::string words = W.noWords ? "" : simLabel(label);
    snprintf(out, cap, "%s", words.c_str());
    return int(words.size());
}
VH_API void* getGameBase() { return W.otherGame ? nullptr : g_image; }
#endif
}
