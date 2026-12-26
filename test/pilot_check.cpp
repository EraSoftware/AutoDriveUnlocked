// Lets the plugin's own driver (pilot.h) practise without the game: roads with traffic, shoulders, medians that end, and toll plazas. The car turns, slides,
// brakes and speeds up as cars were seen to in the recorded drives, each a little differently. highway.inc is a stretch of road from those drives.
//   pilot_check            checks him on roads that he hasn't practised on
//   pilot_check train N    looks for better weights
//   pilot_check show N     prints one drive
//   pilot_check hills N    winding roads that were driven in the game, N in each kind of car; `showhills N` prints one
//   pilot_check traffic N  among others, on roads with exits, with a GPS line that jumps; `showtraffic N` prints one
//   pilot_check late N     like the check, but all cars take as long to answer as the one in the game did
#include "../pilot.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>

using namespace pilot;

namespace {

constexpr double kPi = 3.14159265358979323846, kLane = 3.7;
const Vec kHighway[] = {
#include "highway.inc"
};

// Two winding roads in the hills, as the car went along them in the recorded drives, without its own weaving. That is where it could be seen to weave.
const Vec kHills[] = {
    {0, 0}, {-10.6, -2.6}, {-21.2, -5}, {-31.8, -7.3}, {-42.4, -9.3}, {-53.1, -11.2}, {-63.7, -13.1}, {-74.2, -15.2}, {-84.8, -17.7}, {-95.7, -21},
    {-106.5, -24.9}, {-116.9, -29.2}, {-126.8, -34.2}, {-137.1, -40}, {-149, -43.9}, {-162.1, -43.3}, {-174.3, -39.8}, {-184.6, -36}, {-194.1, -31.6}, {-203.9, -27},
    {-214.1, -22.5}, {-224.4, -18.6}, {-234.8, -15.1}, {-245.5, -11.9}, {-256.6, -8.8}, {-268.2, -6}, {-280.3, -3.3}, {-292.7, -1.1}, {-304.8, 0.6}, {-316, 1.8},
    {-326.6, 2.9}, {-337.2, 3.9}, {-348, 4.9}, {-358.9, 6}, {-370, 7.2}, {-381.1, 8.7}, {-392.3, 10.6}, {-403.4, 12.9}, {-414.2, 15.7}, {-424.8, 19},
    {-435.2, 22.7}, {-445.1, 26.8}, {-454.6, 31.5}, {-463.6, 36.8}, {-472.6, 42.8}, {-481.8, 49.4}, {-491.1, 55.7}, {-500.4, 60.9}, {-510, 64.7}, {-520, 67.2},
    {-530.3, 69.1}, {-540.9, 71.2}, {-551.6, 74.7}, {-562, 79.9}, {-571.2, 86.5}, {-579.1, 94}, {-586.4, 102}, {-593.3, 110.6}, {-599.7, 119.8}, {-605.4, 129.7},
    {-611, 139.8}, {-617.6, 149.6}, {-625.8, 158.3}, {-635.4, 165.6}, {-645.5, 171.7}, {-655.4, 177}, {-665.1, 182.2}, {-674.8, 187.5}, {-684.7, 193.1}, {-694.4, 198.5},
    {-704.1, 203.8}, {-713.9, 208.8}, {-724.2, 213.6}, {-735, 218.1}, {-746.2, 222.2}, {-757.9, 225.9}, {-770, 229.1}, {-782.3, 231.7}, {-794.9, 233.5}, {-806.9, 234.7},
    {-818, 235.4}, {-828.6, 235.8}, {-839.1, 236.2}, {-849.8, 236.7}, {-861, 237.8}, {-873.1, 239.8}, {-885.5, 243.1}, {-897.4, 247.5}, {-908.4, 252.7}, {-918.6, 258.6},
    {-928.1, 265.2}, {-937, 272.3}, {-945, 279.5}, {-952.4, 287}, {-959.6, 295}, {-966.8, 303.7}, {-974.1, 312.5}, {-981.7, 321.1}, {-990.1, 329.4}, {-999.1, 337.1},
    {-1008.7, 343.5}, {-1018.3, 348.5}, {-1028.2, 352.1}, {-1038.5, 354.2}, {-1049, 354.8}, {-1059.6, 353.9}, {-1069.9, 351.3}, {-1079.8, 347.4}, {-1089.5, 342.6},
};
const Vec kOtherHills[] = {
    {0, 0}, {-11.1, -1.9}, {-22.3, -4}, {-33.8, -6.4}, {-45.3, -9}, {-56.6, -12}, {-67.6, -15.3}, {-78.1, -19.1}, {-88.3, -23.4}, {-98.6, -28.5},
    {-109, -34.4}, {-119.1, -40.6}, {-128.8, -46.9}, {-138.5, -52.9}, {-148.3, -58.2}, {-157.9, -63.3}, {-166.2, -69.6}, {-171.3, -78.1}, {-172.7, -88.3}, {-172.7, -99.1},
    {-174.5, -109}, {-179.8, -116.9}, {-188.3, -122.5}, {-198, -126.5}, {-208, -130.1}, {-218, -133.8}, {-228.3, -137.9}, {-238.9, -142.3}, {-249.4, -146.9}, {-259.7, -151.5},
    {-269.8, -156.2}, {-279.8, -161.1}, {-289.4, -166}, {-298.7, -170.9}, {-307.9, -175.9}, {-317.1, -181.2}, {-326.2, -186.4}, {-335.2, -191.8}, {-344.4, -197.3}, {-353.6, -203},
    {-362.5, -208.8}, {-371.1, -214.7}, {-379.8, -220.8}, {-388.4, -227.1}, {-397.2, -233.8}, {-406.4, -241.4}, {-415.8, -249.8}, {-424.6, -258.3}, {-432.3, -266.5}, {-439, -274.6},
    {-445.5, -282.8}, {-452, -291.3}, {-458.5, -300}, {-465.2, -308.7}, {-472, -317.4}, {-478.8, -326.1}, {-485.5, -334.9}, {-492.2, -343.8}, {-498.9, -352.7}, {-505.5, -361.5},
    {-511.9, -370.1}, {-518.1, -378.7}, {-524.3, -387.6}, {-530.7, -396.9}, {-537.2, -406.3}, {-543.5, -415.4}, {-549.7, -424.4}, {-555.7, -433.2}, {-561.5, -442}, {-567.4, -450.8},
    {-573.1, -459.5}, {-578.8, -468.2}, {-584.6, -477}, {-590.6, -486.2}, {-596.6, -495.6}, {-602.6, -505}, {-608.5, -514.4}, {-614.4, -523.6}, {-620.1, -532.8}, {-625.8, -542.1},
    {-631.4, -551.4}, {-637, -560.9}, {-642.5, -570.5}, {-647.9, -579.8}, {-653.2, -589.1}, {-658.4, -598.3}, {-663.7, -607.6}, {-668.8, -617}, {-673.8, -626.4}, {-678.9, -635.8},
    {-683.8, -645.4}, {-687.8, -655.1}, {-691.3, -664.8}, {-695.3, -674.5}, {-700.1, -684.1}, {-705.3, -693.8}, {-710.5, -703.6}, {-715.7, -713.4}, {-720.7, -722.9}, {-725.7, -732.4},
    {-730.7, -741.8}, {-735.7, -751.2}, {-740.6, -760.5}, {-745.6, -769.8}, {-750.7, -779.5}, {-756.3, -789.3}, {-762.4, -798.7}, {-768.9, -807.7}, {-775.1, -817.3}, {-780.5, -827.7},
    {-785.1, -838.4}, {-789.1, -849}, {-793.5, -859.3}, {-798.4, -869.2}, {-803.4, -878.7}, {-808.2, -888}, {-812.8, -897.1},
};

struct Block { double from, to, right, left; double seen = 1e9; };  // something solid: m along the road, and between two places across it
struct Driver { double s, d, v, wants, lane, length, width, patience, brakes = 0; };

struct Road {
    std::vector<Vec> mid;     // every metre
    std::vector<double> calm; // m/s that others take it with
    std::vector<Vec> route;   // as the GPS has it
    std::vector<Block> solid;
    double right = -1.85, left = 1.85;  // where the lanes end
    int lanesRight = 0, lanesLeft = 0;
    bool twoWay = false;
    struct Exit { double from, gore, to; };  // a lane that begins on the right, is cut off by posts and a barrier, and leads away
    std::vector<Exit> exits;
    std::vector<Block> unloaded;  // where the ground isn't there yet from afar
    double other = 0;             // m to the left of the middle, from where on there is the other side of a divided road; 0 for none
    bool drops = false;           // on its left the ground ends, as between two bridges, where others have a wall
    double rightAt(double s) const {  // where the paved road ends there
        for (const Exit& e : exits) if (s > e.from && s < e.to) return right - kLane;
        return right;
    }
    std::vector<Driver> cars;

