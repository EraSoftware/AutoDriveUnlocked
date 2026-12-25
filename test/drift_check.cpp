// Drives a model of a car around sharp bends with the slides of drift.h: does the tail come out, does the car stay on its road, and does it never spin?
// The model turns, slides and brakes as a banshee did in ViceHook's tests in the game (docs/compat/larp-20261220-w21-grip.txt and sdk/inc/main.h): full
// lock at 12 m/s turns it 72 to 79 degrees in a second, and on half the grip, with the gas down, it spins. Its driver steers as the game's did in the
// recorded drives of 4.0: by how far the road ahead is off the car's nose, up to full lock. How much grip the game takes away isn't known, so that
// is tried from nearly all of it to a third.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <deque>
#include <vector>

#include "../drift.h"
#include "../gps_line.h"

using gps::Vec;

static int g_pass, g_fail;
static void check(bool good, const char* what) { printf("%s %s\n", good ? "PASS" : "FAIL", what), good ? g_pass++ : g_fail++; }

struct Car {
    double grip;          // m/s2
    double peak, shape;   // the angle at which the tires grip most, rad, and how much they lose beyond that
    double rear, front;   // the share of the engine at the back, and of the grip at the front
    double inertia;       // m2: how much it resists being turned
};
struct Driver { double delay, looks, steers; };  // s; how far ahead he looks, s; how much he turns the wheels for each rad
struct Drive { double wide = 0, tail = 0, time = 0; int slides = 0; bool spun = false; };

static std::vector<Vec> bend(double radius, double angle) {  // to the left, after 60 m
    std::vector<Vec> road;
    for (double x = 0; x < 60; x += 5) road.push_back({x, 0});
    const int n = std::max(3, int(radius * angle / 4));
    for (int i = 0; i <= n; i++) road.push_back({60 + radius * std::sin(angle * i / n), radius - radius * std::cos(angle * i / n)});
    road.push_back(road.back() + Vec{std::cos(angle), std::sin(angle)} * 90);
    return road;
}

// One drive, on tires that keep `keeps` of their grip in a slide. With 1 there are no slides.
static Drive drive(const Car& car, const Driver& him, const std::vector<Vec>& road, double keeps, double fps) {
    constexpr double kStep = 0.004, kAxle = 1.35, kLock = 0.7, kTurns = 3.5;  // s; m from the middle to each axle; rad; rad/s that the wheels turn with
    const size_t here = size_t(gps::kBehind / gps::kStep);
    const double stiff = std::tan(std::acos(-1.) / 2 / car.shape) / car.peak;
    Drive is;
    drift::Drift slides;
    gps::Path path;
    std::deque<std::array<double, 3>> means;  // what he will do: when, with the wheel, and with the pedals
    double x = 15, y = 0, nose = 0, forward = 18, left = 0, turns = 0, wheels = 0, wheel = 0, pedal = 0, asked = 18, leads = 0;
    double nextLook = 0, nextRoad = 0, nextFrame = 0, clock = 0;
    bool loose = false, looser = false;
    for (int frame = 0; is.time < 20; is.time += kStep) {
        const double course = nose + std::atan2(left, forward), v = std::hypot(forward, left);
        if (is.time >= nextLook) {
            nextLook += 0.02;
            if (!gps::along(road, {x, y}, &path, {std::cos(course), std::sin(course)}) || path.p.size() < here + 9) break;
            is.wide = std::max(is.wide, -path.side), asked = std::min(24., gps::forBends(path, 15));
            const double ahead = (4 + him.looks * v) / gps::kStep, k = ahead - std::floor(ahead);
            const size_t i = std::min(here + size_t(ahead), path.p.size() - 2);
            const Vec to = path.p[i] + (path.p[i + 1] - path.p[i]) * k - Vec{x, y};
            const double steers = him.steers * std::remainder(std::atan2(to.y, to.x) - nose, 2 * std::acos(-1.));
            means.push_back({is.time + him.delay, std::clamp(steers, -kLock, kLock), std::clamp(2.5 * (asked - v), -12., std::fabs(steers) > 0.3 ? 3. : 6.)});
        }
        for (; !means.empty() && means.front()[0] <= is.time; means.pop_front()) wheel = means.front()[1], pedal = means.front()[2];
        wheels += std::clamp(wheel - wheels, -kTurns * kStep, kTurns * kStep);
        if (is.time >= nextRoad) {  // the plugin looks at the road ten times a second
            nextRoad += 0.1;
            const Vec there = path.tangent(std::min(here + size_t(std::clamp(v * drift::kAhead, 12., 25.) / gps::kStep + 0.5), path.p.size() - 1));
            leads = std::atan2(there.y, there.x);
        }
        if (is.time >= nextFrame) {  // frames that don't come evenly, and a clock that is off by as much; what is set in one counts from the next
            frame++, nextFrame += (1 + 0.1 * std::sin(frame * 12.9898)) / fps, clock += (1 + 0.1 * std::sin(frame * 78.233)) / fps;
            loose = looser;
            const bool was = slides.loose;
            if (keeps < 1) slides.look(clock, {v, course, nose, leads, true}, 0.35);
            looser = slides.loose, is.slides += looser && !was;
        }
        const double grip = car.grip * (loose ? keeps : 1), atFront = grip * car.front, atRear = grip * (1 - car.front);
        const double frontPedal = std::clamp(pedal * (pedal > 0 ? 1 - car.rear : 0.58), -0.95 * atFront, 0.95 * atFront);
        const double rearPedal = std::clamp(pedal * (pedal > 0 ? car.rear : 0.42), -0.95 * atRear, 0.95 * atRear);
        const auto across = [&](double angle, double most, double used) { return -std::sin(car.shape * std::atan(stiff * angle)) * std::sqrt(most * most - used * used); };
        const double front = across(std::atan2(left + kAxle * turns, forward) - wheels, atFront, frontPedal);
        const double rear = across(std::atan2(left - kAxle * turns, forward), atRear, rearPedal);
        const double toLeft = frontPedal * std::sin(wheels) + front * std::cos(wheels), was = forward;
        forward += (frontPedal * std::cos(wheels) - front * std::sin(wheels) + rearPedal + left * turns) * kStep;
        left += (toLeft + rear - was * turns) * kStep, turns += kAxle * (toLeft - rear) / car.inertia * kStep, nose += turns * kStep;
        x += (forward * std::cos(nose) - left * std::sin(nose)) * kStep, y += (forward * std::sin(nose) + left * std::cos(nose)) * kStep;
        is.tail = std::max(is.tail, -std::atan2(left, forward));
        if (is.tail > 1.2 || forward < 1) return is.spun = true, is;
    }
    return is;
}

