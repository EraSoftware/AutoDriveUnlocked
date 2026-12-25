// How fast the game's own auto-drive goes at its Speeds 1 to 3. That changes with the road, so what it was seen to do is kept for each
// speed limit by itself, and gets better the longer it is watched. Plain arithmetic, so it can be tested without the game. Metres,
// seconds, radians.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace pace {

constexpr int kSpeeds = 3;
constexpr double kOnce = 10;  // s: holding a speed for longer without a break tells hardly more

// What something is most of the time. A driver holds the speed it means to go exactly, so that shows as a peak. What gets in between
// only slows it down for a while, now a little and now a lot.
class Peak {
public:
    explicit Peak(double step) : step_(step) {}

    void add(double value, double seconds) {
        if (!(value >= 0) || value >= step_ * kMostSteps) return;
        const size_t i = size_t(value / step_);
        if (steps_.size() <= i) steps_.resize(i + 1);
        steps_[i].time += seconds, steps_[i].sum += value * seconds;
        total_ += seconds;
        if (total_ < kRemembers) return;
        for (Step& s : steps_) s.time /= 2, s.sum /= 2;  // what is long ago counts for less
        total_ /= 2;
    }

    // The value, and for how many seconds it was about that. Of peaks that are about as high, the fastest.
    double value(double* seconds) const {
        const int count = int(steps_.size());
        const auto about = [&](int middle) {
            Step sum;
            for (int i = std::max(0, middle - 2); i <= std::min(count - 1, middle + 2); i++) sum.time += steps_[i].time, sum.sum += steps_[i].sum;
            return sum;
        };
        double most = 0;
        for (int i = 0; i < count; i++) most = std::max(most, about(i).time);
        *seconds = 0;
        for (int i = count - 1; i >= 0 && most > 0; i--) {
            const Step here = about(i);
            if (here.time < most / 2 || here.time < about(i - 1).time) continue;
            *seconds = here.time;
            return here.sum / here.time;
        }
        return 0;
    }

private:
    static constexpr double kRemembers = 240;
    static constexpr int kMostSteps = 400;
    struct Step {
        double time = 0, sum = 0;
    };
    double step_, total_ = 0;
    std::vector<Step> steps_;
};

// Speeds 1 to 3 on every kind of road, as they were seen. `limit` is the road's in m/s, 0 where it has none. Speeds count from 0 here.
class Table {
public:
    double guess[kSpeeds] = {0.7, 0.85, 1};  // of the limit, until it has been seen: far enough apart to be felt
    double without[kSpeeds] = {12, 18, 25};  // m/s, where there is no limit
    // m/s, on roads where it hasn't been seen. Parking lots and alleys have a limit of 16 km/h or so: a share of that is hardly driving, and
    // the three speeds would be the same.
    double least[kSpeeds] = {20 / 3.6, 30 / 3.6, 40 / 3.6};

    // `v` was held for some more seconds. True when that is news.
    bool add(double limit, int speed, double v, double seconds) {
        Road& road = at(limit);
        road.seen[speed].add(v, seconds);
        double held = 0;
        const double now = road.seen[speed].value(&held), was = road.speed[speed];
        if (held < kEnough) return false;
        if (held < kOdd) {
            // What doesn't go with the other roads takes longer to believe. Nearly always it is too slow, behind someone who wasn't noticed.
            road.speed[speed] = 0;
            const double fits = now / judged(limit, speed), least = limit <= 0 ? 0.25 : anySeen() ? 0.75 : 0.55;
            road.speed[speed] = was;
            if (fits < least || fits > (limit <= 0 ? 4 : 2.2)) return false;
        }
        road.speed[speed] = now, road.seconds[speed] = held;
        if (std::fabs(now - road.told[speed]) < 0.3) return false;
        road.told[speed] = now;
        return true;
    }

    // How fast it was seen to go there, 0 when it wasn't yet.
    double seen(double limit, int speed) const {
        const Road* road = find(limit);
        return road ? road->speed[speed] : 0;
    }

    // How fast it goes there: as seen, or else judging by what was seen.
    double speed(double limit, int speed) const {
        const double v = judged(limit, speed);
        return limit > 0 && seen(limit, speed) == 0 ? std::max(v, least[speed]) : v;
    }

    std::vector<double> limits(int speed) const {
        std::vector<double> all;
        for (const Road& road : roads_)
            if (road.speed[speed] > 0) all.push_back(road.limit);
        std::sort(all.begin(), all.end());
        return all;
    }