    Vec at(double s, double d) const {
        const int i = std::clamp(int(s), 1, int(mid.size()) - 2);
        const Vec way = mid[i + 1] - mid[i - 1];
        return mid[i] + (mid[i + 1] - mid[i]) * (s - i) + gps::leftOf(way * (1 / gps::length(way))) * d;
    }
    double heading(double s) const {
        const int i = std::clamp(int(s), 1, int(mid.size()) - 2);
        return std::atan2(mid[i + 1].y - mid[i - 1].y, mid[i + 1].x - mid[i - 1].x);
    }
    void find(Vec p, double* s, double* d) const {  // near where it was
        int i = std::clamp(int(*s), 1, int(mid.size()) - 3), a = std::max(i - 40, 0), b = std::min(i + 200, int(mid.size()) - 2);
        double best = 1e18;
        for (int j = a; j <= b; j++) {
            const Vec way = mid[j + 1] - mid[j], to = p - mid[j];
            const double k = std::clamp(gps::dot(to, way) / gps::dot(way, way), 0., 1.), away = gps::length(to - way * k);
            if (away < best) best = away, *s = j + k, *d = gps::dot(gps::leftOf(way), to) / gps::length(way);
        }
    }
};

// What there is to drive, from the lightest to the heaviest. Only the pickup is measured, in the recorded drives; the others are spread around it so widely
// that whatever the game has should lie somewhere in between.
struct Kind {
    const char* name;
    double turns[2], holds[2], brakes[2], pulls[2], lag[2], length, width;
    const double* measured = nullptr;  // how much it turns at Car::kSpeeds, where that is known, and `turns` is how far it may be off
};
const double kMeasured[] = {1.1, 2.1, 2.4, 1.6}, kMeasuredFast[] = {1.5, 2.3, 3.0, 2.2};
const Kind kKinds[] = {
    {"supercar", {1.0, 1.6}, {19, 28}, {13, 18}, {1.1, 1.9}, {0.04, 0.08}, 4.6, 2.05},
    {"sports car", {0.9, 1.5}, {16, 24}, {11, 16}, {0.9, 1.5}, {0.05, 0.09}, 4.5, 1.95},
    {"muscle car", {0.7, 1.2}, {12, 18}, {8, 12}, {0.9, 1.4}, {0.06, 0.12}, 5.0, 2.0},
    {"compact", {0.9, 1.5}, {12, 18}, {9, 13}, {0.5, 0.9}, {0.05, 0.1}, 3.8, 1.75},
    {"sedan", {0.8, 1.3}, {12, 18}, {9, 13}, {0.6, 1.0}, {0.06, 0.11}, 4.9, 1.95},
    {"pickup", {0.8, 1.2}, {15, 22}, {11, 14}, {0.85, 1.15}, {0.05, 0.1}, 5.6, 2.1},
    {"off-roader", {0.6, 1.1}, {9, 15}, {7, 11}, {0.5, 0.9}, {0.08, 0.15}, 5.0, 2.15},
    {"van", {0.55, 1.0}, {8, 13}, {6, 10}, {0.35, 0.65}, {0.08, 0.16}, 5.8, 2.2},
    {"truck", {0.4, 0.8}, {7, 10}, {5, 8}, {0.25, 0.45}, {0.1, 0.2}, 8.5, 2.55},
    // The car of the first drives that this driver did in the game. It turns more than any of the others was thought to, and takes longer to do it.
    {"the real one", {0.9, 1.1}, {12, 14}, {12.5, 14.5}, {1.0, 1.3}, {0.05, 0.09}, 5.4, 2.1, kMeasured},
    // And a much faster one, from the drives of 26 December: with all it can gain, 1.0.7 took any risk in it.
    {"the fast one", {0.9, 1.1}, {17, 24}, {12.5, 15}, {2.0, 2.5}, {0.05, 0.09}, 5.1, 2.3, kMeasuredFast},
};
constexpr int kKindsThere = sizeof kKinds / sizeof *kKinds, kGuessed = kKindsThere - 2;

// Which roads, and how the cars answer. As they were seen to in the game, they take 0.1 s longer to turn than was thought, and go on sideways for another 0.1 s:
// the nose turns first, and the way that the car goes follows it. The kinds that were only guessed do that where it is asked for.
constexpr double kSees = std::min(kMiddle * kCell, 14.8);  // m to each side that it looks

struct World {
    bool hills = false, late = false;
    enum Wheel { kFine, kDead, kReversed } wheel = kFine;  // after ten seconds: the car goes straight on however it is steered, or turns the other way
    bool traffic = false;  // with exits, a GPS line that jumps by a lane now and then, and others that brake for no reason
    bool fast = false;     // and the others drive as fast as on the highways in the drive of 26 December, where it stayed behind them with a lane free beside it
};

struct Result { double metres = 0, seconds = 0, top = 0; int walls = 0, touches = 0, own = 0, stops = 0, rescues = 0; double worst = 0, off = 0, beside = 0, slow = 0, held = 0, could = 0, behind = 0, missed = 0, wrong = 0;
    // In bends, from 2 s after it began to go for a place across the road: how far it was from there, and how far it swung from side to side within 4 s. And how
    // often it went from gas to brakes or back within 0.6 s.
    std::vector<double> aside, swings;
    int chatter = 0;
    // Behind others: what it was like when it began to brake for one, how often it went for another place, and how hard it touched them.
    std::vector<double> gaps, ttcs, needs;
    int changes = 0, soft = 0, middling = 0, hard = 0, exits = 0, crashes = 0, aborted = 0;
    double under20 = 0;
    double alarm = -1;  // when it would have said that the car doesn't go where it is steered, as auto_drive_unlocked.cpp does
};

Road build(std::mt19937& r, bool hills, bool traffic, bool fast = false) {
    const auto u = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(r); };
    Road road;
    // The way it goes.
    std::vector<Vec> rough;
    const bool sharp = u(0, 1) < 0.5;
    if (hills) {  // both, one after the other, and each may be the other way round
        Vec p{0, 0};
        double h = u(-3, 3);
        const auto add = [&](const Vec* first, const Vec* last, double side) {
            const double turn = h - std::atan2(first[1].y * side, first[1].x);
            for (const Vec* q = first; q != last; q++) rough.push_back(p + Vec{std::cos(turn) * q->x - std::sin(turn) * q->y * side, std::sin(turn) * q->x + std::cos(turn) * q->y * side});
            const Vec way = rough.back() - rough[rough.size() - 2];
            h = std::atan2(way.y, way.x), p = rough.back() + way;
        };
        for (int i = 0; i < 4; i++) {
            const double side = u(0, 1) < 0.5 ? -1 : 1;
            if (u(0, 1) < 0.6) add(std::begin(kHills), std::end(kHills), side);
            else add(std::begin(kOtherHills), std::end(kOtherHills), side);
        }
    } else if (u(0, 1) < 0.35) {
        rough.assign(std::begin(kHighway) + 24, std::end(kHighway));
    } else {
        Vec p{0, 0};
        double h = u(-3, 3), bend = 0;
        for (int i = 0; i < 160; i++) {
            if (i % 12 == 0) bend = u(0, 1) < 0.4 ? 0 : (u(0, 1) < 0.5 ? -1 : 1) / u(90, 900);
            if (sharp && i % 25 == 20) {  // around a corner, as at a junction or in the hills
                const double by = (u(0, 1) < 0.5 ? -1 : 1) * u(0.7, 1.7), radius = u(12, 45);
                const int steps = std::max(int(std::fabs(by) * radius / 4), 2);
                for (int k = 0; k < steps; k++) rough.push_back(p), h += by / steps, p = p + Vec{std::cos(h), std::sin(h)} * (std::fabs(by) * radius / steps);
                bend = 0;
            }
            rough.push_back(p), p = p + Vec{std::cos(h), std::sin(h)} * 20, h += 20 * bend;
        }
    }
    std::vector<Vec> dense;
    for (size_t i = 0; i + 1 < rough.size(); i++) {
        const Vec way = rough[i + 1] - rough[i];
        const int steps = std::max(int(gps::length(way) / 2 + 0.5), 1);
        for (int k = 0; k < steps; k++) dense.push_back(rough[i] + way * (double(k) / steps));
    }
    for (int round = 0; round < 25; round++)
        for (size_t i = 1; i + 1 < dense.size(); i++) dense[i] = (dense[i - 1] + dense[i] * 2 + dense[i + 1]) * 0.25;
    double left = 0;
    for (size_t i = 0; i + 1 < dense.size(); i++) {
        const Vec way = dense[i + 1] - dense[i];
        const double l = gps::length(way);
        for (; left < l; left += 1) road.mid.push_back(dense[i] + way * (left / l));
        left -= l;
    }
    // Others slow down for its bends in time.
    road.calm.assign(road.mid.size(), 99);
    for (size_t i = 6; i + 6 < road.mid.size(); i++) {
        const Vec in = road.mid[i] - road.mid[i - 6], out = road.mid[i + 6] - road.mid[i];
        road.calm[i] = std::sqrt(5 / std::max(std::fabs(std::atan2(gps::dot(gps::leftOf(in), out), gps::dot(in, out))) / 6, 1e-4));
    }
    for (int way : {-1, 1})
        for (size_t k = 1; k < road.mid.size(); k++) {
            const size_t i = way > 0 ? k : road.mid.size() - 1 - k, j = i - size_t(way);
            road.calm[i] = std::min(road.calm[i], std::sqrt(road.calm[j] * road.calm[j] + 2 * 3.));
        }
    for (double s = 1; s < road.mid.size() - 2; s += road.calm[size_t(s)] < 14 ? u(5, 12) : u(8, 30)) road.route.push_back(road.at(s, u(-0.25, 0.25) * (road.calm[size_t(s)] < 14 ? 0.4 : 1)));
    // What is across it.
    road.lanesLeft = int(u(0.2, 2.6)), road.lanesRight = road.lanesLeft == 2 ? 0 : int(u(0.3, 1.99));
    if (hills) road.lanesLeft = 1, road.lanesRight = 0;  // and few others there, as in those drives
    road.right = -1.85 - kLane * road.lanesRight, road.left = 1.85 + kLane * road.lanesLeft;
    const double end = road.mid.size(), leftWall = road.left + u(0.8, 3.2), rightWall = road.right - (u(0, 1) < 0.45 ? u(3, 7) : u(1, 3.5));
    road.twoWay = road.lanesLeft == 1 && u(0, 1) < 0.35;
    const bool divided = fast && !road.twoWay && u(0, 1) < 0.5;
    if (divided) road.other = road.left + 7.4;
    if (road.twoWay || divided) road.solid.push_back({0, end, divided ? road.other + 2 * kLane + 1.5 : road.left + 2, 30});
    else
        for (double s = 0; s < end;) {  // a median with gaps in it, and a guardrail's end that stands out a little behind each
            const double to = std::min(end, s + u(150, 500));
            road.solid.push_back({s, to, leftWall, 30});
            const double gap = u(15, 45);
            road.solid.push_back({to + gap, to + gap + u(3, 25), std::max(road.left + 0.3, leftWall - u(0.3, 1.8)), 30});
            s = to + gap;
        }
    if (u(0, 1) < 0.25) {  // toll booths between the lanes
        const double s = u(400, 900), to = s + u(25, 45);
        for (double d = road.right; d < road.left + 0.1; d += kLane) road.solid.push_back({s, to, d - 0.35, d + 0.35});
    }
    if (u(0, 1) < 0.3) {  // a lane that is closed
        const double s = u(500, 1300), d = u(0, 1) < 0.5 && road.lanesRight ? -kLane * road.lanesRight : road.lanesLeft && !road.twoWay ? kLane * road.lanesLeft : 99;
        if (d < 50) road.solid.push_back({s, s + u(20, 80), d - 1.6, d + 1.6});
    }
    std::vector<Block> busy;
    for (const Block& b : road.solid) if (b.to - b.from < 90 && b.right > road.right - 2 && b.left < road.left + 0.4) busy.push_back(b);
    if (traffic && !road.twoWay)
        for (double s = u(300, 700); s + 500 < end; s += u(700, 1300)) {
            const double gore = s + u(140, 260), to = gore + u(60, 160);
            // Not where toll booths or a closed lane are.
            if (std::any_of(busy.begin(), busy.end(), [&](const Block& b) { return b.from < to + 100 && b.to > s - 300; })) continue;
            road.exits.push_back({s, gore, to});
            for (double x = gore; x < std::min(gore + 18, to); x += 6) road.solid.push_back({x, x + 0.4, road.right - 0.3, road.right + 0.1});  // posts
            road.solid.push_back({gore + 18, to, road.right - 0.4, road.right + 0.1});
            road.solid.push_back({to, to + 6, -30, road.right - 0.2});  // it leads somewhere else: who is here has to go back
        }
    if (fast) {
        road.drops = !divided && u(0, 1) < 0.6;
        for (double s = 60; s < end; s += u(20, 110)) {
            const double from = u(0, 1) < 0.4 ? 1.1 : 4.8;
            if (u(0, 1) < 0.5) road.unloaded.push_back({s, s + u(6, 40), from, 30});
            else road.unloaded.push_back({s, s + u(6, 40), -30, -from});
        }
    }
    double begins = 0;
    for (const Road::Exit& e : road.exits) road.solid.push_back({begins, e.from, -30, rightWall}), road.solid.push_back({e.from, e.to, -30, std::min(rightWall, road.right - kLane - 1.2)}), begins = e.to;
    road.solid.push_back({begins, end, -30, rightWall});
    // Who is on it.
    const double every = u(35, 160) * (hills ? 5 : 1);
    for (int lane = -road.lanesRight; lane <= road.lanesLeft; lane++) {
        const bool comes = road.twoWay && lane > 0;
        const double pace = (fast ? u(21, 30) : u(15, 26)) + 1.5 * lane;
        for (double s = lane ? u(5, 60) : u(35, 80); s < end; s += every * u(0.5, 1.8) * (comes ? 2 : 1))
            road.cars.push_back({s, lane * kLane + u(-0.3, 0.3), comes ? -pace : pace, pace * u(0.85, 1.15), double(lane), u(4.2, 5.4) + (u(0, 1) < 0.12 ? 7 : 0), u(1.8, 2.4), u(5, 60)});
    }
    // Posts, signs and ends of kerbs beside the paved road, which the looks across it miss and only the one along its way finds. The faster cars hit those in the game.
    if (fast)
        for (double at = 150; at < end; at += u(25, 120)) {
            const bool left = u(0, 1) < 0.5 && !road.twoWay;
            if (left && !divided) continue;
            const double d = left ? road.left + u(1, 6.2) : road.rightAt(at) - u(0.6, 6);
            road.solid.push_back({at, at + 0.6, d - 0.25, d + 0.25, u(30, 90)});
        }
    if (road.other)
        for (const int k : {0, 1})
            for (double s = u(20, 200); s < end; s += u(40, 220)) road.cars.push_back({s, road.other + (k + 0.5) * kLane, -u(20, 28), u(20, 28), (road.other + (k + 0.5) * kLane) / kLane, u(4.2, 5.4), u(1.8, 2.4), 1e9});
    return road;
}