int main() {
    const Car cars[] = {{23.5, .2, 1.45, 1, .5, 1.6}, {21.5, .25, 1.45, 1, .49, 1.4}, {21.5, .2, 1.3, 0, .47, 1.8}, {25.5, .25, 1.45, .7, .5, 1.4}, {18.6, .2, 1.35, 1, .48, 1.6}};
    const Driver drivers[] = {{.05, .3, 1}, {.12, .4, 1}, {.2, .4, 1.3}, {.1, .3, 1.8}};
    const std::vector<Vec> bends[] = {bend(9, 1.57), bend(12, 1.57), bend(16, 1.57), bend(12, 3), bend(14, 1.05)};
    constexpr double kKeeps[] = {.1, .35, .65};
    struct { double tail = 0, wide = 0, widest = 0, time = 0; int slid = 0, spun = 0, runs = 0; } all[3];
    int spunWithout = 0;
    for (const Car& car : cars)
        for (const Driver& him : drivers)
            for (const auto& road : bends)
                for (const double fps : {20., 35.}) {
                    const Drive without = drive(car, him, road, 1, fps);
                    spunWithout += without.spun;
                    for (int i = 0; i < 3; i++) {
                        const Drive with = drive(car, him, road, kKeeps[i], fps);
                        all[i].runs++, all[i].spun += with.spun;
                        if (with.spun || !with.slides) continue;
                        all[i].slid++, all[i].tail += with.tail, all[i].time += with.time - without.time;
                        all[i].wide += with.wide - without.wide, all[i].widest = std::max(all[i].widest, with.wide - without.wide);
                    }
                }
    bool out = true, stays = true, never = spunWithout == 0;
    for (int i = 0; i < 3; i++) {
        const double n = std::max(1, all[i].slid);
        printf("     %.0f%% of the grip: slides in %d of %d, the tail %.0f degrees out, %.1f m wider (%.1f at most), %.1f s slower, %d spins\n", kKeeps[i] * 100, all[i].slid,
               all[i].runs, all[i].tail / n * 57.3, all[i].wide / n, all[i].widest, all[i].time / n, all[i].spun);
        out &= all[i].slid > all[i].runs / 4 && all[i].tail / n > (i < 2 ? .22 : .07), stays &= all[i].wide / n < 1 && all[i].widest < 3, never &= all[i].spun == 0;
    }
    check(out, "the tail comes out in sharp bends");
    check(stays, "and the car stays within the lane beside its own");
    check(never, "it never spins");

    const Car car = cars[0];
    check(drive(car, drivers[0], bend(60, 1.57), .35, 25).slides == 0 && drive(car, drivers[0], bend(14, .45), .35, 25).slides == 0, "no slides in wide or gentle bends");
    // A car that turns by 1.5 rad/s, with 1.5 rad to go: when are its tires loose?
    const auto turning = [](double may, double hangs) {
        drift::Drift slides;
        double loose = 0, now = 0;
        for (int i = 0; i < 100 && now < 1; i++) {
            const double dt = hangs > 0 && loose > 0.1 && now < 5 ? hangs : 0.02;
            now += dt, loose += slides.loose * dt;
            slides.look(now, {12, 1.5 * now, 1.5 * now, 1.5 * now + 1.5, loose < may}, 0.35);
        }
        return loose;
    };
    printf("     loose for %.2f s, and for %.2f and %.2f s\n", turning(9, 0), turning(0.1, 0), turning(9, 0.3));
    check(turning(9, 0) < drift::kAtMost + 0.03, "the tires are never loose for longer than half a second");
    check(turning(0.1, 0) < 0.13, "and have their grip back at once when somebody comes");
    check(turning(0, 0) == 0, "they stay as they are where there is no room");
    printf("drift: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail != 0;
}