    // One speed as a line of text, in km/h: "none:61.2/40 56:47.9/112" is limit:speed/seconds.
    std::string text(int speed) const {
        std::string all;
        for (const double limit : limits(speed)) {
            const Road& road = *find(limit);
            char one[64], name[16] = "none";
            if (limit > 0) snprintf(name, sizeof name, "%.1f", limit * 3.6);
            snprintf(one, sizeof one, "%s%s:%.1f/%.0f", all.empty() ? "" : " ", name, road.speed[speed] * 3.6, road.seconds[speed]);
            all += one;
        }
        return all;
    }

    void read(int speed, const char* text) {
        while (*text) {
            char* end = nullptr;
            double limit = 0;
            if (!strncmp(text, "none", 4)) end = const_cast<char*>(text) + 4;
            else limit = strtod(text, &end) / 3.6;
            if (*end != ':') return;
            const double v = strtod(end + 1, &end) / 3.6;
            if (*end != '/') return;
            const double seconds = strtod(end + 1, &end);
            if (limit >= 0 && limit < 100 && v > 1 && v < 100 && seconds >= kEnough) {
                Road& road = at(limit);
                road.seconds[speed] = std::min(seconds, kKept), road.speed[speed] = road.told[speed] = v;
                road.seen[speed].add(v, road.seconds[speed]);
            }
            for (text = end; *text == ' ';) text++;
        }
    }

private:
    static constexpr double kEnough = 3, kOdd = 8;  // s
    static constexpr double kKept = 20;  // s: what an earlier session saw counts for no more, so that a wrong value doesn't stay
    struct Road {
        double limit = 0;
        std::vector<Peak> seen = std::vector<Peak>(kSpeeds, Peak(0.4));
        double speed[kSpeeds] = {}, seconds[kSpeeds] = {}, told[kSpeeds] = {};
    };
    std::vector<Road> roads_;

    static bool same(double a, double b) { return (a > 0) == (b > 0) && std::fabs(a - b) < 0.7; }

    double judged(double limit, int speed) const {
        if (const Road* road = find(limit))
            if (const double v = there(*road, speed)) return v;
        if (limit <= 0) return without[speed];
        double lowLimit = 0, low = 0, highLimit = 0, high = 0, lowerLimit = 0, lower = 0;  // the nearest roads it was seen on, either side
        for (const Road& road : roads_) {
            const double v = road.limit > 0 ? there(road, speed) : 0;
            if (v <= 0) continue;
            if (road.limit > limit) {
                if (highLimit == 0 || road.limit < highLimit) highLimit = road.limit, high = v;
            } else if (road.limit > lowLimit) {
                lowerLimit = lowLimit, lower = low, lowLimit = road.limit, low = v;
            } else if (road.limit > lowerLimit) {
                lowerLimit = road.limit, lower = v;
            }
        }
        if (lowLimit == 0 && highLimit == 0) return limit * guess[speed];
        if (lowLimit == 0) return high * limit / highLimit;
        if (highLimit > 0) return low + (high - low) * (limit - lowLimit) / (highLimit - lowLimit);
        // Faster than any road so far: on as between the last two, as a speed may have an end to it. Never much over the limit.
        double rise = low / lowLimit;
        if (lowerLimit > 0) rise = std::min(rise, std::max(0., (low - lower) / (lowLimit - lowerLimit)));
        return std::min(low + rise * (limit - lowLimit), std::max(low, 1.1 * limit));
    }

    bool anySeen() const {
        return std::any_of(roads_.begin(), roads_.end(), [](const Road& r) { return r.speed[0] > 0 || r.speed[1] > 0 || r.speed[2] > 0; });
    }

    const Road* find(double limit) const {
        for (const Road& road : roads_)
            if (same(road.limit, limit)) return &road;
        return nullptr;
    }

    Road& at(double limit) {
        for (Road& road : roads_)
            if (same(road.limit, limit)) return road;
        roads_.emplace_back();
        roads_.back().limit = std::max(0., limit);
        return roads_.back();
    }

    // On a road where at least one of the speeds was seen; 0 on others.
    double there(const Road& road, int speed) const {
        if (road.speed[speed] > 0) {
            // What is wrong is nearly always too slow. And a slower speed is never the faster one.
            double v = road.speed[speed];
            for (int slower = 0; slower < speed; slower++) v = std::max(v, road.speed[slower]);
            return v;
        }
        for (int away : {1, 2})
            for (int other : {speed - away, speed + away})
                if (other >= 0 && other < kSpeeds && road.speed[other] > 0) return road.speed[other] * ratio(speed, other, road.limit);
        return 0;
    }