Result drive(unsigned seed, const Weights& weights, double seconds, bool show, int which = -1, World world = World()) {
    std::mt19937 r(seed);
    const auto u = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(r); };
    Road road = build(r, world.hills, world.traffic, world.fast);
    Result out;
    Planner planner;
    planner.w = weights;
    Hands hands;
    hands.start();
    const Kind& kind = kKinds[which < 0 ? seed % kGuessed : which];
    if (show) printf("%s\n", kind.name);
    hands.car.length = kind.length, hands.car.width = kind.width;
#ifndef OLD_GUESS
    if (kind.measured) hands.car.guess(kind.measured == kMeasuredFast ? 80.6 : 56);  // as the game says it
#endif
    // The car: how much it turns, how well it holds, and how fast it is.
    const auto one = [&](const double (&of)[2]) { return u(of[0], of[1]); };
    const double turnsAll = one(kind.turns), turnsFast = u(0.75, 1.3), holds = one(kind.holds), pulls = one(kind.pulls), brakes = one(kind.brakes), fps = u(22, 60), lag = one(kind.lag);
    const auto turnsAt = [&](double v) {
        if (kind.measured) {
            Car is;
            std::copy(kind.measured, kind.measured + Car::kAt, is.turns);
            return turnsAll * is.turning(v);
        }
        return turnsAll * (1 + (turnsFast - 1) * std::clamp((v - 10) / 25, 0., 1.));  // and not alike at all speeds
    };
    const double later = world.late || kind.measured ? 0.1 : 0, follows = later;
    double s = 20, d = u(-0.5, 0.5), v = u(8, 25), course = road.heading(s), bend = 0, steerWas[4] = {}, nose = course;
    struct Was { double t, d, to; };
    std::vector<Was> lately;
    double pushedAt = -9;
    int pushed = 0;
    double strays = 0;
    Vec at = road.at(s, d);
    Me me;
    Line line;
    Plan plan;
    std::vector<Slice> slices;
    // The line that the GPS gives, now and then a lane further to one side.
    double shift = 0, nextShift = world.traffic ? u(5, 25) : 1e9, brakeOdd = world.traffic ? u(0, 1) : 0, pressedWas = 0, meant = 1e9, nextOdd = world.traffic ? u(5, 15) : 1e9;
    const std::vector<Vec> route = road.route;
    const double known = world.traffic ? 216 : 140;
    // Brakes were seen to answer a light foot in two ways.
    const auto brakesDo = [&](double b) {
        const double one = b < 0.25 ? 1.6 * b : b < 0.5 ? 0.4 + 1.8 * (b - 0.25) : 0.85 + 0.3 * (b - 0.5);
        const double other = b < 0.08 ? b * 1.9 : b < 0.25 ? 0.15 + (b - 0.08) * 0.88 : b < 0.5 ? 0.3 + (b - 0.25) * 1.2 : 0.6 + (b - 0.5) * 0.8;
        return one + (other - one) * brakeOdd;
    };
    const double sees = world.traffic ? 3.1 : 0.5;  // what stands between two of its looks across the road is found by the look along its way
    double nextLook = 0, touching = 0, walled = 0, stands = 0;
    Rescue rescue;
    Hurry hurry;
    Rescue::Look trouble;
    // How far it is free along its nose, and behind.
    const auto free = [&](double way) {
        double least = 99;
        for (double x = 0; x < 12; x += 0.5) {
            const Vec p = at + Vec{std::cos(course), std::sin(course)} * (way * (kind.length / 2 + x));
            double ps = s, pd = d;
            road.find(p, &ps, &pd);
            bool hit = false;
            for (const Block& b : road.solid) hit |= ps > b.from && ps < b.to && pd + kind.width / 2 > b.right && pd - kind.width / 2 < b.left;
            for (const Driver& c : road.cars) hit |= std::fabs(c.s - ps) < c.length / 2 && std::fabs(c.d - pd) < (c.width + kind.width) / 2;
            if (hit) { least = x; break; }
        }
        return least;
    };
    const double toll = [&] { for (const Block& b : road.solid) if (b.right > road.right - 1 && b.left < road.left + 1 && b.left - b.right < 1.2) return b.from; return 1e9; }();
    for (double t = 0; t < seconds; t += 1 / fps) {
        const double dt = 1 / fps;
        if (t >= nextLook) {
            nextLook = t + 0.1;
            if (t > nextShift) {
                nextShift = t + u(6, 25), shift = shift != 0 ? 0 : u(0, 1) < 0.5 ? -4 : 4;
                for (size_t i = 0; i < route.size(); i++) {
                    const Vec way = route[std::min(i + 1, route.size() - 1)] - route[i ? i - 1 : 0];
                    road.route[i] = route[i] + gps::leftOf(way * (1 / std::max(gps::length(way), 1e-6))) * shift;
                }
            }
            line.set(road.route, at, {std::cos(course), std::sin(course)}, 420);
            if (line.p.size() < 60) break;
            double ls = 0, ld = 0;
            line.find(at, &ls, &ld);
            const Vec goes = line.goes(0);
            const Vec points{std::cos(nose), std::sin(nose)}, moves{std::cos(course), std::sin(course)}, aim = line.at(std::min(std::max(9., std::fabs(ld) * 0.8), line.length() - 4), 0) - at;
            trouble.now = t, trouble.v = v, trouble.d = ld, trouble.aside = std::atan2(gps::dot(gps::leftOf(goes), points), gps::dot(goes, points));
            trouble.aim = std::atan2(gps::dot(gps::leftOf(points), aim), gps::dot(points, aim));
            if (std::fabs(v) < 5) trouble.ahead = free(1), trouble.behind = free(-1);
            me = {ld, gps::dot(gps::leftOf(goes), moves) * v, std::max(v, 0.), kind.length, kind.width};
            std::vector<Other> others;
            for (const Driver& c : road.cars) {
                if (std::fabs(c.s - s) > 350) continue;
                Other o;
                const Vec p = road.at(c.s, c.d);
                line.find(p, &o.s, &o.d);
                if (c.s < s) o.s = -(gps::length(p - at));
                // As the game tells it: how it moves, and that against the line.
                const double way = road.heading(c.s), over = std::clamp((c.lane * kLane - c.d), -1., 1.) * (std::fabs(c.lane * kLane - c.d) > 0.4 ? 1.3 : 0);
                const Vec moves = Vec{std::cos(way), std::sin(way)} * c.v + Vec{-std::sin(way), std::cos(way)} * over, along = line.goes(std::max(o.s, 0.));
                o.vs = gps::dot(moves, along), o.vd = gps::dot(moves, gps::leftOf(along)), o.length = c.length, o.width = c.width;
                others.push_back(o);
            }
            slices.assign(world.traffic ? 37 : 26, Slice());
            double ts = s, td = d;
            for (size_t i = 0; i < slices.size(); i++) {
                if (i * kSlice > known || i * kSlice > line.length()) break;
                road.find(line.at(i * kSlice, 0), &ts, &td);
                slices[i].known = true, slices[i].paved = cells(road.rightAt(ts) - td, road.left - td) | (road.other ? cells(road.other - td, road.other + 2 * kLane - td) : 0);
                for (const Block& b : road.solid)
                    if (ts > b.from - sees && ts < b.to + sees && b.from - s < b.seen) {
                        const double lo = std::max(b.right - td, -kSees), hi = std::min(b.left - td, kSees);
                        // The end of the ground is looked for from the line outwards, in steps. 1.0.6 only looked every 3.7 m.
                        double from = lo;
                        if (road.drops && b.left > 25 && b.right > road.left) {
#ifdef OLD_EYES
                            from = 1.1;
                            for (double x = 3.7; x < 15 && x < lo; x += 3.7) from = x + 1.1;
#else
                            from = std::max(1.1, lo - 0.5);
#endif
                        }
                        if (hi > lo) slices[i].solid |= cells(std::min(from, lo), hi);
                    }
                for (const Block& b : road.unloaded)
                    if (ts > b.from && ts < b.to) {
#ifdef OLD_EYES
                        if (i * kSlice > 84) slices[i].solid |= cells(std::max(b.right, -kSees), std::min(b.left, kSees));
#else
                        if (i * kSlice > 100) slices[i].maybe |= cells(std::max(b.right, -kSees), std::min(b.left, kSees));
#endif
                    }
            }
            plan = planner.plan(hands.car, line, slices, others, me, known, road.twoWay ? 1.85 - shift : road.other ? road.other - shift + 0.15 : 1e9, 1e9, 0, hurry.is);
            hands.take(plan, line, t);
            hurry.look(plan, v, 0.1);
            if (!rescue.on && v > 5) {
                double ms = s + 25, md = 0;
                road.find(line.at(25, plan.to), &ms, &md);
                if (meant < 1e8 && std::fabs(md - meant) > 1.5) out.changes++, out.aborted += std::fabs(meant - d) > 1.2;
                meant = md;
            }
            // How well it keeps to where it means to go.
            while (!lately.empty() && (lately.front().t < t - 6 || std::fabs(lately.back().to - plan.to) > 0.3)) lately.erase(lately.begin());
            lately.push_back({t, ld, plan.to});
            if (rescue.on || v < 7) lately.clear();
            else if (std::fabs(line.bend(0)) > 1 / 250. && t - lately.front().t > 2) {  // by then it should be there
                out.aside.push_back(std::fabs(ld - plan.to));
                double low = 1e9, high = -1e9;
                for (const Was& w : lately) if (w.t > lately.front().t + 2) low = std::min(low, w.d), high = std::max(high, w.d);
                if (t - lately.front().t > 4) out.swings.push_back(high - low);
            }
            trouble.gets = plan.s[Plan::kTicks], trouble.ok = plan.ok, trouble.waits = !strcmp(plan.why, "car") || !strcmp(plan.why, "oncoming");
            const bool was = rescue.on;
            if (rescue.wanted(trouble) && !was) {
                out.rescues++;
                if (show) printf("%5.1f RESCUE at s %.0f d %.1f, aside %.1f, aim %.1f, free %.1f and %.1f, plan ok %d why %s\n", t, s, d, trouble.aside, trouble.aim, trouble.ahead, trouble.behind, plan.ok, plan.why);
            }
        }
        trouble.now = t, trouble.v = v;
        const Pedals p = rescue.on ? rescue.look(trouble, dt) : hands.look({at, course, nose, std::max(v, 0.), bend * v}, planner.grip, dt);
        if (const int now = p.gas > 0.3 ? 1 : p.brake > 0.1 ? -1 : 0; now) out.chatter += pushed && now != pushed && t - pushedAt < 0.6, pushed = now, pushedAt = t;
        if (p.brake > 0.05 && pressedWas <= 0.05 && !strcmp(plan.why, "car") && v > 11 && !rescue.on) {
            const Driver* first = nullptr;
            for (const Driver& c : road.cars) if (c.s > s && std::fabs(c.d - d) < 2.3 && (!first || c.s < first->s)) first = &c;
            if (first && v - first->v > 1.5) {
                const double gap = first->s - s - (first->length + kind.length) / 2, closes = v - first->v;
                out.gaps.push_back(gap), out.ttcs.push_back(gap / closes), out.needs.push_back(closes * closes / 2 / std::max(gap, 0.5));
            }
        }
        if (p.brake > 0.05 || p.gas > 0.3) pressedWas = p.brake;
        // What the car makes of it.
        strays = !rescue.on && hands.feel.strays > 0.6 && v > 8 ? strays + dt : 0;
        if (strays > 1.5 && out.alarm < 0) out.alarm = t;
        const double takes = world.wheel == World::kFine || t < 10 ? 1 : world.wheel == World::kDead ? 0 : -1;
        if (takes < 1 && (out.alarm >= 0 || t > 40)) break;
        steerWas[0] += (takes * p.steer - steerWas[0]) * std::min(1., dt / lag);
        double wants = steerWas[0] * Hands::turnsBy(std::fabs(v)) * turnsAt(std::fabs(v));
        const double most = holds / std::max(v * v, 9.);
        const bool slides = std::fabs(wants) > most;
        wants = std::clamp(wants, -most, most);
        bend += (wants - bend) * std::min(1., dt / (0.07 + later + 0.0025 * std::fabs(v)));
        const double stops = (brakes * brakesDo(p.brake) + 0.4 + (slides ? 3 : 0)) * dt, pushes = p.gas >= 0 ? gasGives(std::fabs(v)) * pulls * p.gas : v > -8 ? 4 * p.gas : 0;
        v += (p.brake > 0 ? 0 : pushes) * dt, v = std::fabs(v) < stops && p.gas == 0 ? 0 : v - std::copysign(std::min(stops, std::fabs(v)), v);
        nose += bend * v * dt;
        course += follows ? std::remainder(nose - course, 2 * kPi) * std::min(1., dt / follows) : bend * v * dt;
        at = at + Vec{std::cos(course), std::sin(course)} * (v * dt);
        const double was = s;
        road.find(at, &s, &d);
        if (s > road.mid.size() - 450) break;
        out.metres += std::max(0., s - was), out.seconds += dt, out.top = std::max(out.top, v), out.off = std::max(out.off, hands.off);
        if (std::fabs(v) < 20 / 3.6) out.under20 += dt;
        for (const Road::Exit& e : road.exits) if (was < e.gore + 20 && s >= e.gore + 20 && d < road.right) out.exits++;
        if (d - kind.width / 2 < road.rightAt(s) - 0.4 || d + kind.width / 2 > road.left + 0.4) out.beside += dt;
        if (std::fabs(v) < 1) out.slow += dt;
        if (road.other && d > road.left + 3) out.wrong += dt;
        // Held up behind somebody although another lane is free: what a good driver would use.
        if (!strcmp(plan.why, "car") && (v < 30 || world.fast)) {
            out.held += dt;
            bool way = false;
            for (int lane = -road.lanesRight; lane <= (road.twoWay ? 0 : road.lanesLeft); lane++) {
                if (std::fabs(lane * kLane - d) < 2) continue;
                bool free = true;
                for (const Driver& c : road.cars) free = free && (std::fabs(c.d - lane * kLane) > 2 || c.s < s - 12 || c.s > s + 50);
                for (const Block& b : road.solid) free = free && (lane * kLane + 1 < b.right || lane * kLane - 1 > b.left || b.to < s || b.from > s + 120);
                way |= free && std::fabs(lane * kLane - d) < 5;
            }
            if (way) out.could += dt;
        }
        // The same as it was counted in the drive of 26 December: as fast as the one ahead, near him, and a lane next to his is free from just behind the car to well past him.
        {
            const Driver* first = nullptr;
            for (const Driver& c : road.cars) if (c.s > s && std::fabs(c.d - d) < 1.7 && c.v > 3 && (!first || c.s < first->s)) first = &c;
            const double gap = first ? first->s - s - (first->length + kind.length) / 2 : 99;
            if (first && gap < 35 && v - first->v < 7) {
                out.behind += dt;
                bool way = false;
                for (int lane = -road.lanesRight; lane <= (road.twoWay ? 0 : road.lanesLeft); lane++) {
                    if (std::fabs(std::fabs(lane * kLane - first->d) - kLane) > 1) continue;
                    bool free = true;
                    for (const Driver& c : road.cars) if (std::fabs(c.d - lane * kLane) < 1.9) { const double his = std::fabs(c.s - s) - (c.length + kind.length) / 2; free = free && (c.s < s ? his > 7 : his > gap + 18); }
                    for (const Block& b : road.solid) free = free && (lane * kLane + 1 < b.right || lane * kLane - 1 > b.left || b.to < s || b.from > s + 120);
                    way |= free;
                }
                if (way) out.missed += dt;
            }
        }
        // Where he gets nowhere the game's driver takes over. Here somebody lifts the car over it.
        stands = std::fabs(v) < 0.7 ? stands + dt : std::fabs(v) > 6 ? 0 : stands;
        if (stands > 25) {
            if (show) printf("%5.1f STOOD at s %.0f d %.1f, plan ok %d to %.1f why %s\n", t, s, d, plan.ok, plan.to, plan.why);
            stands = 0, out.stops++, s += 60, d = 0, v = 8, at = road.at(s, d), course = nose = road.heading(s), bend = 0, planner.forget(), rescue.forget(t);
            for (Driver& c : road.cars) if (std::fabs(c.s - s) < 15 && std::fabs(c.d - d) < 3) c.s += 1e5;
        }
        // What it runs into.
        walled -= dt, touching -= dt;
        for (const Block& b : road.solid)
            if (s + kind.length / 2 > b.from && s - kind.length / 2 < b.to && d + kind.width / 2 - 0.05 > b.right && d - kind.width / 2 + 0.05 < b.left) {
                if (walled <= 0 && std::fabs(v) > 2.5) {
                    out.walls++, out.crashes += std::fabs(v) > 8, out.worst = std::max(out.worst, v);
                    if (show) printf("%5.1f WALL at %.0f km/h, d %.1f of %.1f..%.1f, plan ok %d to %.1f why %s off %.1f\n", t, v * 3.6, d, b.right, b.left, plan.ok, plan.to, plan.why, hands.off);
                }
                walled = 1.5, v *= std::pow(std::fabs(v) > 3 ? 0.3 : 0.05, dt);
                const double push = d < (b.right + b.left) / 2 ? -1 : 1;
                at = at + gps::leftOf(line.goes(0)) * (push * 1.5 * dt);
            }
        for (Driver& c : road.cars) {
            if (std::fabs(c.s - s) < (c.length + kind.length) / 2 - 0.1 && std::fabs(c.d - d) < (c.width + kind.width) / 2 - 0.05) {
                if (touching <= 0) {
                    (std::fabs(v - c.v) < 5 ? out.soft : std::fabs(v - c.v) < 10 ? out.middling : out.hard)++;
                    out.touches++, out.own += c.s > s || std::fabs(me.vd) > 0.5;
                    if (show) printf("%5.1f CAR at %.0f km/h, his %.0f, ahead %.1f, d %.1f his %.1f, plan ok %d to %.1f why %s off %.1f bend %.3f hurry %.1f his lane %.0f vd %.1f twoway %d\n", t, v * 3.6, c.v * 3.6, c.s - s, d, c.d, plan.ok, plan.to, plan.why, hands.off, line.bend(0), hurry.is, c.lane, me.vd, road.twoWay);
                }
                touching = 1.5;
                if (c.s > s && v > 0) c.v = std::max(c.v, v), v = std::max(0., std::min(v, c.v - 1));
                else if (v < 0) v = 0;
            }
        }
        if (show && int(t / 0.5) != int((t - dt) / 0.5)) printf("%5.1f s %.0f d %.1f v %.0f to %.1f why %s ok %d steer %.2f gas %.1f brake %.1f off %.1f learned %.2f/%.2f\n", t, s, d, v * 3.6, plan.to, plan.why, plan.ok, p.steer, p.gas, p.brake, hands.off, hands.car.turning(v), turnsAt(v)), printf("      bends %.3f there %.3f does %.3f, plan at %.1f holds %.0f/%.0f brakes %.0f/%.0f pulls %.2f/%.2f\n", line.bend(0), line.bend(0.5 * v), bend, plan.d[0], hands.car.holds, holds, hands.car.brakes, brakes, hands.car.pulls, pulls);
        // The others.
        if (t > nextOdd) {  // one of those ahead brakes for no reason
            nextOdd = t + u(4, 12);
            for (Driver& c : road.cars) if (c.s > s + 15 && c.s < s + 120 && c.v > 8) { c.brakes = u(1, 2.5); break; }
        }
        for (Driver& c : road.cars) {
            if (std::fabs(c.s - s) > 500) continue;
            const double dir = c.v < 0 || (road.twoWay && c.lane > 0) ? -1 : 1;
            double lead = 1e9, his = 0;
            for (const Driver& o : road.cars)
                if (&o != &c && std::fabs(o.d - c.d) < 2.2 && (o.s - c.s) * dir > 0 && std::fabs(o.s - c.s) - (o.length + c.length) / 2 < lead) lead = std::fabs(o.s - c.s) - (o.length + c.length) / 2, his = std::fabs(o.v);
            if (std::fabs(d - c.d) < 1.9 && (s - c.s) * dir > 0 && std::fabs(s - c.s) - 4.9 < lead) lead = std::fabs(s - c.s) - 4.9, his = dir > 0 ? v : 0;
            for (const Block& b : road.solid)
                if (dir > 0 && c.d + 1 > b.right && c.d - 1 < b.left && b.from > c.s && b.from - c.s < lead) lead = b.from - c.s - 4, his = 0;
            const double now = std::fabs(c.v), wantsGap = 2.5 + now * 1.1 + now * (now - his) / (2 * 3.5);
            c.v = dir * std::clamp(now + 2.5 * (1 - std::pow(now / std::min(c.wants, road.calm[size_t(std::clamp(c.s, 0., road.mid.size() - 1.))]), 4) - std::pow(std::max(wantsGap, 0.) / std::max(lead, 0.5), 2)) * dt, 0., 45.);
            if (c.brakes > 0) c.brakes -= dt, c.v = dir * std::max(now - 5 * dt, 3.);
            c.s += c.v * dt;
            if ((c.patience -= dt) < 0) {  // he changes lanes where there is room
                c.patience = u(8, 60);
                const double to = c.lane + (u(0, 1) < 0.5 ? -1 : 1);
                bool free = !road.twoWay && to >= -road.lanesRight && to <= road.lanesLeft && std::fabs(toll - c.s) > 150;
                for (const Driver& o : road.cars) free = free && (&o == &c || std::fabs(o.d - to * kLane) > 2 || std::fabs(o.s - c.s) > 14);
                if (std::fabs(d - to * kLane) < 2.2 && s - c.s < 12 && c.s - s < 8 + std::max(0., 1.2 * (v - c.v))) free = false;
                if (free) c.lane = to;
            }
            c.d += std::clamp(c.lane * kLane - c.d, -1.3 * dt, 1.3 * dt);
        }
    }
    return out;
}

