// What the others on the road mean for Speed 4: whether there is an opening to get past whoever is in front, and how fast this car can go through it. Getting
// past is up to the game's driver, and he only does that when he is asked for a lot more speed than the others do. So he is asked for as much as the
// opening allows, and where there is none he is told to follow until one comes. Plain arithmetic, so it can be tested without the game.
// Metres, seconds.
#pragma once
#include <algorithm>
#include <cmath>
#include <deque>
#include <utility>
#include <vector>

#include "gps_line.h"

namespace traffic {

using gps::Seen;

// This car, along the same line as the others.
struct Mine {
    double side = 0, across = 0;  // m from the line and m/s to the side, to the left
    double speed = 0, width = 2, length = 4.8;
};

// How far this car can move over to the left and to the right before something solid or a drop is in the way, and how much of that is road, m.
struct Room {
    double free[2] = {}, road[2] = {};
};

constexpr double kLane = 3.7;       // m between the middles of two lanes in this game
constexpr double kTouch = 0.2;      // m between two cars side by side: with less than that they hit each other
constexpr double kBeside = 0.8;     // and with less than that there is no lane between them
constexpr double kMargin = 4;       // m between two cars in a lane at the end of a manoeuvre
constexpr double kGentle = 6;       // m/s2: how he comes up behind somebody when there is time for it
constexpr double kLate = 13;        // m/s2: what his brakes are good for when there isn't
constexpr double kLast = 20;        // m/s2: with a way past he is only braked when it is too late for that. He takes it 1.5 s before he is there, on average
constexpr double kFollow = 8, kFollowFor = 0.25;    // how far he stays behind somebody: m, and m for each m/s
constexpr double kPassing = 10, kPassingMost = 40;  // m/s: how much faster than somebody he gets past him. For less than that he never does
constexpr double kMovesOver = 1.5, kAcross = 3.5;   // s and m/s that he takes for getting into another lane
constexpr double kSteers = 4;       // m/s: and from slower than that he gets around somebody who is 3 m ahead or more
constexpr double kCreeps = 3;       // m/s more than somebody right in front of him, with a way past: with that he steers around him
constexpr double kSettles = 1.2;    // s: nobody goes on moving to the side for longer than that, unless he drives across the road
constexpr double kDrifts = 0.6;     // m/s to the side that mean nothing, as the line has corners where the road has none
constexpr double kStops = 5;        // m/s2: somebody who comes from the side and can stop with that before he is in the way will do so
constexpr double kComes = 2;        // m/s towards this car, from which on somebody is oncoming traffic

// What was seen in the last moments, so that a single odd look changes nothing.
class Lately {
public:
    explicit Lately(double seconds) : seconds_(seconds) {}

    void add(double now, double value) {
        while (!seen_.empty() && seen_.front().first < now - seconds_) seen_.pop_front();
        seen_.push_back({now, value});
    }

