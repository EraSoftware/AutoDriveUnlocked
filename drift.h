// Speed 4's drifts. Once the car turns hard in a sharp bend, its tires are made to grip less for a moment: it goes on turning, but not as far around the
// bend, so the tail comes out. The tires get their grip back as soon as the tail is far enough out, or the car has lost enough of the bend, and the
// game's driver catches it. That is all that is done to the car: he steers, and he has the pedals. The settings come from a model of a car that turns,
// slides and brakes as cars were seen to in the game (test/drift_check.cpp). Plain arithmetic, so it can be tested without the game.
// Metres, seconds, radians; to the left is positive.
#pragma once
#include <algorithm>
#include <cmath>

namespace drift {

constexpr double kSlowest = 8, kFastest = 15.5;  // m/s: faster than that, a slide costs too much room and time
constexpr double kAhead = 1.2;                   // s: that far ahead the road is looked at for the bend
constexpr double kSharp = 0.35, kOver = 0.15;    // rad that the road still turns by where a slide begins, and where the bend is over
constexpr double kTurnsIn = 1.2;                 // rad/s: how fast the car must turn. Any sooner, and it only runs wide
constexpr double kTurnsFor = 0.18;               // s: over how long that is measured, as frames don't come evenly
constexpr double kSteady = 0.12;                 // rad: with the tail further out than this it slides already
constexpr double kLead = 0.1;                    // s that the tail still goes on coming out for
constexpr double kLoses = 3.5;                   // m/s towards the outside of the bend that a slide may cost
constexpr double kAtMost = 0.5, kPause = 0.8;    // s that the tires are loose for, and between two slides

struct Look {
    double speed = 0;
    double course = 0, nose = 0;  // the way the car goes, and the way it points
    double ahead = 0;             // the way the road goes kAhead further on
    bool may = false;             // all wheels are on the ground, and there is room to run wide
};

class Drift {
public:
    bool loose = false;  // the tires are to grip less
    bool in = false;     // in a bend with a slide
    double most = 0;     // how far the tail came out in it
    double spent = 0;    // and how long the tires were loose, s

    // Called on every frame. `angle`: how far the tail should come out.
    void look(double now, const Look& l, double angle) {
        const double dt = now - last_, bend = turned(l.course, l.ahead), way = bend < 0 ? -1 : 1, out = turned(l.course, l.nose) * way;
        const bool fresh = dt > 0 && dt < 0.2;
        const double turns = fresh ? turned(nose_, l.nose) / dt * way : 0, goes = fresh ? turned(course_, l.course) / dt * way : 0;
        last_ = now, course_ = l.course, nose_ = l.nose;
        turns_ = fresh ? turns_ + (turns - turns_) * std::min(1., dt / kTurnsFor) : 0;
        if (in && (!fresh || way != way_ || std::fabs(bend) < kOver)) in = loose = false;
        if (in) most = std::max(most, out);
        const bool may = fresh && l.may && l.speed > kSlowest && l.speed < kFastest;
        if (loose) {
            spent += dt, lost_ += (pulled_ - goes * l.speed) * dt;
            loose = may && out + (turns - goes) * kLead < angle && lost_ < kLoses && now - since_ < kAtMost;
        } else if (may && std::fabs(bend) > kSharp && turns_ > kTurnsIn && std::fabs(out) < kSteady && (!in || now - since_ > kAtMost + kPause)) {
            if (!in) most = spent = 0;
            loose = in = true, way_ = way, since_ = now, pulled_ = turns_ * l.speed, lost_ = 0;
        }
    }

private:
    static double turned(double from, double to) { return std::remainder(to - from, 2 * std::acos(-1.)); }

    double way_ = 0, last_ = -1e9, course_ = 0, nose_ = 0;
    double turns_ = 0;               // rad/s into the bend
    double since_ = 0;               // when the tires were let go
    double pulled_ = 0, lost_ = 0;   // m/s2 across at that moment, and what is missing of that since then, m/s
};

}  // namespace drift