    // How two of the speeds compare, by the road nearest in speed limit where both were seen.
    double ratio(int a, int b, double limit) const {
        double closest = 1e9, best = limit > 0 ? guess[a] / guess[b] : without[a] / without[b];
        for (const Road& road : roads_)
            if (road.speed[a] > 0 && road.speed[b] > 0 && std::fabs(road.limit - limit) < closest)
                closest = std::fabs(road.limit - limit), best = there(road, a) / there(road, b);
        return a < b ? std::min(1., best) : std::max(1., best);
    }
};

// Tells when a drive shows how fast its driver means to go: at a steady speed with nothing in the way, on a road whose limit hasn't just
// changed. And when it shows how much gas the driver gives at most: while it is speeding up.
class Watch {
public:
    struct Look {
        double now = 0;     // s
        int drive = 0;      // any number for whoever drives at whichever speed; 0 when nobody does
        double limit = 0;   // the road's, m/s; 0 when it has none
        double v = 0, top = 60;  // m/s: now, and as fast as the vehicle goes
        double turning = 0;      // rad/s
        double room = 1e9;       // m to the vehicle ahead in its lane
        double gas = 0, brake = 0, steer = 0;
    };

    double steady = 0;      // what the last look adds: s, less when the speed wasn't quite steady
    double speedingUp = 0;  // the same for the gas

    void look(const Look& l) {
        const double dt = l.now - last_.now;
        steady = speedingUp = 0;
        const bool goesOn = l.drive == last_.drive && dt > 0 && dt < 1;
        if (!goesOn || std::fabs(l.limit - last_.limit) > 0.3) since_ = l.now;
        if (!goesOn) speeds_.clear();
        if (l.room < std::max(15., kFollows * l.v) || std::fabs(l.turning * l.v) > kBend || l.v < 3) blocked_ = l.now;
        last_ = l;
        if (l.drive == 0) return;
        speeds_.push_back({l.now, l.v});
        while (l.now - speeds_.front().at > kWindow + 0.01) speeds_.erase(speeds_.begin());
        const double span = l.now - speeds_.front().at;
        if (!goesOn || span < 0.7) return;

        const double gains = (l.v - speeds_.front().v) / span;
        if (l.now - blocked_ > 1 && gains > 0.4 && l.v < 13 && l.gas > 0.05 && l.brake < 0.02 && std::fabs(l.steer) < 0.2) speedingUp = dt;

        if (l.now - since_ < 2.5 || l.now - blocked_ < 1.5 || span < kWindow - 0.3 || l.v > 0.85 * l.top) return;
        double low = l.v, high = l.v, early = 0, late = 0;
        int earlies = 0, lates = 0;
        for (const Was& w : speeds_) {
            low = std::min(low, w.v), high = std::max(high, w.v);
            if (l.now - w.at > span / 2) early += w.v, earlies++;
            else late += w.v, lates++;
        }
        const double drifts = std::fabs(late / lates - early / earlies);
        if (high - low < 1 && drifts < 0.3) steady = dt;
        else if (high - low < 1.6 && drifts < 0.6) steady = 0.15 * dt;  // it may never be quite steady
        if (l.now - lastSteady_ > 1) heldFor_ = 0;
        if (steady > 0) heldFor_ += steady, lastSteady_ = l.now;
        if (heldFor_ > kOnce) steady *= 0.1;
    }

private:
    static constexpr double kWindow = 2;  // s
    static constexpr double kBend = 3;    // m/s2 across: for less than that no driver slows down
    static constexpr double kFollows = 2.3;  // s behind the next one: from further away he doesn't slow down for him yet
    struct Was {
        double at, v;
    };
    Look last_;
    double since_ = 0, blocked_ = -99, heldFor_ = 0, lastSteady_ = -99;
    std::vector<Was> speeds_;
};

// How boldly, 0 to 1, the game's driver has to be told to drive so that it speeds up with that much gas. Measured on that driver:
// 0 gives 0.15 of full gas at town speeds, and 0.6 gives 0.31.
constexpr double kBoldnessPerGas = 0.6 / (0.31 - 0.15);
inline double boldnessFor(double gas) { return std::max(0., std::min(1., (gas - 0.15) * kBoldnessPerGas)); }

}  // namespace pace
