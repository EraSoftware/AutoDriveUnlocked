// Checks the plain arithmetic without the game.
//
// pace.h: a made-up driver goes along roads with changing speed limits, bends, lights, hills and slower cars, at Speeds 1 to 3. How fast it
// means to go where isn't published, so there are several of it that go by different rules. What pace.h makes of watching it is compared with
// the rule.
// traffic.h, stuck.h, speed_list.h, gps_line.h and all_vehicles.h: single situations.
// g++ -std=c++20 -O2 -o rules_check rules_check.cpp && ./rules_check
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <random>
#include <string>
#include <vector>

#include "../all_vehicles.h"
#include "../gps_line.h"
#include "../pace.h"
#include "../speed_list.h"
#include "../stuck.h"
#include "../traffic.h"

namespace {

int g_failed = 0;

void check(bool good, const std::string& what) {
    printf("%s %s\n", good ? "PASS" : "FAIL", what.c_str());
    g_failed += !good;
}

using Rule = std::function<double(double limit, int speed)>;  // m/s; speed counts from 0

constexpr double kMile = 0.44704;  // m/s in a mile an hour

struct Drive {
    pace::Table table;
    pace::Watch watch;
    pace::Peak gas{0.02};
    std::mt19937 random{1};
    double now = 0, v = 0;
    std::vector<std::pair<double, int>> been;  // limit and speed
    std::vector<double> beenFor;

    double any(double low, double high) { return std::uniform_real_distribution<double>(low, high)(random); }

    void count(double limit, int speed, double seconds) {
        for (size_t i = 0; i < been.size(); i++)
            if (been[i].first == limit && been[i].second == speed) return void(beenFor[i] += seconds);
        been.push_back({limit, speed}), beenFor.push_back(seconds);
    }

    // `waves`: m/s that it swings around the speed it means to go. `unseen`: how many of the slower cars ahead aren't noticed.
    void go(const Rule& rule, double minutes, double waves = 0, double unseen = 0.1, double fullGas = 0.3, const std::vector<int>& speeds = {0, 1, 2}) {
        const double limits[] = {25 * kMile, 30 * kMile, 35 * kMile, 45 * kMile, 55 * kMile, 65 * kMile, 0};
        const double chances[] = {0.2, 0.25, 0.2, 0.12, 0.1, 0.08, 0.05};
        const double end = now + minutes * 60;
        double leftHere = 0, limit = limits[1], bend = 0, bendFor = 0, light = any(20, 60), waits = 0, slower = 0, slowerFor = 0, untilSlower = any(10, 60), hill = 0, hillFor = 0;
        bool noticed = true;
        size_t turn = 0;
        double untilTurn = any(60, 120), nextLook = 0;
        while (now < end) {
            constexpr double dt = 1 / 40.;
            now += dt;
            if ((leftHere -= v * dt) < 0) {
                leftHere = any(150, 900);
                double r = any(0, 1);
                int k = 0;
                while (k < 6 && (r -= chances[k]) > 0) k++;
                limit = limits[k];
            }
            if ((untilTurn -= dt) < 0) turn++, untilTurn = any(60, 120);
            const int speed = speeds[turn % speeds.size()];
            if ((bendFor -= dt) < -any(8, 40)) bend = any(-0.02, 0.02), bendFor = any(2, 8);
            if ((hillFor -= dt) < 0) hill = any(0, 1) < 0.2 ? any(0.3, 1.2) : 0, hillFor = any(5, 25);
            if (slowerFor > 0) slowerFor -= dt;
            else if ((untilSlower -= dt) < 0) slowerFor = any(5, 30), untilSlower = any(10, 60), slower = any(0.45, 0.95), noticed = any(0, 1) >= unseen;
            if (waits > 0) waits -= dt;
            else if ((light -= dt) < 0) light = any(20, 90), waits = any(0, 1) < 0.5 ? any(8, 25) : 0;

            const double means = rule(limit, speed), curve = bendFor > 0 ? std::fabs(bend) : 0;
            double target = means + waves * std::sin(now * 0.57);
            if (curve > 0.003) target = std::min(target, std::sqrt(3 / curve));
            if (slowerFor > 0) target = std::min(target, means * slower);
            if (waits > 0) target = 0;
            // Light or full gas depending on its manners; it eases off as it gets there.
            const double eager = std::min(1., std::max(0., (target - v) / 1.5)), pull = fullGas * 9 * (1 - v / 60) - hill;
            const double was = v;
            v = target >= v ? std::min(target, v + std::max(0., pull * eager) * dt) : std::max(target, v - (waits > 0 ? 3.5 : 1.8) * dt);
            v = std::max(0., v);
            if (v > 3 && slowerFor <= 0 && waits <= 0) count(limit, speed, dt);

            if (now < nextLook) continue;
            nextLook = now + 0.25;
            pace::Watch::Look l;
            l.now = now, l.drive = speed + 1, l.limit = limit, l.v = std::max(0., v + any(-0.15, 0.15)), l.top = 60;
            l.turning = bendFor > 0 ? bend * v : any(-0.01, 0.01);
            l.room = slowerFor > 0 && noticed ? any(8, 25) : any(0, 1) < 0.02 ? 15 : 1e9;
            l.gas = v > was ? fullGas * eager + any(-0.005, 0.005) : 0.08, l.brake = v < was - 1.5 * dt ? 0.3 : 0;
            watch.look(l);
            if (watch.steady > 0) table.add(l.limit, speed, l.v, watch.steady);
            if (watch.speedingUp > 0) gas.add(l.gas, watch.speedingUp);
        }
    }