    double least() const { return std::min_element(seen_.begin(), seen_.end(), below)->second; }
    double most() const { return std::max_element(seen_.begin(), seen_.end(), below)->second; }

private:
    using Look = std::pair<double, double>;
    static bool below(const Look& a, const Look& b) { return a.second < b.second; }
    double seconds_;
    std::deque<Look> seen_;
};

// The most room of the last moments: a pole closes no side, a rail does. Any longer, and a median that ends is still room when the car gets there.
class Widest {
public:
    Room add(double now, const Room& seen) {
        Room most;
        for (const int side : {0, 1}) {
            free_[side].add(now, seen.free[side]), road_[side].add(now, seen.road[side]);
            most.free[side] = free_[side].most(), most.road[side] = road_[side].most();
        }
        return most;
    }

private:
    static constexpr double kFor = 0.35;  // s
    Lately free_[2] = {Lately(kFor), Lately(kFor)}, road_[2] = {Lately(kFor), Lately(kFor)};
};

// The speed to ask for so that the game's driver slows down by `brake` m/s2: the more he is over it, the harder he brakes. Measured in his drives with
// 4.0: 1 m/s over it he only lifts his foot, 3 m/s over it he brakes with 9 m/s2, and 5 m/s over it with 13.
inline double toBrake(double speed, double brake) { return speed - 0.6 - 0.3 * brake; }

// Somebody who drives across the road instead of along it.
inline bool crosses(const Seen& o) { return std::fabs(o.across) > std::max(3., std::fabs(o.speed)); }

inline double moves(double across, double seconds) { return std::copysign(std::max(std::fabs(across) - kDrifts, 0.), across) * seconds; }

// Where somebody is across the road in a while.
inline double sideIn(const Seen& o, double seconds) { return o.side + moves(o.across, crosses(o) ? seconds : std::min(seconds, kSettles)); }

// How much room there is between the two, side by side, when they meet.
inline double between(const Seen& o, const Mine& me, double meet) {
    return std::fabs(sideIn(o, meet) - me.side - moves(me.across, std::min(meet, kSettles))) - (o.width + me.width) / 2;
}

// Whether somebody who comes from the side can still stop before he is in this car's way.
inline bool canStop(const Seen& o, const Mine& me) {
    return o.across * o.across < 2 * kStops * (std::fabs(o.side - me.side) - (o.width + me.width) / 2 - kBeside);
}

// The way past somebody: how much faster than him this car can take it, m/s, and on which side. 0 when there is none.
struct Opening {
    double closing = 0;
    bool left = false;
};

// How much faster than somebody ahead this car can get past him at a place `side` m from the line, between the others who are there.
inline double closingAt(double side, const std::vector<Seen>& seen, const Seen& him, const Mine& me) {
    std::vector<const Seen*> there;
    for (const Seen& o : seen)
        if (&o != &him && std::fabs(sideIn(o, kSettles) - side) < (o.width + me.width) / 2 + kBeside) there.push_back(&o);
    const double gap = std::max(him.gap, 0.), his = std::max(him.speed, 0.);
    for (double closing = kPassingMost; closing >= kPassing; closing *= 0.9) {
        if (std::fabs(side - me.side) > 1 + kAcross * gap / std::clamp(me.speed - his, kSteers, closing)) continue;
        // When this car starts to move over, when it is level with him, and when it has got past him.
        const double level = gap / closing, starts = std::max(level - kMovesOver, 0.), past = (gap + him.length + me.length + kMargin) / closing;
        const bool taken = std::any_of(there.begin(), there.end(), [&](const Seen* o) {
            const double nearer = his + closing - o->speed, lengths = o->length + me.length;
            if (o->speed < -kComes) return o->gap > -lengths && o->gap < nearer * (past + kMovesOver);
            if (o->gap - nearer * (nearer > 0 ? starts : past) < -lengths - kMargin) return false;  // he is behind this car the whole time
            return o->gap - nearer * level < kMargin + nearer * std::fabs(nearer) / (2 * kGentle);  // else it must be able to slow down behind him
        });
        if (!taken) return closing;
    }
    return 0;
}

// The best way past somebody ahead. The side that this car is nearer to comes first. Beside the road it is a slow one.
inline Opening wayPast(const std::vector<Seen>& seen, const Seen& him, const Mine& me, const Room& room) {
    Opening best;
    const double his = sideIn(him, kSettles);
    const bool nearer = me.side >= his;
    for (double beside = (him.width + me.width) / 2 + kBeside; beside < 2 * kLane; beside += kLane / 4)
        for (const bool left : {nearer, !nearer}) {
            const double side = left ? his + beside : his - beside, over = left ? side - me.side : me.side - side;
            if (over > room.free[!left] + kTouch) continue;
            double closing = closingAt(side, seen, him, me);
            if (over > room.road[!left] + kTouch) closing = std::min(closing, kPassing);
            if (closing > best.closing) best = {closing, left};
        }
    return best;
}

// In the same lane ahead, within `reach` m.
inline bool inLane(const Seen& o, const Mine& me, double reach) {
    return o.gap > -1 && o.gap < reach && std::fabs(o.side - me.side) < (o.width + me.width) / 2 + kTouch;
}

// Nobody slower near enough ahead to be careful about.
inline bool clear(const std::vector<Seen>& seen, const Mine& me) {
    return std::none_of(seen.begin(), seen.end(), [&](const Seen& o) { return o.speed < me.speed + 5 && inLane(o, me, 15 + 1.5 * me.speed); });
}

// Nobody near for the next two seconds, so this car can run wide in a bend: as far as `over` to the left, or to the right where that is below 0.
inline bool alone(const std::vector<Seen>& seen, const Mine& me, double over) {
    constexpr double kFor = 2;  // s
    return std::none_of(seen.begin(), seen.end(), [&](const Seen& o) {
        const double nearer = (me.speed - o.speed) * kFor;
        if (o.gap > kMargin + std::max(nearer, 0.) || o.gap < std::min(nearer, 0.) - kMargin - o.length - me.length) return false;
        const double wide = (o.width + me.width) / 2 + kBeside, now = o.side - me.side, then = sideIn(o, kFor) - me.side;
        return std::max(now, then) > std::min(over, 0.) - wide && std::min(now, then) < std::max(over, 0.) + wide;
    });
}

// What is ahead of this car, looked at ten times a second.
class Ahead {
public:
    double most = 1e9;      // m/s that the others allow
    Opening way;            // past whoever is in front
    bool follows = false;   // somebody is in front, and there is no way past him
    bool oncoming = false;  // the way past may lead through the lanes of oncoming traffic, and nobody comes
    bool heldUp = false;    // he has been behind somebody much slower for a while