struct Score { double value = 0, kmh = 0, metres = 0, seconds = 0, beside = 0, slow = 0, off = 0; int walls = 0, touches = 0, own = 0, stops = 0, rescues = 0; double worst = 0, held = 0, could = 0, aside = 0, aside95 = 0, swing = 0, swing95 = 0; int chatter = 0, alarms = 0; double alarmed = 0;
    int changes = 0, soft = 0, middling = 0, hard = 0, exits = 0, crashes = 0, aborted = 0; double under20 = 0, gap = 0, ttc = 0, need = 0, behind = 0, missed = 0, wrong = 0; };

Score score(const Weights& w, unsigned from, int many, double seconds, int which = -1, World world = World()) {
    Score all;
    std::vector<double> aside, swings, gaps, ttcs, needs;
    for (int i = 0; i < many; i++) {
        const Result r = drive(from + i, w, seconds, false, which, world);
        all.metres += r.metres, all.seconds += r.seconds, all.walls += r.walls, all.touches += r.touches, all.own += r.own, all.stops += r.stops, all.rescues += r.rescues, all.held += r.held, all.could += r.could, all.behind += r.behind, all.missed += r.missed, all.wrong += r.wrong, all.beside += r.beside, all.slow += r.slow;
        all.worst = std::max(all.worst, r.worst), all.off = std::max(all.off, r.off);
        if (r.alarm >= 0) all.alarms++, all.alarmed += r.alarm;
        all.changes += r.changes, all.soft += r.soft, all.middling += r.middling, all.hard += r.hard, all.exits += r.exits, all.crashes += r.crashes, all.aborted += r.aborted, all.under20 += r.under20;
        gaps.insert(gaps.end(), r.gaps.begin(), r.gaps.end()), ttcs.insert(ttcs.end(), r.ttcs.begin(), r.ttcs.end()), needs.insert(needs.end(), r.needs.begin(), r.needs.end());
        all.chatter += r.chatter, aside.insert(aside.end(), r.aside.begin(), r.aside.end()), swings.insert(swings.end(), r.swings.begin(), r.swings.end());
    }
    const auto at = [](std::vector<double>& of, double share) { return of.empty() ? 0 : (std::nth_element(of.begin(), of.begin() + long(share * (of.size() - 1)), of.end()), of[size_t(share * (of.size() - 1))]); };
    for (double x : aside) all.aside += x / aside.size();
    all.aside95 = at(aside, 0.95), all.swing = at(swings, 0.5), all.swing95 = at(swings, 0.95);
    all.gap = at(gaps, 0.5), all.ttc = at(ttcs, 0.5), all.need = at(needs, 0.5);
    all.kmh = all.metres / all.seconds * 3.6;
    all.value = all.kmh - 150 * (all.walls * 1.5 + all.own + 0.3 * (all.touches - all.own)) / (all.metres / 10000) / 10 - 90 * all.beside / all.seconds - 60 * all.slow / all.seconds - 6 * all.stops / (all.metres / 10000);
    return all;
}

