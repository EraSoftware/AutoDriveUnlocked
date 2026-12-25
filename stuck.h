// Whether a vehicle gets anywhere, and what its driver can still try when it doesn't. Plain arithmetic, so it can be tested without the
// game. Metres, seconds.
#pragma once
#include <cmath>

namespace stuck {

enum class Next { Nothing, Again, BackUp, GiveUp };

// What a driver who gets nowhere is doing: he is trying to drive, he waits for somebody or for a light, or he does nothing at all.
enum class Driver { Tries, Waits, Idles };

// After how many seconds of getting nowhere: the driver gets his task anew (sooner when the trip has only begun, as his first one doesn't always get
// him going), backs up, backs up once more, and has had his time.
struct Times {
    double first, again, backUp, backUpAgain, giveUp;
};
constexpr Times kFastest = {1.5, 1.5, 3, 6.5, 11};
constexpr Times kCalm = {2, 4, 5.5, 8.5, 11};
constexpr Times kSlow = {25, 25, 50, 75, 125};  // what flies or floats, which may take a while to get going
constexpr double kQueue = 25;                  // for Speed 4 behind others who stand: they usually move on before that
constexpr double kPatience = 90;               // Speeds 1 to 3 wait that long at a light or in a queue

class Watch {
public:
    double nowhere = 0;  // s that count: without those that a patient driver waited

    void start(double now, double x, double y, double heading) { *this = Watch(), x_ = x, y_ = y, heading_ = heading, last_ = now, known_ = true; }

    bool trying() const { return step_ > 0; }  // it didn't get away from there by itself

    // `calm`: he drives by the rules, so he is let wait for as long as he wants to. One who does nothing gets his task anew first, and has to have
    // got somewhere on this trip.
    Next look(double now, double x, double y, double heading, double speed, Driver driver, bool calm, const Times& t) {
        if (!known_) start(now, x, y, heading);
        const double dt = now - last_;
        last_ = now;
        // A driver who has backed up is quick for a moment as well, and then stands in front of the same thing.
        if (std::hypot(x - x_, y - y_) > kSomewhere || (speed > kMoves && !trying())) return start(now, x, y, heading), began_ = false, Next::Nothing;
        // He may be turning the car round by himself. Whatever he is given to do then would undo that, so he is let.
        if (std::fabs(std::remainder(heading - heading_, 2 * 3.14159265358979323846)) > kTurns) heading_ = heading, turned_ = now;
        const bool waits = driver == Driver::Waits;
        if (calm && (waits || (driver == Driver::Idles && trying() && !began_)) && waited_ < kPatience) {
            waited_ += dt;
        } else {
            nowhere += dt;
            if (waits && !calm) queued_ += dt;
        }
        // It may also go back and forth on the spot for ever.
        const double over = waits && !calm ? nowhere - std::fmax(kQueue, t.giveUp) : nowhere - queued_ - t.giveUp;
        if (over > 0 && (speed < kStands || over > kBackAndForth)) return Next::GiveUp;
        if (speed >= kStands || now - turned_ < kTurnsFor) return Next::Nothing;
        const double due[] = {began_ ? t.first : t.again, t.backUp, t.backUpAgain};
        if (step_ >= 3 || nowhere < due[step_]) return Next::Nothing;
        return step_++ == 0 ? Next::Again : Next::BackUp;
    }

private:
    static constexpr double kSomewhere = 12, kMoves = 7;  // m from where it was, or m/s: that is getting somewhere
    static constexpr double kStands = 1, kBackAndForth = 6;  // m/s, s
    static constexpr double kTurns = 0.35, kTurnsFor = 1.5;  // rad that it has turned, and s that he is let go on with it after that
    double x_ = 0, y_ = 0, heading_ = 0, last_ = 0, turned_ = -1e9;
    double waited_ = 0, queued_ = 0;  // s: that didn't count, and that did, behind others at Speed 4
    int step_ = 0;
    bool known_ = false, began_ = true;  // began_: it hasn't got anywhere since the trip began
};

}  // namespace stuck