    // `wants`: m/s that he would do here without the others. `beside`: he may use the roadside to get past.
    void look(double now, const std::vector<Seen>& seen, const Mine& me, const Room& room, double wants, bool beside) {
        double allowed = 1e9;
        const Seen* front = nullptr;
        for (const Seen& o : seen) {
            const double nearer = me.speed - o.speed, meet = std::min(nearer > 0.1 ? std::max(o.gap, 0.) / nearer : 1e9, 6.);
            const double his = std::max(o.speed, 0.), follow = kFollow + kFollowFor * his, apart = between(o, me, meet);
            if (o.gap < -(o.length + me.length) || apart > kBeside || (nearer < 0.1 && o.gap > follow)) continue;
            if (crosses(o)) {
                if (apart < kTouch && !canStop(o, me)) allowed = std::min(allowed, behind(me, 0, 0, o.gap - kMargin, kLate));
                continue;
            }
            if (o.speed < -kComes) {
                // This car should be out of the lanes of oncoming traffic by now. It has to be able to stop before the two meet.
                if (apart < kTouch && meet < 3) allowed = std::min(allowed, behind(me, 0, 0, me.speed * meet - kMargin, kLate));
                continue;
            }
            const bool aside = apart > kTouch || o.gap < -1;  // it gets by, but there is no lane between the two
            const double waits = behind(me, his, 0, o.gap - follow, kGentle);
            if ((aside && his < 1) || waits > wants) continue;  // parked, or too far away to matter yet
            // The roadside is no way past unless he may use it: he would stay there.
            const Room lanes = beside ? room : Room{{room.road[0], room.road[1]}, {room.road[0], room.road[1]}};
            Opening found = wayPast(seen, o, me, lanes);
            if (found.closing == 0 && (aside || beside)) found.closing = kPassing;
            if (!front || o.gap < front->gap) front = &o, way = found;
            if (found.closing == 0) allowed = std::min({allowed, waits, behind(me, his, 0, o.gap - kMargin, kLate)});
            else allowed = std::min(allowed, behind(me, his, found.closing, o.gap - kMargin - kMovesOver * found.closing, kGentle));
            if (!aside) allowed = std::min(allowed, std::max(behind(me, his, 0, o.gap - kMargin, kLast), found.closing > 0 ? his + kCreeps : 0));
        }
        if (!front) way = Opening();
        follows = front && way.closing == 0;
        if (follows) leftUntil_ = now;
        else if (front && way.left && front->gap < kReady * std::max(me.speed - front->speed, kPassing)) leftUntil_ = now + kLeftLasts;
        oncoming = now < leftUntil_;
        allowed_.add(now, allowed);
        most = allowed_.most();

        const bool behindHim = std::any_of(seen.begin(), seen.end(), [&](const Seen& o) {
            return o.speed > -kComes && o.speed < 0.6 * wants && me.speed < o.speed + 4 && inLane(o, me, 12 + 1.2 * me.speed);
        });
        if (behindHim) lastBehind_ = now;
        if (!behindHim || behindSince_ > now) behindSince_ = now;
        heldUp = behindHim ? now - behindSince_ > kHeldFor : heldUp && now - lastBehind_ < kHeldLasts;
    }

private:
    static constexpr double kHeldFor = 1.5, kHeldLasts = 3;  // s behind him until it counts, and that it lasts once he is gone
    static constexpr double kReady = 3, kLeftLasts = 2.5;    // s before he is there from which on he may use the lanes on the left, and that this lasts
    Lately allowed_{0.25};
    double leftUntil_ = -1e9, behindSince_ = 1e9, lastBehind_ = -1e9;

    // The speed for coming up behind somebody who does `his` m/s: in `room` m it is `closing` m/s more than that, and until then it goes down by `brake`
    // m/s2. For one who appears late or moves over it is never less than it takes, so the brakes are only used as hard as they have to be.
    static double behind(const Mine& me, double his, double closing, double room, double brake) {
        const double off = me.speed - his, takes = off > closing ? (off * off - closing * closing) / (2 * std::max(room, 1.)) : 0;
        double over = std::sqrt(closing * closing + 2 * brake * std::max(room, 0.));
        if (room < 0) over = std::max(closing + 0.3 * room, closing > 0 ? kPassing : -his);
        return std::max(his + over, toBrake(me.speed, takes + 2));
    }
};

}  // namespace traffic