void print(const char* name, const Score& s) {
    printf("%s: %.0f km, %.0f km/h on average, %d walls (%.0f km/h at worst), %d cars touched, %d of them by him, %.1f%% beside the road, %.1f%% standing, %d rescues, %d times stuck, %.0f%% held up and %.0f%% with a way past, %.1f m from his plan at most, score %.1f\n", name,
           s.metres / 1000, s.kmh, s.walls, s.worst * 3.6, s.touches, s.own, 100 * s.beside / s.seconds, 100 * s.slow / s.seconds, s.rescues, s.stops, 100 * s.held / s.seconds, 100 * s.could / s.seconds, s.off, s.value);
    printf("    bends: %.2f m from where it means to be, %.2f for 5%% of the time; swings by %.1f m in 4 s, %.1f for 5%%; %.1f times a minute between gas and brakes; %d false alarms\n", s.aside, s.aside95, s.swing, s.swing95, s.chatter / s.seconds * 60, s.alarms);
    fflush(stdout);
}

void printTraffic(const char* name, const Score& s) {
    const double minutes = s.seconds / 60, km100 = s.metres / 1e5;
    printf("%-13s %5.1f km/h, %4.1f%% under 20, %4.1f%% behind a car, %4.1f%% although a lane is free, %4.2f%% across the median, %4.1f%% beside the road | target moves %4.1f, %4.1f of them before it was there, gas<->brakes %4.1f a minute | brakes at %3.0f m, %3.1f s, needs %3.1f m/s2 | per 100 km: touched %4.1f slow %4.1f middling %4.1f hard, walls %4.1f, %4.1f of them hard, exits %4.1f, rescues %5.1f, stuck %4.1f\n",
           name, s.kmh, 100 * s.under20 / s.seconds, 100 * s.behind / s.seconds, 100 * s.missed / s.seconds, 100 * s.wrong / s.seconds, 100 * s.beside / s.seconds, s.changes / minutes, s.aborted / minutes, s.chatter / minutes, s.gap, s.ttc, s.need, s.soft / km100, s.middling / km100, s.hard / km100, s.walls / km100, s.crashes / km100, s.exits / km100,
           s.rescues / km100, s.stops / km100);
    fflush(stdout);
}