    // How far off it is, in km/h: on average over the time it has been on each road, and at worst where it was seen for long enough.
    void judge(const Rule& rule, double* average, double* worst, std::string* where) const {
        double sum = 0, time = 0;
        *worst = 0;
        for (size_t i = 0; i < been.size(); i++) {
            const auto [limit, speed] = been[i];
            const double should = rule(limit, speed), is = table.speed(limit, speed), off = std::fabs(is - should) * 3.6;
            sum += off * beenFor[i], time += beenFor[i];
            if (off <= *worst || table.seen(limit, speed) == 0) continue;
            *worst = off;
            char text[120];
            snprintf(text, sizeof text, "Speed %d at a limit of %.0f: %.1f, should be %.1f", speed + 1, limit * 3.6, is * 3.6, should * 3.6);
            *where = text;
        }
        *average = sum / time;
    }
};

const struct {
    const char* name;
    Rule rule;
    double waves;
    double may;  // km/h that it may be off on average after 4 minutes
} kRules[] = {
    {"a share of the limit", [](double l, int i) { return l > 0 ? l * (0.8 + 0.1 * i) : 10. + i; }, 0, 1},
    {"the limit, but no more than so much", [](double l, int i) { return std::min(l > 0 ? l : 15, 13. + 4 * i); }, 0, 2.5},
    {"a bit under, on and over the limit", [](double l, int i) { return l > 0 ? l + 2 * (i - 1) : 12. + i; }, 0, 1.5},
    {"never quite steady", [](double l, int i) { return l > 0 ? l * (0.9 + 0.08 * i) : 12. + i; }, 0.6, 1.5},
    {"one speed each on all roads", [](double, int i) { return 14. + 3 * i; }, 0, 7},
};

std::string number(const char* format, double a, double b = 0) {
    char text[200];
    snprintf(text, sizeof text, format, a, b);
    return text;
}

void rules() {
    for (const auto& r : kRules)
        for (const double minutes : {4., 12., 30.}) {
            constexpr int kRuns = 40;
            double sum = 0, most = 0;
            int wrong = 0;
            std::string mostWhere = "none";
            for (int seed = 1; seed <= kRuns; seed++) {
                Drive d;
                d.random.seed(unsigned(seed));
                d.go(r.rule, minutes, r.waves);
                double average = 0, worst = 0;
                std::string where;
                d.judge(r.rule, &average, &worst, &where);
                sum += average, wrong += worst > 3;
                if (worst > most) most = worst, mostWhere = where;
            }
            const double may = minutes < 10 ? r.may : minutes < 20 ? 1.5 : 1;
            check(sum / kRuns < may && wrong <= kRuns / 5,
                  std::string(r.name) + number(", after %.0f minutes: %.2f km/h off on average", minutes, sum / kRuns) + number("; in %.0f of %.0f drives a road was more than 3 off", wrong, kRuns) + ", at worst " + mostWhere);
        }
}

// Roads and speeds it was never watched on.
void elsewhere() {
    using std::fabs;
    pace::Table t;
    const double l10 = 10 * kMile, l30 = 30 * kMile, l45 = 45 * kMile, l65 = 65 * kMile;
    check(fabs(t.speed(l30, 0) - 0.7 * l30) < 1e-9 && fabs(t.speed(l30, 1) - 0.85 * l30) < 1e-9 && fabs(t.speed(l30, 2) - l30) < 1e-9 && t.speed(0, 0) == 12, "nothing seen: guesses by the limit");
    check(fabs(t.speed(l10, 0) * 3.6 - 20) < 1e-9 && fabs(t.speed(l10, 1) * 3.6 - 30) < 1e-9 && fabs(t.speed(l10, 2) * 3.6 - 40) < 1e-9, "a parking lot: 20, 30 and 40 km/h, not a share of next to nothing");
    t.add(l30, 1, 12, 5);
    check(fabs(t.speed(l30, 1) - 12) < 1e-9 && fabs(t.speed(l65, 1) - 12 * l65 / l30) < 1e-6, "one road seen: the same share of the limit on others");
    check(fabs(t.speed(l30, 0) - 12 * 0.7 / 0.85) < 1e-6 && t.speed(l30, 0) < t.speed(l30, 1) && t.speed(l30, 1) < t.speed(l30, 2), "the other speeds beside it");
    t.add(l45, 1, 16, 5);
    const double between = t.speed((l30 + l45) / 2, 1);
    check(fabs(between - 14) < 1e-6, "between two roads that were seen");
    check(t.speed(l65, 1) > 16 && t.speed(l65, 1) < 16 * l65 / l45, "faster than all that were seen: on as between the last two");
    check(!t.add(l65, 1, 14, 5) && t.speed(l65, 1) > 18, "a speed that doesn't go with the other roads isn't believed at once");
    for (int i = 0; i < 4; i++) t.add(l65, 1, 16, 10);
    check(fabs(t.speed(80 * kMile, 1) - 16) < 1e-6, "a speed that has an end to it stays there");
    t.add(l45, 2, 20, 5);
    check(fabs(t.speed(l30, 2) - 15) < 1e-6 && fabs(t.speed(l65, 2) - 20) < 1e-6, "another speed, by how the two compare where both were seen");
    check(t.seen(l65, 2) == 0 && t.seen(l45, 2) > 0 && t.seen(l45 + 0.3, 2) > 0 && t.seen(l45 + 1, 2) == 0, "what was seen, and what is only judged");
}

void keeping() {
    pace::Table a, b;
    a.add(13.41, 1, 12.07, 200), a.add(0, 1, 8.5, 30), a.add(29.06, 1, 26.2, 12), a.add(29.06, 2, 29.1, 9);
    for (int i = 0; i < 3; i++) b.read(i, a.text(i).c_str());
    check(a.text(1) == "none:30.6/30 48.3:43.5/200 104.6:94.3/12" && a.text(0).empty(), "written down as " + a.text(1));
    check(std::fabs(b.speed(13.41, 1) - 12.07) < 0.03 && std::fabs(b.speed(0, 1) - 8.5) < 0.03 && std::fabs(b.speed(29.06, 2) - 29.1) < 0.03, "and read again");
    b.add(13.41, 1, 9, 60);
    check(std::fabs(b.speed(13.41, 1) - 9) < 0.03, "a wrong value from before is outdone within a minute");
    pace::Table c;
    for (const char* bad : {"", " ", "none", "none:", "48", "48:", "48:x/3", "48:43", "48:43/", "a:b/c", "48:43/30x9", "-5:40/30", "48:0/30", "48:nan/30", "48:43/2", "1e99:1e99/1e99"}) c.read(1, bad);
    check(c.limits(1).size() == 1 && c.speed(13.41, 1) > 11.5, "nonsense in the .ini does no harm");
}

void manners() {
    for (const double gas : {0.15, 0.3, 0.45}) {
        Drive d;
        d.go(kRules[0].rule, 6, 0, 0.1, gas);
        double held = 0;
        const double seen = d.gas.value(&held);
        check(std::fabs(seen - gas) < 0.03 && held > 1.5, number("a driver that speeds up with %.2f of full gas is seen to use %.2f", gas, seen));
    }
    check(pace::boldnessFor(0.15) == 0 && std::fabs(pace::boldnessFor(0.31) - 0.6) < 1e-9 && pace::boldnessFor(0.9) == 1, "boldness for a gas");
}

void nothingNew() {
    Drive d;
    pace::Watch::Look l;
    for (int i = 0; i < 400; i++) {  // standing, or nobody drives
        l.now = i * 0.25, l.drive = i < 200 ? 2 : 0, l.v = i < 200 ? 0 : 15;
        d.watch.look(l);
        if (d.watch.steady > 0) return check(false, "standing or driving by hand teaches nothing");
    }
    check(true, "standing or driving by hand teaches nothing");
    double sum = 0;
    for (int i = 0; i < 400; i++) l.now += 0.25, l.drive = 2, l.v = 15, l.room = i % 2 ? 30 : 1e9, d.watch.look(l), sum += d.watch.steady;
    check(sum == 0, "nor does driving behind someone");
    l.room = 1e9, l.top = 16;
    for (int i = 0; i < 400; i++) l.now += 0.25, d.watch.look(l), sum += d.watch.steady;
    check(sum == 0, "nor does a vehicle that can't go any faster");
}

// ---- Others on the road, for Speed 4 ----

using gps::Seen;

Seen other(double gap, double side, double speed, double across = 0) { return {gap, side, speed, across, 2}; }

void traffic4() {
    using namespace traffic;
    const Room wide = {{2 * kLane, 2 * kLane}, {2 * kLane, 2 * kLane}}, none, left = {{kLane, 0}, {kLane, 0}}, grass = {{2 * kLane, 2 * kLane}, {0, 0}};
    Mine me;
    me.speed = 60;
    const auto look = [&](const std::vector<Seen>& seen, const Room& room, double wants = 80, bool beside = false) {
        Ahead ahead;
        ahead.look(0, seen, me, room, wants, beside);
        return ahead;
    };

    // The way past somebody.
    const Seen slow = other(120, 0, 20);
    check(wayPast({slow}, slow, me, wide).closing == kPassingMost, "a slower car and free lanes: past it as fast as he passes anybody");
    check(wayPast({slow}, slow, me, none).closing == 0 && wayPast({slow}, slow, me, left).left, "none where rails stand on both sides, and to the left where that is free");
    check(wayPast({slow}, slow, me, grass).closing == kPassing, "slowly where it isn't road");
    const auto past = [&](const std::vector<Seen>& others, const Room& room) {
        std::vector<Seen> all = {slow};
        all.insert(all.end(), others.begin(), others.end());
        return wayPast(all, all[0], me, room);
    };
    check(past({other(122, 3.7, 20)}, left).closing == 0 && !past({other(122, 3.7, 20)}, wide).left, "two side by side close the left lane, so it is the right one");
    const double on170 = past({other(170, 3.7, 30)}, left).closing, on125 = past({other(125, 3.7, 25)}, left).closing;
    check(on170 > 30 && on125 < 25 && on125 > kPassing, number("one further on in that lane costs no more speed than it has to: %.0f and %.0f m/s more", on170, on125));
    check(past({other(-40, 3.7, 20)}, left).closing == kPassingMost && past({other(-12, 3.7, 62)}, left).closing < kPassingMost, "one far behind in that lane doesn't matter, one that comes up beside him does");
    const double near500 = past({other(500, 3.7, -25)}, left).closing, near250 = past({other(250, 3.7, -25)}, left).closing;
    check(near500 == kPassingMost && near250 == 0, number("oncoming cars: 500 m away he goes for it with %.0f m/s more, 250 m away he waits (%.0f)", near500, near250));
    check(past({other(250, 3.7, -25)}, wide).closing == kPassingMost && !past({other(250, 3.7, -25)}, wide).left, "or takes the lane without them");
    me.speed = 0;
    const Seen stands = other(8, 0, 0), touching = other(1.5, 0, 0);
    check(wayPast({stands}, stands, me, wide).closing > 0 && wayPast({touching}, touching, me, wide).closing == 0, "from standing: around one 8 m ahead, but not around one right in front of the bumper");
    me.speed = 60;

    // What he is asked for.
    check(look({slow}, wide).most > 60, "a slower car 120 m ahead with a way past it takes no speed");
    check(!look({other(150, 0, 20)}, left).oncoming && look({other(100, 0, 20)}, left).oncoming && !look({other(100, 0, 20), other(100, 3.7, 20)}, left).oncoming, "the lanes on the left are his shortly before he needs them, and only then");
    check(std::fabs(look({other(60, 0, 20)}, wide).most - 60) < 2.5, "nor 60 m ahead, where he starts to move over");
    check(look({other(24, 0, 20)}, wide).most < 57, "but when he is still behind it 24 m ahead he has to brake");
    check(look({other(24, 3.7, 20)}, wide).most > 1e6 && look({other(24, -3.7, 0)}, wide).most > 1e6, "in the lanes beside him nobody is in the way");
    const Ahead waits = look({other(120, 0, 20)}, none);
    check(waits.follows && !waits.oncoming && waits.most > 55 && waits.most < 57.5, number("with no way past he comes up behind it gently: %.0f km/h 120 m before it", waits.most * 3.6));
    me.speed = 20;
    check(std::fabs(look({other(13, 0, 20)}, none).most - 20) < 1e-9 && look({other(6, 0, 20)}, none).most < 20 && look({other(13, 0, 20)}, wide).most >= 30, "stays 13 m behind it at its speed, and goes when there is a way");
    me.speed = 0;
    check(look({stands}, none).most < 0.01 && look({stands}, none, 80, true).most >= kPassing && look({stands}, wide).most >= kPassing, "stops 8 m behind a queue: room enough to get out of it, over the roadside too");
    check(look({other(3.5, 0, 0)}, none).most < 0.01 && look({other(3.5, 0, 0)}, wide).most == kCreeps, "right behind it he creeps out, where there is a way");
    me.speed = 60;
    check(look({other(120, 0, 20)}, none, 30).most > 1e6, "somebody far away doesn't matter where a bend keeps him slower than that anyway");
    check(look({other(30, 1.9, 20)}, none).most < 60 && look({other(30, 2.5, 20)}, none).most < 60 && look({other(30, 2.5, 0)}, none).most > 1e6, "with no lane between the two he squeezes by slowly, but not by parked cars");
    check(look({other(60, 3.7, 20, -2.5)}, none).most < 60 && look({other(60, 3.7, 20, -0.5)}, none).most > 1e6, "one who moves over in front of him is in the way, one who only wavers isn't");
    check(look({other(300, 0, -25)}, wide).most > 60 && look({other(150, 0, -25)}, wide).most < 55, "head on: he has time to get out of the way, then he brakes");
    check(look({other(100, 40, 0, -15)}, wide).most > 1e6 && look({other(100, 25, 0, -15)}, wide).most < 60 && look({other(100, 25, 0, 15)}, wide).most > 1e6,
          "one who comes from the side: only when he can't stop any more");

    // Over some time.
    double now = 0;
    Ahead ahead;
    const auto drive = [&](double seconds, const std::vector<Seen>& seen, const Room& room) {
        for (const double end = now + seconds; now < end - 1e-9;) now += 0.1, ahead.look(now, seen, me, room, 80, false);
    };
    drive(1, {}, wide);
    drive(0.2, {other(30, 0, 20)}, none);
    const bool once = ahead.most > 60;
    drive(0.3, {other(30, 0, 20)}, none);
    check(once && ahead.most < 60, "an odd look or two change nothing, a quarter of a second does");
    me.speed = 12;
    drive(1, {}, wide);
    drive(1.4, {other(9, 0, 10)}, wide);
    const bool early = ahead.heldUp;
    drive(0.3, {other(9, 0, 10)}, wide);
    check(!early && ahead.heldUp, "held up: after a second and a half behind somebody slow");
    drive(2.5, {}, wide);
    const bool still = ahead.heldUp;
    drive(1, {}, wide);
    check(still && !ahead.heldUp, "and for three seconds after he is gone");
    drive(5, {other(9, 0, 60)}, wide), check(!ahead.heldUp, "not behind a fast one");
    drive(5, {other(9, 3.6, 10)}, wide), check(!ahead.heldUp, "nor beside a slow one");

    check(clear({}, me) && !clear({other(30, 0, 10)}, me) && clear({other(30, 3.6, 10)}, me) && clear({other(30, 0, 20)}, me) && clear({other(40, 0, 10)}, me),
          "the road is clear when nobody slower is in his lane close ahead");
    Lately lately(1);
    for (int i = 0; i < 30; i++) lately.add(i * 0.1, i == 5 ? 100 : i);
    check(lately.least() > 18 && lately.least() < 21 && lately.most() == 29, "the last second, and nothing from before it");
    Widest widest;
    widest.add(0, wide);
    const Room pole = widest.add(0.5, left), rail = widest.add(1.2, left);
    check(pole.free[1] == 2 * kLane && rail.free[1] == 0 && rail.road[0] == kLane, "a pole on the right closes nothing, a rail does");
}

// ---- Getting nowhere ----

void nowhere() {
    using namespace stuck;
    struct Try {
        Watch watch;
        double now = 0, heading = 0, turns = 0;  // s, rad, rad/s
        std::string did;  // what was next, with the second it came at
        Next go(double seconds, Driver driver, bool calm, const Times& times, double x = 0, double speed = 0) {
            Next last = Next::Nothing;
            for (const double end = now + seconds - 1e-9; now < end; now += 0.05, heading += 0.05 * turns) {
                const Next next = watch.look(now, x, 0, heading, speed, driver, calm, times);
                if (next == Next::Nothing) continue;
                last = next, did += number(next == Next::Again ? "again %.1f " : next == Next::BackUp ? "back %.1f " : "over %.1f ", now);
                if (next == Next::GiveUp) break;
            }
            return last;
        }
    };
    {
        Try t;
        t.go(30, Driver::Tries, false, kFastest);
        check(t.did == "again 1.5 back 3.0 back 6.5 over 11.1 " || t.did == "again 1.5 back 3.0 back 6.5 over 11.0 ", "Speed 4 in front of a wall: " + t.did);
    }
    {
        Try t;
        t.go(30, Driver::Tries, true, kCalm);
        check(t.did.find("again 2.0 back 5.5 back 8.5 over 11.") == 0, "Speeds 1 to 3 in front of a wall, right at the start: " + t.did);
        Try u;
        u.go(1, Driver::Tries, true, kCalm, 0, 12), u.now = 0, u.go(30, Driver::Tries, true, kCalm);
        check(u.did.find("again 5.0 back 6.5 back 9.") == 0, "and after a second of driving: " + u.did);
    }
    {
        Try t;
        const bool waits = t.go(89, Driver::Waits, true, kCalm) == Next::Nothing, ends = t.go(20, Driver::Waits, true, kCalm) == Next::GiveUp;
        check(waits && ends && t.now > 100, "a light that stays red is waited at for a minute and a half: " + t.did);
    }
    {
        Try t, u;
        t.go(1, Driver::Tries, true, kCalm, 0, 12);
        const Next last = t.go(60, Driver::Idles, true, kCalm);
        check(last == Next::Again && t.did == "again 5.0 ", "a driver who does nothing gets his task anew once: " + t.did);
        u.go(60, Driver::Idles, true, kCalm);
        check(u.did.find("again 2.0 back 5.5 back 8.5 over 11.") == 0, "unless he hasn't even begun: " + u.did);
    }
    {
        Try t;
        t.go(20, Driver::Waits, false, kFastest);
        const bool tries = t.go(9, Driver::Tries, false, kFastest) == Next::Nothing, ends = t.go(9, Driver::Tries, false, kFastest) == Next::GiveUp;
        check(tries && ends, "Speed 4 in a queue that drives off after 20 s has all of his time from then on: " + t.did);
        Try u;
        const Next last = u.go(40, Driver::Waits, false, kFastest);
        check(last == Next::GiveUp && u.now > 24.9 && u.now < 25.3, "in one that never does he gives up a little later: " + u.did);
    }
    {
        Try t;
        const Next last = t.go(40, Driver::Tries, false, kFastest, 0, 3);
        check(last == Next::GiveUp && t.now > 16.9 && t.now < 17.3, "back and forth on the spot: " + t.did);
    }
    {
        Try t;
        t.go(4, Driver::Tries, false, kFastest), t.go(1, Driver::Tries, false, kFastest, -5, 4), t.go(0.5, Driver::Tries, false, kFastest, 0, 9);
        const bool still = t.watch.trying(), ends = t.go(20, Driver::Tries, false, kFastest) == Next::GiveUp;
        check(still && ends && t.now < 11.3, "quick for a moment after backing up isn't getting away: " + t.did);
        Try u;
        u.go(4, Driver::Tries, false, kFastest), u.go(0.5, Driver::Tries, false, kFastest, 13, 9);
        check(!u.watch.trying() && u.watch.nowhere == 0, "13 m further on it is");
    }
    {
        Try t;
        t.turns = 0.3;
        const bool leaves = t.go(9, Driver::Tries, false, kFastest) == Next::Nothing;
        t.go(20, Driver::Tries, false, kFastest);
        check(leaves && t.did.find("over 11.") == 0, "a driver who turns the car round is let, and has as long as any: " + t.did);
        Try u;
        u.turns = 0.3, u.go(4, Driver::Tries, false, kFastest), u.turns = 0, u.go(4, Driver::Tries, false, kFastest);
        check(u.did.find("again ") == 0 && u.did.size() > 12 && std::stod(u.did.substr(6)) > 4, "until he is done with it: " + u.did);
    }
}

// ---- The game's list of speeds ----

void list() {
    using speed_list::read;
    const struct {
        const char *is, *four, *atFour;
        int speed;
    } lines[] = {
        {"Speed [1] 2 3", "Speed [1] 2 3 4", "", 1},
        {"Speed 1 [2] 3", "Speed 1 [2] 3 4", "", 2},
        {"Speed 1 2 [3]", "Speed 1 2 [3] 4", "Speed 1 2 3 [4]", 3},
        {"Speed 1 2 ~h~[3]~s~", "Speed 1 2 ~h~[3]~s~ 4", "Speed 1 2 3 ~h~[4]~s~", 3},
        {"Speed 1 2 <b>[3]</b> ~INPUT_CONTEXT_LT~", "Speed 1 2 <b>[3]</b> 4 ~INPUT_CONTEXT_LT~", "Speed 1 2 3 <b>[4]</b> ~INPUT_CONTEXT_LT~", 3},
        {"Speed 1  2  3", "Speed 1  2  3  4", "", 0},
        {"~white~[1]~s~ ~grey~2~s~ ~grey~3~s~", "~white~[1]~s~ ~grey~2~s~ ~grey~3 4~s~", "", 1},
    };
    for (const auto& l : lines) {
        const speed_list::List list = read(l.is);
        check(list.is && list.speed == l.speed && list.withFour() == l.four && (!*l.atFour || list.atFour() == l.atFour), std::string("the list \"") + l.is + "\" with a 4: \"" + list.withFour() + "\"");
    }
    std::string wrong;
    for (const char* text : {"", "Speed", "Speed 1", "Speed 1 2", "Speed 1 2 3 4", "Speed 1 3 2", "Press 1, 2 or 3", "123", "Speed [1] [2] 3", "2 3", "10 2 3", "Drive 1 mile", "0 1 2 3", "~1~ ~2~ ~3~", "Speed 1 2, then 3"})
        if (read(text).is) wrong += std::string(" \"") + text + "\"";
    check(wrong.empty(), "other words aren't taken for it" + wrong);
    check(speed_list::usual(1) == "Speed [1] 2 3 4" && speed_list::usual(4) == "Speed 1 2 3 [4]" && read("Speed 1 2 [3]").withFour() == speed_list::usual(3), "the plugin's own list looks the same");
}

// ---- The GPS line ----

void line() {
    using namespace gps;
    const std::vector<Vec> corner = {{0, 0}, {1000, 0}, {1000, 1000}};
    Path path;
    check(along(corner, {200, 2}, &path, {1, 0}) && std::fabs(path.side - 2) < 1e-9 && std::fabs(path.p[8].x - 200) < 1e-9 && path.behind == 200, "where the car is on the line, and beside it");
    const double from800 = forBends(path, 15);
    along(corner, {960, 0}, &path, {1, 0});
    const double from40 = forBends(path, 15);
    along(corner, {1000, 300}, &path, {0, 1});
    printf("     a right angle: %.0f km/h from 800 m away, %.0f from 40 m\n", from800 * 3.6, from40 * 3.6);
    check(from800 > 100 && from40 > 15 && from40 < 32 && forBends(path, 15) > 1e6, "a corner ahead is slowed down for in time, and one behind isn't");
    // Right-angle bends, driven from end to end: the least that is asked for hardly depends on how the line is drawn, with a point every 5 or 30 m.
    const auto bend = [&](double radius, double every) {
        const double quarter = std::acos(0.);
        const int n = std::max(1, int(std::ceil(radius * quarter / every)));
        std::vector<Vec> road = {{0, 0}};
        for (int i = 0; i <= n; i++) road.push_back({300 + radius * std::sin(quarter * i / n), radius - radius * std::cos(quarter * i / n)});
        road.push_back(road.back() + Vec{0, 300});
        double least = 1e9;
        for (size_t i = 0; i + 1 < road.size(); i++)
            for (double k = 0; k < 1; k += 0.01) {
                const Vec way = road[i + 1] - road[i];
                if (along(road, road[i] + way * k, &path, way)) least = std::min(least, forBends(path, 15));
            }
        return least;
    };
    std::string all;
    bool good = true;
    for (const double radius : {15., 40., 90., 200., 400.}) {
        const double can = std::sqrt(15 * radius);
        all += number(" %.0f m %.0f:", radius, can * 3.6);
        for (const double every : {5., 30.}) {
            const double asks = bend(radius, every);
            good &= asks > 0.85 * can && asks < 1.15 * can;
            all += number(" %.0f", asks * 3.6);
        }
    }
    check(good, "how fast right-angle bends can be taken, and what is asked for on a fine and on a rough line:" + all);
    check(!along(corner, {500, 80}, &path), "80 m off the line it isn't this car's route");
    Place there, back;
    check(place(corner, {500, 3}, {1, 0}, &there) && place(corner, {500, 3}, {-1, 0}, &back) && !there.wrongWay && back.wrongWay && back.along == 500, "whether it faces the way the line goes");
    check(std::fabs(remaining(corner, {900, 0}, {1, 0}) - 1100) < 1e-9, "how much of the line is left");
    double after = 400, end = 5000;
    Vec goes, last;
    const Vec next = pointAfter(corner, &after, &goes), pin = pointAfter(corner, &end, &last);
    check(next.x == 1000 && next.y == 0 && after == 1000 && goes.x == 1 && pin.y == 1000 && end == 2000 && last.y == 1, "its next corner, and its end");
    // A sharp turn: a right angle, or half a circle of 40 m, but not one of 120 m, nor where the line jumps to another lane.
    const auto arc = [](double radius) {
        std::vector<Vec> road = {{0, 0}, {300, 0}};
        for (double way = 0; way < 2 * std::acos(0.); way += 10 / radius) road.push_back(road.back() + Vec{std::cos(way), std::sin(way)} * 10);
        return road;
    };
    const auto turn = [&](const std::vector<Vec>& road, Vec car, Vec nose = {1, 0}) { return along(road, car, &path, nose, 2400) ? untilTurn(path) : -1; };
    const double before = turn(corner, {200, 0}), behind = turn(corner, {1000, 100}, {0, 1}), tight = turn(arc(40), {0, 0}), wide = turn(arc(120), {0, 0}), jump = turn({{0, 0}, {400, 0}, {401, 7}, {900, 7}}, {0, 0});
    check(before > 780 && before <= 800 && behind > 890 && tight < 330 && wide > 650 && jump > 890,
          number("how far the next sharp turn is: %.0f and %.0f", before, behind) + number(", %.0f and %.0f", tight, wide) + number(", past a jump %.0f", jump));
    // The way there and the way back are 4 m apart.
    const std::vector<Vec> loop = {{0, 0}, {500, 0}, {500, 4}, {0, 4}};
    check(std::fabs(remaining(loop, {250, 2}, {1, 0}) - 754) < 1 && std::fabs(remaining(loop, {250, 2}, {-1, 0}) - 250) < 1, "of two stretches side by side the one that goes its way");
    along(corner, {200, 0}, &path, {1, 0});
    Other o;
    o.at = {260, 3.5}, o.velocity = {12, 0.5}, o.nose = {1, 0};
    const std::vector<Seen> seen = see(path, {o});
    check(seen.size() == 1 && std::fabs(seen[0].gap - (60 - 4.8)) < 0.1 && std::fabs(seen[0].side - 3.5) < 1e-6 && std::fabs(seen[0].speed - 12) < 1e-6 && std::fabs(seen[0].across - 0.5) < 1e-6, "another car along the line");
    o.nose = {0, 1};
    check(std::fabs(see(path, {o})[0].width - 4.8) < 1e-6, "one that stands across the road is wide");
}

// ---- The game's list of all vehicles ----

void everyone() {
    // Four places, as the game keeps them: a car that drives, one that is gone, a parked car, and nothing yet.
    struct Memory {
        uint64_t list;
        alignas(8) uint8_t header[0x38], places[4 * 0x100];
        uint32_t states[4];
    } m = {};
    const auto put = [](uint8_t* at, auto value) { memcpy(at, &value, sizeof value); };
    m.list = reinterpret_cast<uint64_t>(m.header);
    put(m.header, reinterpret_cast<uint64_t>(m.places)), put(m.header + 8, 0x100u), put(m.header + 12, 4u), put(m.header + 40, reinterpret_cast<uint64_t>(m.states)), put(m.header + 48, 0x1FFFFu);
    const auto stand = [&](int i, double x, double y, float z) {
        const double sx = std::floor(x / 32), sy = std::floor(y / 32);
        uint8_t* const at = m.places + i * 0x100;
        put(at + 0x20, uint64_t(1000 + i));
        put(at + 0x70, float(x - 32 * sx)), put(at + 0x74, float(y - 32 * sy)), put(at + 0x78, z), put(at + 0x7C, int16_t(sx)), put(at + 0x7E, int16_t(sy));
        m.states[i] = 0x20000u * uint32_t(i + 1) | 0x1FFFF;
    };
    const auto copy = [](uint64_t from, void* to, size_t size) { return from > 0xFFFF && memcpy(to, reinterpret_cast<const void*>(from), size); };
    const uint64_t game = reinterpret_cast<uint64_t>(&m.list) - all_vehicles::kList;
    all_vehicles::List list;
    bool reads = true, early = false;
    for (int i = 0; i <= 10; i++) {
        stand(0, -500 + 3 * i, 700.5, 12), stand(1, 5, 5, 5), stand(2, 40, -8, 3);
        m.states[1] = 0x40003;
        reads &= list.look(i * 0.1, game, copy);
        if (i == 1) early = !list.vehicles.empty();
    }
    check(reads && !early && list.vehicles.size() == 2, "every vehicle in the game's list, once its speed is known");
    if (list.vehicles.size() == 2) {
        const all_vehicles::Vehicle &a = list.vehicles[0], &b = list.vehicles[1];
        check(std::fabs(a.x + 470) < 0.01 && std::fabs(a.y - 700.5) < 0.01 && a.z == 12 && std::fabs(a.vx - 30) < 0.1 && std::fabs(a.vy) < 0.1 && a.model == 1000 && b.vx == 0 && b.model == 1002, "where they are and how fast they drive");
    }
    stand(0, 900, 100, 12);
    list.look(1.1, game, copy);
    check(list.vehicles.size() == 1, "another car in the same place starts anew");
    put(m.header + 8, 0x110u);
    check(!list.look(1.2, game, copy) && list.vehicles.empty(), "a list that looks different isn't read");
    m.list = 0;
    check(!list.look(1.3, game, copy), "nor one that isn't there");
}

}  // namespace

int main() {
    rules();
    elsewhere();
    keeping();
    manners();
    nothingNew();
    traffic4();
    nowhere();
    list();
    line();
    everyone();
    printf("%s\n", g_failed ? "rules: something failed" : "rules: all good");
    return g_failed != 0;
}