double* const* fields(Weights& w) {
    static double* f[11];
    f[0] = &w.end, f[1] = &w.beside, f[2] = &w.close, f[3] = &w.swerve, f[4] = &w.change, f[5] = &w.oncoming, f[6] = &w.grip, f[7] = &w.brake, f[8] = &w.room, f[9] = &w.follow, f[10] = nullptr;
    return f;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 12 && !strcmp(argv[1], "with")) {  // other weights, on many roads and in all cars
        Weights w;
        for (int i = 0; i < 10; i++) *fields(w)[i] = atof(argv[3 + i]);
        return print("with these", score(w, 900000, atoi(argv[2]), 60)), 0;
    }
    if (argc > 2 && !strcmp(argv[1], "show")) return drive(unsigned(atoi(argv[2])), Weights(), 60, true, argc > 3 ? atoi(argv[3]) : -1), 0;
    if (argc > 2 && !strcmp(argv[1], "showhills")) return drive(unsigned(atoi(argv[2])), Weights(), 60, true, argc > 3 ? atoi(argv[3]) : kGuessed, {true, true}), 0;
    // Among others, on roads with exits and with a GPS line that jumps, as in the drive of 25 December at 17:58.
    if (argc > 2 && !strcmp(argv[1], "showtraffic")) return drive(unsigned(atoi(argv[2])), Weights(), 60, true, argc > 3 ? atoi(argv[3]) : kGuessed, {false, true, World::kFine, true}), 0;
    if (argc > 2 && !strcmp(argv[1], "showfast")) return drive(unsigned(atoi(argv[2])), Weights(), 60, true, argc > 3 ? atoi(argv[3]) : kGuessed, {false, true, World::kFine, true, true}), 0;
    if (argc > 2 && !strcmp(argv[1], "fast")) {
        const int only = argc > 3 ? atoi(argv[3]) : -1;
        for (int kind = std::max(only, 0); kind < (only < 0 ? kKindsThere : only + 1); kind++) printTraffic(kKinds[kind].name, score(Weights(), 400000, atoi(argv[2]), 60, kind, {false, true, World::kFine, true, true}));
        return 0;
    }
    if (argc > 2 && !strcmp(argv[1], "traffic")) {
        const int only = argc > 3 ? atoi(argv[3]) : -1;
        for (int kind = std::max(only, 0); kind < (only < 0 ? kKindsThere : only + 1); kind++) printTraffic(kKinds[kind].name, score(Weights(), 300000, atoi(argv[2]), 60, kind, {false, true, World::kFine, true}));
        return 0;
    }
    // In the hills, where it weaved in the game, with cars that answer as slowly as the one there did; "late" is the same on all sorts of roads.
    if (argc > 2 && (!strcmp(argv[1], "hills") || !strcmp(argv[1], "late"))) {
        for (int kind = argc > 3 ? atoi(argv[3]) : 0; kind < kKindsThere; kind++) print(kKinds[kind].name, score(Weights(), 700000, atoi(argv[2]), 60, kind, {argv[1][0] == 'h', true}));
        return 0;
    }
    if (argc > 3 && !strcmp(argv[1], "each")) {
        for (int i = atoi(argv[2]); i < atoi(argv[3]); i++) {
            const Result r = drive(unsigned(i), Weights(), 60, false);
            printf("%d: %.0f km/h, rescues %d, walls %d, touches %d/%d, stops %d, beside %.0f%%, off %.1f\n", i, r.metres / r.seconds * 3.6, r.rescues, r.walls, r.own, r.touches, r.stops, 100 * r.beside / r.seconds, r.off);
        }
        return 0;
    }
    const int many = argc > 2 && !strcmp(argv[1], "test") ? atoi(argv[2]) : 60;
    if (argc > 2 && !strcmp(argv[1], "train")) {
        const unsigned seed = unsigned(atoi(argv[2]));
        std::mt19937 r(seed);
        std::normal_distribution<double> n;
        Weights best;
        double spread = 0.35;
        const int rounds = argc > 3 ? atoi(argv[3]) : 60;
        Score now = score(best, 1000, 40, 45);
        print("start", now);
        for (int i = 0; i < rounds; i++) {
            Weights next = best;
            for (double* const* f = fields(next); *f; f++) if (r() % 2) **f *= std::exp(spread * n(r));
            next.grip = std::clamp(next.grip, 0.45, 0.85), next.brake = std::clamp(next.brake, 0.35, 0.8), next.room = std::clamp(next.room, 0.2, 0.9);
            // On the same roads for both, and other ones every few rounds.
            const unsigned roads = 1000 + 1000 * seed + 60 * (i / 6);
            if (i % 6 == 0) now = score(best, roads, 90, 50);
            const Score s = score(next, roads, 90, 50);
            if (s.value > now.value) best = next, now = s, print("better", s), [&] { for (double* const* f = fields(best); *f; f++) printf("%.3g ", **f); puts(""); }(), spread = std::min(0.5, spread * 1.15);
            else spread = std::max(0.08, spread * 0.96);
        }
        for (double* const* f = fields(best); *f; f++) printf("%.3g ", **f);
        printf("\n");
        return 0;
    }
    bool good = true;
    // A wheel that does nothing, or the wrong thing, should be seen. Often the car is off the road or slow before that is certain, so not each time.
    for (const World::Wheel wheel : {World::kDead, World::kReversed}) {
        const Score s = score(Weights(), 800000, 60, 60, -1, {true, false, wheel});
        printf("%s: seen %d times of 60, after %.1f s\n", wheel == World::kDead ? "a dead wheel" : "a wheel that turns the other way", s.alarms, s.alarmed / std::max(s.alarms, 1) - 10);
        good = good && (wheel != World::kDead || s.alarms >= 15);
    }
    // Roads that he hasn't practised on, in each kind of car.
    const int only = argc > 3 && !strcmp(argv[1], "test") ? atoi(argv[3]) : -1;
    for (int kind = std::max(only, 0); kind < (only < 0 ? kKindsThere : only + 1); kind++) {
        const Score s = score(Weights(), 500000, many, 60, kind);
        print(kKinds[kind].name, s);
        good = good && s.alarms <= many / 100 && s.walls <= many / 20 && s.own <= many / 12 && s.kmh > (kind < 6 ? 75 : 55);
    }
    printf("%s\n", good ? "pilot: all good" : "FAIL pilot");
    return !good;
}
