// Loads the finished AutoDriveUnlocked.asi beside the stand-in ViceHook.dll and drives it through simulated trips.
// usage: cases.exe [controls | calm | fastest | trips]   one part of the cases, or all of them
//        cases.exe hid                                    a PlayStation controller that only Windows shows
//        cases.exe old | none | late                      an older ViceHook, none at all, or one that comes later
#include "harness.h"
#include "hid.h"

// ---- The controls and the prompts ----------------------------------------------------------------------------------

constexpr double kFlatOut = 69;  // m/s: 15 % over what the game takes the simulated car's top speed for

static void controls() {
    run("R2 goes Speed 2, 3, 4, 1; L2 goes down and stops at 1", [] {
        world("car", true, 30000, 0);
        press(DRIVE), step(2);
        CHECK(lists("Speed 1 [2] 3 4") && asks(65 / 3.6));
        r2();
        CHECK(lists("Speed 1 2 [3] 4") && settles(90 / 3.6));
        r2();
        CHECK(lists("Speed 1 2 3 [4]") && settles(kFlatOut));
        r2();
        CHECK(lists("Speed [1] 2 3 4") && settles(45 / 3.6));
        l2();
        CHECK(lists("Speed [1] 2 3 4") && settles(45 / 3.6));
        r2(), r2(), r2();
        CHECK(settles(kFlatOut));
        l2();
        CHECK(lists("Speed 1 2 [3] 4") && settles(90 / 3.6) && W->task);
    });
    run("one R2 press is one step, however long; a drifting trigger is none", [] {
        world("car", true, 30000, 0);
        press(DRIVE), step(2);
        W->pad.rightTrigger = 200, step(2);
        CHECK(asks(90 / 3.6));
        W->pad.rightTrigger = 60, step(.2), W->pad.rightTrigger = 200, step(.2);
        CHECK(asks(90 / 3.6));
        W->pad.rightTrigger = 0, step(.2), W->pad.rightTrigger = 50, step(1);
        CHECK(asks(90 / 3.6));
    });
    run("R2 held from before the start doesn't change the speed", [] {
        world("car", true, 30000, 0);
        W->pad.rightTrigger = 255, press(DRIVE), step(3);
        CHECK(asks(65 / 3.6) && W->task);
    });
    run("the game's accelerate control and W change the speed too", [] {
        world("car", true, 30000, 0);
        press(DRIVE), step(2);
        W->gas = true, step(.2), W->gas = false, step(.1);
        CHECK(asks(90 / 3.6));
        key('W', true), step(.1), key('W', false);
        CHECK(lists("Speed 1 2 3 [4]") && W->task);
    });
    run("the list of speeds looks like the game's own, with L2 and R2 behind it", [] {
        world("car", true, 60000, 0);
        step(1);
        CHECK(!W->speeds.handle);
        press(DRIVE), step(1.5);
        CHECK(lists("Speed 1 [2] 3 4") && W->speeds.count == 2);
        press(DRIVE), step(1.5);
        CHECK(!W->task && !W->speeds.handle);
    });
    run("prompt: appears with a waypoint, turns to Disable, goes away", [] {
        world("car", false);
        step(.5);
        CHECK(!W->start.handle);
        W->hasWp = true, W->wx = 6000, step(.5);
        CHECK(says("Hold: Enable Auto Drive"));
        W->pad.buttons = B, step(.7);
        CHECK(W->task && says("Hold: Disable Auto Drive"));
        W->pad.buttons = 0, step(1), W->pad.buttons = B, step(.8);
        CHECK(!W->task && says("Hold: Enable Auto Drive"));
        W->pad.buttons = 0, W->hasWp = false, step(.5);
        CHECK(!W->start.handle);
    });
    run("a hold that begins during a skip counts from the end of the skip on", [] {
        world("car", true, 6000, 0);
        press(SKIP), step(2);
        key(DRIVE, true);
        CHECK(log(30, "You've arrived") && !W->task);
        W->wx = 12000;
        CHECK(!step(.35, [] { return W->task; }) && step(.3, [] { return W->task; }));
    });
    run("prompt: not on foot, not in a parked plane, not during a skip", [] {
        world("car", true, 6000, 0);
        W->seat = false, step(.5);
        CHECK(!W->start.handle);
        world("plane", true, 6000, 0);
        W->z = 11, step(.5);
        CHECK(!W->start.handle);
        W->z = 300, step(.5);
        CHECK(says("Hold: Enable Auto Drive"));
        press(SKIP), step(1);
        CHECK(!W->start.handle);
        step(10);
    });
    run("prompt: the game's own is left alone in the cinematic camera", [] {
        world("car", true, 6000, 0);
        W->cine = true, step(.5);
        CHECK(!W->start.handle);
        W->allowed = false, step(.5);
        CHECK(says("Hold: Enable Auto Drive"));
    });
    run("prompt: comes back when a save load drops it", [] {
        world("car", true, 6000, 0);
        step(3);
        CHECK(W->start.handle);
        W->start = {}, step(3);
        CHECK(says("Hold: Enable Auto Drive"));
    });
    run("prompt refused at first is asked for again, the words show once", [] {
        world("car", true, 6000, 0);
        W->hasWp = false, step(.5), W->hasWp = W->noPrompt = true;
        const int before = W->subtitles;
        step(7);
        CHECK(!W->start.handle && W->subtitles == before + 1);
        W->noPrompt = false, step(3);
        CHECK(says("Hold: Enable Auto Drive"));
    });
    run("steering takes over", [] {
        world("car", true, 6000, 0);
        press(DRIVE), step(5);
        W->pad.thumbLX = 30000, step(.1);
        CHECK(!W->task && has("You're driving"));
    });
    run("steering held at the start is ignored until released", [] {
        world("car", true, 6000, 0);
        key('A', true), press(DRIVE), step(5);
        CHECK(W->task);
        key('A', false), step(.1), key('A', true), step(.1);
        CHECK(!W->task);
    });
    run("a key release missed by the window doesn't stick", [] {
        world("car", true, 6000, 0);
        key(DRIVE, true), step(.2), g_down[DRIVE] = false, step(2);
        CHECK(!W->task);
    });
    run("pad B hold", [] {
        world("car", true, 6000, 0);
        W->pad.buttons = B, step(1);
        CHECK(W->task);
    });
    run("d-pad without B does nothing", [] {
        world("car", true, 6000, 0);
        W->pad.buttons = RIGHT, step(1);
        CHECK(!W->task);
    });
    run("tap ducks only", [] {
        world("car", true, 6000, 0);
        W->pad.buttons = B, step(.3), W->pad.buttons = 0, step(2);
        CHECK(!W->task);
    });
    run("duck key: hold starts, hold again stops, once per hold", [] {
        world("car", true, 6000, 0);
        W->duckKey = true, step(.45);
        CHECK(!W->task);
        step(.1);
        CHECK(W->task);
        step(4);
        CHECK(W->task);
        W->duckKey = false, step(1), W->duckKey = true, step(.6);
        CHECK(!W->task);
        W->duckKey = false, step(.2);
        CHECK(!W->nativeBlocked);
    });
    run("on foot / passenger crouch hold is silent", [] {
        world("car", true, 6000, 0);
        W->seat = false, W->duckKey = true, step(3);
        CHECK(logText().size() == g_mark);
    });
    run("PS5 controller only the game can see: prompt, hold, R2, L2, steering, skip", [] {
        const auto hold = [](double seconds) { W->pad.buttons = B, step(seconds), W->pad.buttons = 0, step(.2); };
        world("car", true, 60000, 0);
        W->noPad = true, step(.5);
        CHECK(says("Hold: Enable Auto Drive"));
        hold(.3), step(1);
        CHECK(!W->task);
        hold(.8);
        CHECK(W->task && says("Hold: Disable Auto Drive"));
        r2();
        CHECK(lists("Speed 1 2 [3] 4"));
        r2();
        CHECK(lists("Speed 1 2 3 [4]") && settles(kFlatOut));
        l2();
        CHECK(settles(90 / 3.6));
        W->pad.thumbLX = 30000, step(.2);
        CHECK(!W->task && has("You're driving"));
        W->pad.thumbLX = 0, step(1), hold(.8), step(.3);
        W->pad.buttons = Y, step(.2), W->pad.buttons = 0;
        CHECK(has("skip:"));
        step(15);
        CHECK(clean());
    });

    // ---- The cinematic camera, where the game's own auto-drive works
    static const auto gameDrives = [](int speed) { W->cine = W->native = true, W->nativeV = 15, W->list = speed, simPrompts(); };
    static const auto listOf = [](int speed) { return std::string(simLabel(simListLabel(speed))); };
    run("cinematic: the 4 is in the game's own list of speeds, and stays in it after a restart", [] {
        unlearn(), world("car", true, 60000, 0);
        CHECK(listOf(2) == "Speed 1 ~h~[2]~s~ 3");
        gameDrives(2), step(1);
        CHECK(listOf(2) == "Speed 1 ~h~[2]~s~ 3 4" && listOf(3) == "Speed 1 2 ~h~[3]~s~" && !W->speeds.handle);
        CHECK(!strcmp(W->subtitle, "Speed 1 [2] 3 4"));  // shown as well for as long as the game's own list lacks it
        W->list = 3, r2(), simPrompts(), step(1);
        CHECK(listOf(3) == "Speed 1 2 ~h~[3]~s~ 4");
        l2(), l2(), W->list = 1, simPrompts(), step(1);
        CHECK(listOf(1) == "Speed ~h~[1]~s~ 2 3 4");
        W->list = 0, simPrompts(), W->cine = W->native = false, step(.7);
        CHECK(W->task && lists("Speed ~h~[1]~s~ 2 3 4"));  // the plugin's own list has the game's own words by now
        r2(), r2();
        CHECK(lists("Speed 1 2 ~h~[3]~s~ 4"));
        r2();
        CHECK(lists("Speed 1 2 3 ~h~[4]~s~"));
        steer(), restart();
        CHECK(listOf(1) == "Speed ~h~[1]~s~ 2 3 4" && listOf(2) == "Speed 1 ~h~[2]~s~ 3 4" && listOf(3) == "Speed 1 2 ~h~[3]~s~ 4");
        CHECK(setting("list_label2").size() == 10);
        world("car", true, 60000, 0);
        const int before = W->subtitles;
        gameDrives(2), step(1), r2();
        CHECK(W->subtitles == before);
    });
    run("cinematic: the 4 comes as soon as the game has loaded its words, and again when it loads them anew", [] {
        unlearn(), setting("list_label2", "0x7B20F4D2"), W->noWords = true, restart(), step(5);
        CHECK(listOf(2) == "Speed 1 ~h~[2]~s~ 3" && logText().find("list of speeds") == std::string::npos);
        W->noWords = false, step(1.5);
        CHECK(listOf(2) == "Speed 1 ~h~[2]~s~ 3 4");
        simForget(), step(1.5);  // the game has loaded its own words over it
        CHECK(listOf(2) == "Speed 1 ~h~[2]~s~ 3 4");
        world("car", true, 60000, 0);
        const int before = W->subtitles;
        gameDrives(2), step(1);
        CHECK(W->subtitles == before);  // it was there from the start
        unlearn();
    });
    run("cinematic: a list that can't be found is left alone, and the words are shown with every press", [] {
        unlearn(), world("car", true, 60000, 0);
        W->noLabels = true, gameDrives(2), step(1);
        CHECK(!strcmp(W->subtitle, "Speed 1 [2] 3 4"));
        r2();
        CHECK(!strcmp(W->subtitle, "Speed 1 2 [3] 4"));
        step(15);
        CHECK(has("wasn't found") && has("words \"Speed 1 ~h~[2]~s~ 3\"") && listOf(2) == "Speed 1 ~h~[2]~s~ 3" && setting("list_label2").empty());
    });
    run("cinematic: another version of the game, whose prompts can't be looked at", [] {
        unlearn(), world("car", true, 60000, 0);
        W->otherGame = true, gameDrives(2), step(12);
        CHECK(has("can't be looked at") && listOf(2) == "Speed 1 ~h~[2]~s~ 3");
        r2(), r2();
        CHECK(W->task && lists("Speed 1 2 3 [4]"));
        restart();
    });
    run("cinematic: a label that means something else after an update is left alone", [] {
        unlearn(), setting("list_label2", "0x44556677"), restart();
        CHECK(!strcmp(simLabel(0x44556677), "Drive 1 mile") && logText().find("something else now") != std::string::npos);
        setting("list_label2", nullptr);
    });
    run("cinematic: extend_list=0 leaves the game's list alone", [] {
        unlearn(), setting("extend_list", "0"), restart(), world("car", true, 60000, 0);
        gameDrives(2), step(3);
        CHECK(listOf(2) == "Speed 1 ~h~[2]~s~ 3" && !strcmp(W->subtitle, "Speed 1 [2] 3 4"));
        setting("extend_list", nullptr), unlearn();
    });
    run("cinematic: R2 above the game's Speed 3 is 4", [] {
        world("car", true, 60000, 0);
        gameDrives(2), step(.5), r2();
        CHECK(W->native && !W->task);
        r2(), W->list = 0, simPrompts();
        CHECK(!W->native && W->task && lists("Speed 1 2 3 [4]") && settles(kFlatOut));
        W->pad.thumbLX = 30000, step(.5);  // steering does nothing there, as in the game
        CHECK(W->task);
        W->pad.thumbLX = 0, l2();
        CHECK(W->task && settles(90 / 3.6));
        W->pad.buttons = B, step(1.5);
        CHECK(!W->task && !W->native);
    });
    run("cinematic: L2 is followed too", [] {
        world("car", true, 60000, 0);
        gameDrives(2), step(.5), l2(), l2(), r2(), r2();
        CHECK(W->native && !W->task);
        r2();
        CHECK(W->task);
    });
    run("the cinematic camera is left: it drives on at the same speed", [] {
        world("car", true, 60000, 0);
        gameDrives(2), step(.5), r2();
        W->cine = W->native = false, step(.5);
        CHECK(W->task && W->nativeBlocked && has("driving on at Speed 3") && lists("Speed 1 2 [3] 4"));
    });
    run("the cinematic camera is left without a pin, or with the game's drive stopped: nothing starts", [] {
        world("car", false);
        gameDrives(2), step(.5), W->cine = W->native = false, step(1);
        CHECK(!W->task);
        world("car", true, 60000, 0);
        gameDrives(2), step(.5), W->native = false, step(2), W->cine = false, step(1);
        CHECK(!W->task);
    });
    run("cinematic: refused by the game, ours starts", [] {
        world("car", true, 6000, 0);
        W->cine = W->refuse = true, W->pad.buttons = B, step(1.9);
        CHECK(!W->task);
        step(.2);
        CHECK(W->task);
    });
    run("cinematic: the game's own runs, its delay is learned and used", [] {
        world("car", true, 6000, 0);
        W->cine = true, W->pad.buttons = B, step(3);
        CHECK(W->native && !W->task && (has("hold is 0.7") || has("hold is 0.8")));
        W->pad.buttons = 0, step(.5), W->pad.buttons = B, step(3);
        CHECK(!W->native && !W->task);
        W->pad.buttons = 0, step(.2), W->cine = false, W->pad.buttons = B, step(.75);
        CHECK(!W->task);
        step(.1);
        CHECK(W->task);
        W->cine = true, W->pad.buttons = 0, step(.5), W->pad.buttons = B, step(1);
        CHECK(!W->task && !W->native);
        step(2);
        CHECK(!W->native);
        W->pad.buttons = 0, step(.2);
        CHECK(!W->nativeBlocked);
    });
    run("the learned delay survives a restart", [] {
        world("car", true, 6000, 0);
        reload(), step(.1), g_mark = 0;
        CHECK((has("hold duck for 0.8") || has("hold duck for 0.7")) && !has("s (not measured yet)"));
    });
}

// ---- Speeds 1 to 3 -------------------------------------------------------------------------------------------------

// A road whose limit changes every 500 to 1800 m, and a made-up rule for how fast the game's own auto-drive goes there.
static const float kEnds[] = {900, 2100, 2700, 4500, 5200}, kLimits[] = {13.41f, 20.12f, 11.18f, 29.06f, 15.65f};
static float changing(float x) {
    x = std::fmod(x, 5200.f);
    int i = 0;
    while (x >= kEnds[i]) i++;
    return kLimits[i];
}
static double means(int speed, double limit) { return std::fmin(limit * (.84 + .08 * speed), 12 + 4. * speed); }
static int g_level;

// This plugin's speed on each of those roads, at the speed it is set to: how far off it is at worst, m/s.
static double farOff(int speed) {
    double most = 0;
    for (int i = 0; i < 5; i++) {
        W->x = 5200 * 12 + (i ? kEnds[i - 1] : 0) + 20, step(12, [=] { return std::fabs(W->tv - means(speed, kLimits[i])) < .2; });
        most = std::fmax(most, std::fabs(W->tv - means(speed, kLimits[i])));
    }
    return most;
}

static void calm() {
    run("Speeds 1 to 3 go by the road's limit, and R2 and L2 leave the driver at the wheel", [] {
        unlearn(), world("car", true, 60000, 0);
        W->limit = 17, press(DRIVE), step(1.2);
        CHECK(asks(17 * .85));
        const int tasks = W->tasks;
        l2();
        CHECK(settles(17 * .7));
        r2(), r2();
        CHECK(asks(17) && W->tasks == tasks);
        W->limit = 25;
        CHECK(settles(25) && !(W->styles & 0x4000));
        r2();
        CHECK(W->tasks == tasks + 1 && W->tv > 59);
        l2();
        CHECK(W->tasks == tasks + 2 && settles(25));
        W->limit = 55;
        CHECK(settles(55 / 2.237) && has("miles an hour"));
    });
    run("Speeds 1 to 3 follow the rules of the road", [] {
        unlearn(), world("car", true, 60000, 0);
        W->limit = 17, startAt(3), step(10);
        const uint64_t stops = 1 | 2 | 0x80, wild = 4 | 0x100 | 0x200;  // for cars, people and red lights; swerving, off the road, into oncoming traffic
        CHECK((W->styles & stops) == stops && !(W->styles & wild) && !W->racing && !W->smooth && W->raceMod == 0);
    });
    run("a parking lot with a limit of 16 km/h: the three speeds still drive, each at its own", [] {
        unlearn(), world("car", true, 60000, 0);
        W->limit = 4.47f, startAt(1);
        CHECK(settles(20 / 3.6));
        r2();
        CHECK(settles(30 / 3.6));
        r2();
        CHECK(settles(40 / 3.6));
    });
    run("a very short trip from a parking lot gets there, at each speed", [] {
        for (int speed = 1; speed <= 3; speed++) {
            world("car", true, 150, 0);
            W->limit = 4.47f, startAt(speed);
            CHECK(log(60, "You've arrived"));
            CHECK(at(150, 0) < 25 && W->v < 1 && !W->task);
        }
    });
    run("a lower limit is slowed down for gently, and in good time", [] {
        unlearn(), world("car", true, 60000, 0);
        W->limit = 30, startAt(3), step(8);
        CHECK(asks(30));
        W->limit = 12;
        double last = W->tv, most = 0;
        const bool there = step(9, [&] { most = std::fmax(most, last - W->tv), last = W->tv; return asks(12); });
        printf("     at most %.1f m/s less at once\n", most);
        CHECK(there && most < 2.5);
    });
    run("a limit that changes for a moment, as on a junction, changes nothing", [] {
        unlearn(), world("car", true, 60000, 0);
        W->limit = 20, press(DRIVE), step(3);
        const float v = W->tv;
        bool same = true;
        const auto still = [&] { same &= W->tv == v; return false; };
        W->limit = 9, step(.3, still), W->limit = 20, step(1, still), W->limit = 0, step(6, still), W->limit = 20, step(2, still);
        CHECK(same && std::fabs(v - 17) < .1);
        W->limit = 0, step(10);
        CHECK(asks(65 / 3.6) && (W->style & 0x4000) && (W->style & 0x4000000));
        W->limit = 12;
        CHECK(settles(12 * .85) && !(W->style & 0x4000));
    });
    run("the game's own speeds are learned road by road, and driven", [] {
        unlearn(), world("car", true, 200000, 0);
        g_limitAt = changing, g_gameMeans = [] { return means(g_level, W->limit); };
        W->cine = W->native = true;
        const size_t from = recorded().size();
        g_level = 2, step(420), r2(), g_level = 3, step(330), l2(), l2(), g_level = 1, step(420);
        CHECK(W->native && !W->task);
        W->cine = W->native = false, step(.5);
        CHECK(W->task && has("driving on at Speed 1"));
        const double one = farOff(1);
        r2();
        const double two = farOff(2);
        r2();
        const double three = farOff(3);
        printf("     at most %.2f, %.2f, %.2f m/s off; Speed 2: %s\n", one, two, three, setting("game_speed2_car").c_str());
        CHECK(one < .3 && two < .3 && three < .3);
        const std::string drives = recorded().substr(from);
        CHECK(many(drives, ",game2,") > 3000 && drives.find(",limit_kmh,") != std::string::npos);
        CHECK(many(drives, ",0,105,0,") > 500 && many(drives, ",0,48,0,") > 500);
        g_mark = 0, reload(), step(.2), world("car", true, 200000, 0), press(DRIVE), step(1.5);
        CHECK(W->task);
        const double again = farOff(2);
        printf("     after a restart %.2f\n", again);
        CHECK(again < .3 && has("as the game's own does"));
    });
    run("this plugin's own speeds are compared with the game's in the log", [] {
        world("car", true, 200000, 0);
        g_limitAt = changing, press(DRIVE), step(300), press(DRIVE), step(1.5);
        CHECK(!W->task && has("this plugin's Speed 2 holds") && has("Speed 2 by the road's limit, this plugin/the game's own: 40: 40."));
    });
    run("roads it hasn't seen yet go by the ones it has", [] {
        unlearn(), world("car", true, 60000, 0);
        W->limit = 15, W->cine = W->native = true, g_gameMeans = [] { return 14.; };
        step(20), W->cine = W->native = false, step(.5);
        CHECK(W->task && settles(14));
        W->limit = 30;
        CHECK(settles(28));
        r2(), step(1);
        CHECK(W->tv > 31 && W->tv < 34);
        l2(), l2(), step(6);
        CHECK(W->tv > 22 && W->tv < 24);
    });
    run("the game's own speeds in a boat are learned too", [] {
        unlearn(), world("boat", true, 0, -60000);
        W->y = -3000, W->cine = W->native = true, W->nativeV = 17, step(20), W->cine = W->native = false, step(.5);
        CHECK(W->task && has("boat task") && asks(17));
        unlearn(), world("boat", true, 0, -60000);
        W->y = -3000, press(DRIVE), step(1.5);
        CHECK(asks(70 / 3.6));
    });
    run("a speed in the .ini is kept to, whatever the road and the game do", [] {
        unlearn(), setting("speed2_kmh_car", "50"), restart(), world("car", true, 60000, 0);
        W->limit = 30, press(DRIVE), step(2);
        CHECK(asks(50 / 3.6));
        r2();
        CHECK(settles(30));
        setting("speed2_kmh_car", nullptr);
    });
    run("what 3.0 measured is the first guess", [] {
        setting("measured_speed2_pace_car", "0.95"), setting("measured_speed2_kmh_car", "58"), unlearn();
        world("car", true, 60000, 0);
        W->limit = 20, press(DRIVE), step(1.5);
        CHECK(asks(19));
        W->limit = 0, step(10);
        CHECK(settles(58 / 3.6));
        setting("measured_speed2_pace_car", nullptr), setting("measured_speed2_kmh_car", nullptr);
    });
    run("the game says nothing about its own road: the road nodes are asked, and only then", [] {
        unlearn(), world("car", true, 60000, 0);
        W->nodeLimit = 16, press(DRIVE), step(10);
        CHECK(!W->nodeAsks && asks(65 / 3.6) && (W->style & 0x4000));
        step(20);
        CHECK(W->nodeAsks && settles(16 * .85) && !(W->style & 0x4000) && setting("road_nodes").empty());
        W->nodeLimit = 25;
        CHECK(settles(25 * .85));
        setting("road_nodes", "0"), restart(), world("car", true, 60000, 0);
        W->nodeLimit = 16, press(DRIVE), step(40);
        CHECK(!W->nodeAsks && asks(65 / 3.6));
    });
    run("the driver keeps the manners he has in the game's own auto-drive", [] {
        unlearn(), world("car", true, 60000, 0);
        W->limit = 20, press(DRIVE), step(5), r2(), step(5), l2(), l2(), step(5);
        CHECK(!W->bolds);
        r2(), r2(), r2(), step(5);
        CHECK(W->bold == 1);
        l2(), step(1);
        const int bolds = W->bolds;
        CHECK(std::fabs(W->bold - .5) < .01);
        step(5), l2(), step(5);
        CHECK(W->bolds == bolds);
    });
    run("and gives as much gas as there", [] {
        unlearn(), world("car", true, 60000, 0);
        W->limit = 20, W->cine = W->native = true, g_gameMeans = [] { return std::fmod(T, 25) < 8 ? 0. : 18.; };
        W->gasNow = .28f, step(75);
        CHECK(has("the game's Speed 2 speeds up with 0.28 of full gas") && setting("game_gas2") == "0.28");
        W->cine = W->native = false, W->gasNow = .15f, W->pull = 2, step(.5);
        CHECK(W->task && !W->bolds);
        // Stopping now and then, and giving more gas the bolder he is.
        step(120, [] { return W->v = std::fmod(T, 20) < 6 ? 0 : W->v, W->gasNow = .15f + W->bold * .267f, false; });
        CHECK(W->bolds == 1 && std::fabs(W->bold - .49) < .02 && has("evened out"));
        r2(), r2(), step(5);
        CHECK(W->bold == 1);
        press(DRIVE), step(1);
        CHECK(!W->task && std::fabs(W->bold - .49) < .02);
    });
    run("Speeds 1 to 3 wait at a red light for as long as it takes", [] {
        for (const bool named : {true, false}) {  // whether the game's own question about lights knows it, or only his foot on the brake tells
            world("car", true, 60000, 0);
            W->limit = 15, startAt(3), step(8);
            W->blocked = true, W->atLights = named, W->brakeNow = .5f, step(60);
            CHECK(W->task && !W->actions[28] && !W->actions[3] && !W->actions[22] && !has("the task once more"));
            W->blocked = W->atLights = false, W->brakeNow = 0, step(10);
            CHECK(W->task && W->v > 12);
            steer();
        }
    });
    run("Speeds 1 to 3 wait behind somebody who stands", [] {
        world("car", true, 60000, 0);
        W->limit = 15, W->ncars = 1, W->cars[0] = {500, 0, 0, 0}, W->wedge = 494, W->brakeNow = .3f;
        startAt(2), step(90);
        CHECK(W->task && std::fabs(W->x - 493.7) < 1 && !W->actions[28] && !W->actions[3]);
        W->cars[0].vx = 12, W->wedge = 0, W->brakeNow = 0, step(10);
        CHECK(W->x > 550);
    });
    run("Speeds 1 to 3 go around a parked car that is in the way", [] {
        world("car", true, 60000, 0);
        W->limit = 15, W->ncars = 1, W->parked = true, W->cars[0] = {500, 0, 0, 0}, W->wedge = 494, W->brakeNow = .3f;
        startAt(2);
        CHECK(step(60, [] { return W->v == 0; }));
        CHECK(step(15, [] { return W->x > 510; }));
        CHECK(W->task && !has("Take over"));
        step(10);
        CHECK(W->gpsTask && !(W->style & 0x104));  // the rules again
    });
    unlearn();
}

// ---- Speed 4 -------------------------------------------------------------------------------------------------------

constexpr uint64_t kWild = 4 | 8 | 32 | 0x100000, kOncoming = 0x8200, kRoadside = 0x100, kRoute = 0x4000000 | 0x80000;

// A road that bends gently to the left, 3 km long.
static void bendingRoad(double radius) {
    world("car", true);
    W->nway = 60;
    double x = -1, y = 0;
    for (int i = 0; i < W->nway; i++) W->way[i] = {float(x), float(y)}, x += 50 * std::cos(i * 50 / radius), y += 50 * std::sin(i * 50 / radius);
    W->wx = W->way[W->nway - 1].x, W->wy = W->way[W->nway - 1].y;
}
// A new start of the game, after the driver has shown that he finds his own way, or not yet.
static void ownWay(bool works) { setting("own_way_works", works ? "1" : nullptr), restart(); }

static void fastest() {
    ownWay(true);
    run("Speed 4 is asked for all the car has, whatever the limit, and may use any lane", [] {
        world("car", true, 60000, 0);
        W->limit = 12, startAt(4), step(15);
        CHECK(asks(kFlatOut) && W->v > 59 && W->style == kWild && W->bold == 1);
        W->top = 95, step(1);  // m/s: no cap of the plugin's own
        CHECK(asks(95 * 1.15));
    });
    run("Speed 4 finds his own way: to a point of the GPS line far ahead, and long before he is there to the next one", [] {
        for (const float loaded : {0.f, 1300.f, 1000.f, 500.f}) {  // m around him where the game knows its roads
            world("car", true, 200000, 0);
            W->line = 11, W->cutLine = true, W->loaded = loaded, W->apart = 90, startAt(4), step(15);
            const int tasks = W->tasks;
            float least = 999;
            W->styles = 0;
            CHECK(!step(100, [&] { return least = std::fmin(least, W->v), W->byRoad && W->ty != kOwnSide; }));
            printf("     %d points in 100 s, never slower than %.0f km/h\n", W->tasks - tasks, least * 3.6);
            CHECK(least > 59 && !(W->styles & (kOncoming | kRoadside)));
            if (loaded == 500) CHECK(W->gpsTask && W->style == (kWild | kRoute) && W->tasks == tasks);  // along the line, then
            else CHECK(W->byRoad && !(W->styles & kRoute) && W->tasks - tasks <= (loaded ? 16 : 4));
            steer();
        }
    });
    run("Speed 4 sets off along the GPS line, and until he has shown that he finds his own way he only gets near points while he is slow", [] {
        ownWay(false), world("car", true, 200000, 0);
        W->line = 11, W->cutLine = true, startAt(4);
        CHECK(W->gpsTask);
        CHECK(step(6, [] { return W->byRoad; }) && W->v > 9.9 && W->tx < W->x + 1060);
        CHECK(step(40, [] { return W->gpsTask; }) && W->v > 40);
        CHECK(!step(60, [] { return W->byRoad; }));  // a straight road shows nothing
        steer(), bendingRoad(2500), startAt(4);
        CHECK(log(15, "goes along the road"));
        for (int start = 0; start < 2; start++) {  // and it is known the next time too
            steer(), world("car", true, 200000, 0);
            W->line = 11, W->cutLine = true, startAt(4);
            CHECK(step(6, [] { return W->byRoad; }) && W->tx > W->x + 2300);
            restart();
        }
    });
    run("Speed 4 follows the GPS line around a sharp turn, and finds his own way again behind it", [] {
        world("car", true, 1449, 1500);
        W->nway = 60;
        for (int i = 0; i < W->nway; i++) W->way[i] = {float(std::fmin(1449, 50 * i - 1)), float(std::fmax(0, 50 * i - 1450))};
        startAt(4);
        CHECK(step(6, [] { return W->byRoad; }));
        CHECK(step(60, [] { return W->gpsTask; }) && W->x > 700 && W->x < 1449 - 4 * W->v);
        CHECK(!step(60, [] { return W->byRoad || W->y > 5; }) || W->gpsTask);
        CHECK(step(20, [] { return W->byRoad; }) && W->y > 5);
    });
    run("Speed 4: a driver who goes straight for his point instead of along the road is soon back on the GPS line, and has no third try", [] {
        for (const bool allRoad : {false, true}) {
            ownWay(allRoad);
            for (int trip = 1; trip <= 3; trip++) {
                bendingRoad(1200), W->beeline = true, W->allRoad = allRoad;
                double most = 0;
                startAt(4);
                CHECK(step(15, [&] { return most = std::fmax(most, offRoad(*W, W->x, W->y)), has("led off the road"); }) == (trip < 3));
                if (trip < 3) printf("     %.0f m off the line at %.0f km/h%s\n", most, W->v * 3.6, allRoad ? ", where the game takes everything for road" : "");
                CHECK(most < (trip < 3 ? allRoad ? 40 : 10 : 1) && W->gpsTask);
                CHECK(!step(15, [] { return W->byRoad; }) && offRoad(*W, W->x, W->y) < 1);
                steer();
            }
        }
        ownWay(true);
    });
    run("Speed 4: own_way=0 keeps him on the GPS line", [] {
        setting("own_way", "0"), restart(), world("car", true, 60000, 0);
        startAt(4), step(15);
        CHECK(W->gpsTask && W->style == (kWild | kRoute) && W->v > 59);
        setting("own_way", nullptr), steer(), restart();
    });
    run("Speed 4 goes another way when the pin moves", [] {
        world("car", true, 60000, 0);
        startAt(4), step(10);
        CHECK(W->byRoad && std::fabs(W->tx - 60000) < 8);
        W->wx = 30000, step(.5);
        CHECK(has("New waypoint") && W->byRoad && std::fabs(W->tx - 30000) < 8 && asks(kFlatOut));
    });
    run("Speed 4 lights the nitrous on a clear, straight road, and nowhere else", [] {
        world("car", true, 60000, 0);
        W->nitrous = true, W->top = 95, W->gasNow = 1, startAt(3), step(5);
        CHECK(!W->boosts);
        r2();
        CHECK(step(20, [] { return W->v > 96; }) && W->boosts > 1.6 * g_fps && has("nitrous lit"));
        const int all = W->boosts;
        step(3);
        CHECK(W->boosts == all);  // it can't make the car any faster now
        world("car", true, 60000, 0);
        W->nitrous = true, W->top = 95, W->gasNow = 1, W->ncars = 1, W->cars[0] = {W->x + 40, 0, 30, 0}, W->v = 25;
        startAt(4), W->boosts = 0, W->wall = 3, step(3);
        CHECK(!W->boosts);  // behind somebody
        world("car", true, 60000, 0);
        W->nitrous = W->usedUp = true, W->top = 95, W->gasNow = 1, W->pull = .5f, startAt(4), step(10), W->boosts = 0, step(20);
        CHECK(W->boosts > g_fps && W->boosts < 5 * g_fps);  // frames: for 1 to 5 of the 20 s. Used up, it is only tried now and then
    });
    run("an engine that is dead after a hit is started again", [] {
        for (const int speed : {4, 2}) {
            world("car", true, 60000, 0);
            W->gasNow = 1, startAt(speed), step(5);
            W->deadEngine = true;
            CHECK(step(3, [] { return !W->deadEngine; }) && has("the engine is started again"));
            step(5), steer();
            CHECK(many(logText().substr(g_mark), "started again") == 1);
        }
    });
    run("an engine that the game says is off is started right away, and the driver goes on as he is", [] {
        for (const int speed : {4, 2}) {
            world("car", true, 60000, 0);
            startAt(speed), step(5);
            const int tasks = W->tasks;
            W->engineOff = true;
            CHECK(step(.35, [] { return !W->engineOff; }) && has("the engine is off at"));
            step(2);
            CHECK(W->tasks == tasks);
            W->saysOff = true, W->starts = 0, step(20);  // a game that always says so isn't believed for long
            CHECK(W->starts == 5 && W->tasks == tasks && W->v > 10);
            steer();
        }
    });
    run("Speed 4: when his own way leads somewhere else, or he stands still on it, he follows the GPS line from then on", [] {
        ownWay(true);
        for (const bool strays : {true, false}) {
            world("car", true, 60000, 0);
            startAt(4), step(4, [] { return W->byRoad; }), step(strays ? 20 : 1);
            CHECK(W->byRoad);
            (strays ? W->strays : W->blocked) = true;
            CHECK(log(6, strays ? "led somewhere else" : "he doesn't get on"));
            CHECK(W->gpsTask);
            W->blocked = false, step(20);
            CHECK(W->gpsTask && W->v > 59);
            steer();
        }
        ownWay(true);
    });
    run("Speed 4's driver is set up for a race, and back again after it", [] {
        const auto set = [] { return W->racing && W->smooth && W->raceMod == 1; };
        const auto usual = [] { return !W->racing && !W->smooth && W->raceMod == 0; };
        world("car", true, 60000, 0);
        startAt(3);
        CHECK(usual());
        r2(), step(1);
        CHECK(set());
        l2(), step(.5);
        CHECK(usual());
        r2(), step(1), steer();
        CHECK(!W->task && usual());
        startAt(4), step(1);
        CHECK(set());
        reload(), step(.1);
        CHECK(!W->task && usual());
        g_mark = 0, setting("racer_setup", "0"), restart(), world("car", true, 60000, 0);
        startAt(4), step(3);
        CHECK(usual() && W->bold == 1 && asks(kFlatOut));
        setting("racer_setup", nullptr), steer(), restart();
    });
    run("Speed 4 is asked for less in good time for a corner, and for everything behind it", [] {
        world("car", true, 3000, 6000);
        W->corner = 3000, startAt(4), step(12);
        CHECK(asks(kFlatOut));
        CHECK(step(60, [] { return W->x > 2996; }));
        printf("     at %.0f km/h into a right angle\n", W->v * 3.6);
        CHECK(W->v > 7 && W->v < 17);
        CHECK(step(25, [] { return W->y > 60 && asks(kFlatOut); }));
    });
    // A road with four sharp corners, to the left and to the right, and a car that turns as a car does.
    static const auto zigzag = [] {
        world("car", true, 1200, 800);
        W->turner = true, W->nway = 6, W->onWay = 1;
        const World::Way corners[] = {{-1, 0}, {400, 0}, {400, 400}, {800, 400}, {800, 800}, {1200, 800}};
        std::copy(corners, corners + 6, W->way);
    };
    static const auto slides = [] { return step(60, [] { return W->loose; }); };
    run("Speed 4 drifts around sharp bends: the tail comes out, and the tires have their grip back", [] {
        zigzag(), startAt(4);
        double most = 0, least = 0, longest = 0, since = 0;
        CHECK(step(120, [&] {
            most = std::fmax(most, W->slide), least = std::fmin(least, W->slide);
            if (!W->loose) since = T;
            longest = std::fmax(longest, T - since);
            return W->x > 1000;
        }));
        printf("     %d slides, the tail up to %.0f and %.0f degrees out, the tires loose for %.1f s at most\n", W->slides, most * 57.3, least * 57.3, longest);
        CHECK(W->slides == 4 && !W->loose && most > .2 && most < .45 && least < -.2 && least > -.45 && longest < .7 && many(logText().substr(g_mark), "drift at") == 4);
    });
    run("no drift at Speed 3, with a wall or a car beside the bend, on three wheels, or without them in the .ini", [] {
        const auto none = [] { return step(60, [] { return W->slides > 0 || W->y > 100; }) && W->slides == 0; };  // around the first corner
        zigzag(), startAt(3);
        CHECK(none());
        steer(), zigzag(), W->wall = 4.5f, startAt(4);
        CHECK(none());
        steer(), zigzag(), W->ncars = 1, W->cars[0] = {403.7f, 25, 0, 0}, startAt(4);
        CHECK(none());
        steer(), zigzag(), W->hops = true, startAt(4);
        CHECK(none());
        steer(), g_mark = 0, setting("drift_degrees", "0"), restart(), zigzag(), startAt(4);
        CHECK(none());
        setting("drift_degrees", nullptr), steer(), restart();
    });
    run("the tires have their grip back at once when a drift is broken off", [] {
        zigzag(), startAt(4);
        CHECK(slides());
        steer();
        CHECK(!W->loose && !W->task);
        zigzag(), startAt(4);
        CHECK(slides());
        l2();
        CHECK(!W->loose && W->task);
        steer(), zigzag(), startAt(4);
        CHECK(slides());
        press(SKIP), step(1.1);
        CHECK(!W->loose);
        CHECK(log(30, "You've arrived"));
        zigzag(), startAt(4);
        CHECK(slides());
        W->seat = false, step(.2);
        CHECK(!W->loose);
        W->seat = true, step(1), zigzag(), startAt(4);
        CHECK(slides());
        reload(), step(.1), g_mark = 0;
        CHECK(!W->loose && !W->task);
    });
    run("after a drift that ends in a hit there are no more on that trip", [] {
        zigzag(), startAt(4);
        CHECK(slides());
        W->v = 2;
        CHECK(log(5, "no more of it on this trip") && has("hit something"));
        CHECK(step(100, [] { return W->x > 1000; }) && W->slides == 1);
    });
    run("Speed 4 arrives: a last stretch, and the game's own way to stop", [] {
        world("car", true, 4000, 0);
        startAt(4);
        CHECK(step(90, [] { return W->x > 3000; }) && asks(kFlatOut));
        CHECK(log(60, "You've arrived"));
        CHECK(at(4000, 0) < 25 && W->v < 1 && !W->task && W->actions[27] == 1);
    });
    run("Speed 4 goes no faster than 130 km/h where the way ahead can't be seen", [] {
        world("car", true, 60000, 0);
        W->noRoute = true, startAt(4), step(8);
        CHECK(asks(36) && has("GPS line can't be read"));
        W->noRoute = false, step(3);
        CHECK(asks(kFlatOut));
    });
    run("Speed 4 loses the GPS line and gets back on it by itself", [] {
        world("car", true, 3000, 0);
        startAt(4), step(3);
        W->noRoute = true, W->gps = false;
        CHECK(log(200, "isn't getting closer"));
        W->noRoute = false, W->gps = true, W->x = 1000, W->y = 0;
        CHECK(log(8, "back on the GPS route"));
        step(3);
        CHECK(W->byRoad);
    });
    run("Speed 4 finds the route in another slot", [] {
        world("car", true, 60000, 0);
        W->slot = 2, startAt(4), step(3);
        CHECK(asks(kFlatOut));
    });

    // ---- With others on the road
    run("Speed 4 isn't told to slow down for a car it can pass", [] {
        world("car", true, 60000, 0);
        W->passer = true, W->ncars = 3, W->cars[0] = {1200, 0, 15, 0}, W->cars[1] = {1700, 0, 12, 0}, W->cars[2] = {1690, 3.6f, 12, 0};
        startAt(4), step(12), W->styles = W->style;
        float least = 999, boldest = 0, meekest = 1;
        step(60, [&] {
            least = std::fmin(least, W->tv), boldest = std::fmax(boldest, W->bold), meekest = std::fmin(meekest, W->bold);
            return W->x > W->cars[1].x + 100;
        });
        printf("     asked for at least %.0f km/h, boldness %.1f to %.1f\n", least * 3.6, meekest, boldest);
        CHECK(!g_touched && W->x > W->cars[1].x + 100 && least > 50 && meekest == 1 && boldest == 1);
        CHECK(!(W->styles & (kRoadside | 1 | 2 | 0x80)));
    });
    run("Speed 4 is told to brake at the last moment for a row that stands across the road", [] {
        world("car", true, 60000, 0);
        W->ncars = 5;
        for (int i = 0; i < 5; i++) W->cars[i] = {2000, -7.2f + 3.6f * float(i), 0, 0};
        startAt(4);
        CHECK(step(60, [] { return W->x > 1600; }) && asks(kFlatOut));
        CHECK(step(20, [] { return W->v < 1; }));
        printf("     down to %.0f km/h at %.0f m from them\n", W->v * 3.6, 2000 - W->x);
        CHECK(W->x > 1960 && W->x < 1995.2);
    });
    // Two cars level with him, and one ahead in his lane, all at 36 km/h: nothing but the roadside is left.
    static const auto shutIn = [] {
        world("car", true, 60000, 0);
        W->passer = true, W->ncars = 3, W->cars[0] = {700, 0, 10, 0}, W->cars[1] = {688, 3.6f, 10, 0}, W->cars[2] = {688, -3.6f, 10, 0};
    };
    static const auto past = [] { return W->x > W->cars[0].x + 20; };
    run("Speed 4 gets past on the roadside when there is no other way and it is free", [] {
        shutIn(), startAt(4);
        CHECK(step(90, past));
        CHECK((W->styles & kRoadside) && has("the roadside is free as well"));
        step(5);
        CHECK(!(W->style & kRoadside) && W->v > 30);
    });
    run("Speed 4 stays on the road where a wall stands beside it", [] {
        shutIn(), W->wall = 5.5f, startAt(4);
        CHECK(!step(40, past));
        CHECK(!(W->styles & kRoadside) && has("things stand beside the road") && W->task && W->v > 8);
    });
    run("Speed 4 stays on the road where it is steep beside it", [] {
        shutIn(), W->drop = 6, startAt(4);
        CHECK(!step(40, past));
        CHECK(!(W->styles & kRoadside) && has("a drop or water beside the road"));
    });
    run("Speed 4 on a hill: the roadside that climbs with the road is no wall", [] {
        shutIn(), W->slope = .12f, startAt(4);
        CHECK(step(90, past) && (W->styles & kRoadside));
    });
    run("Speed 4 sees a jam from far away, in the game's own list of all vehicles", [] {
        restart(), world("car", true, 60000, 0);
        W->sight = 60, W->top = 90, W->ncars = 12;
        for (int i = 0; i < 12; i++) W->cars[i] = {4000, -7.2f + 1.3f * float(i), 0, 0};
        startAt(4);
        CHECK(step(90, [] { return W->v < 1; }));
        printf("     stands %.0f m from it\n", W->cars[0].x - W->x - 4.8);
        CHECK(W->x < 3994 && has("vehicles far ahead: the game's own list has"));
    });
    run("Speed 4 still sees those near him when that list is something else", [] {
        restart(), world("car", true, 60000, 0);
        W->otherList = true, W->sight = 60, W->top = 38, W->ncars = 12;
        for (int i = 0; i < 12; i++) W->cars[i] = {2000, -7.2f + 1.3f * float(i), 0, 0};
        startAt(4);
        CHECK(step(90, [] { return W->v < 1; }));
        printf("     stands %.0f m from it\n", W->cars[0].x - W->x - 4.8);
        CHECK(W->x < 1995 && has("vehicles far ahead can't be seen"));
        restart();
    });
    run("Speed 4 comes up behind a queue it can't get past gently, stays off its bumper, and drives on with it", [] {
        world("car", true, 60000, 0);
        W->wall = 3, W->ncars = 3;
        for (int i = 0; i < 3; i++) W->cars[i] = {2000 + 8.f * float(i), 0, 0, 0};
        startAt(4);
        CHECK(step(60, [] { return W->x > 1500; }));
        double last = W->v, brakes = 0, most = 0;
        CHECK(step(20, [&] { brakes += .3 * ((last - W->v) / .1 - brakes), last = W->v, most = std::fmax(most, W->v > 5 ? brakes : 0); return W->v < .3; }));
        printf("     at most %.0f m/s2, and %.0f m behind it\n", most, 2000 - W->x - 4.8);
        CHECK(most < 10 && 2000 - W->x - 4.8 > 6 && 2000 - W->x - 4.8 < 11);
        for (int i = 0; i < 3; i++) W->cars[i].vx = 15;
        step(10);
        CHECK(std::fabs(W->v - 15) < 1 && !g_touched && W->task);
    });
    run("Speed 4 doesn't wait behind somebody who stands when there is a way past", [] {
        world("car", true, 60000, 0);
        W->passer = true, W->ncars = 1, W->cars[0] = {12, 0, 0, 0};
        startAt(4);
        CHECK(step(5, [] { return W->x > 20; }) && !g_touched);
        CHECK(step(10, [] { return W->v > 20; }) && (W->style & kWild) == kWild);
    });
    run("Speed 4 comes up behind one who stands, with rails on both sides of the road, and is past him in a few seconds", [] {
        world("car", true, 60000, 0);
        W->passer = true, W->wall = 5.5f, W->ncars = 2, W->cars[0] = {1500, 0, 0, 0}, W->cars[1] = {1480, -3.6f, 6, 0};
        startAt(4);
        CHECK(step(60, [] { return W->x > 1400; }));
        CHECK(step(9, [] { return W->x > 1510; }) && !g_touched && !(W->styles & kRoadside));
    });
    run("Speed 4 goes into the lanes of oncoming traffic only when nobody comes there", [] {
        world("car", true, 60000, 0);
        W->passer = W->twoWay = true, W->wall = 5.5f, W->ncars = 5;
        W->cars[0] = {900, 0, 15, 0}, W->cars[1] = {900, -3.6f, 15, 0};
        for (int i = 2; i < 5; i++) W->cars[i] = {1800 + 100.f * float(i), 3.6f, -25, 0};
        startAt(4), W->styles = 0;
        CHECK(step(60, [] { return W->cars[4].x < W->x; }));
        CHECK(!(W->styles & kOncoming) && W->x < W->cars[0].x - 8);
        CHECK(step(60, [] { return W->x > W->cars[0].x + 20; }));
        CHECK((W->styles & kOncoming) && !g_touched);
        step(5);
        CHECK(!(W->style & kOncoming) && W->v > 40);
    });
    run("an oncoming car in its own lane is no reason to slow down", [] {
        world("car", true, 60000, 0);
        W->ncars = 1, W->cars[0] = {2500, 3.6f, -25, 0}, startAt(4), step(12);
        float least = 999;
        step(40, [&] { return least = std::fmin(least, W->tv), W->x > 2600; });
        CHECK(least > 59);
    });

    // ---- Getting nowhere
    run("a driver who doesn't get going at the start gets his task again two seconds later", [] {
        world("car", true, 60000, 0);
        W->blocked = true, startAt(2), step(1);
        const int tasks = W->tasks;
        CHECK(step(1.2, [=] { return W->tasks == tasks + 1; }) && has("the task once more"));
        W->blocked = false, step(5);
        CHECK(W->v > 10 && !has("backing up"));
    });
    static const auto back = [] { return W->actions[28] + W->actions[3] + W->actions[22]; };
    run("stuck: about ten seconds of trying, then a prompt to take over", [] {
        for (const int speed : {4, 2}) {
            world("car", true, 60000, 0);
            W->limit = 15, startAt(speed), step(6);
            W->blocked = true;
            const double from = T;
            CHECK(step(20, [] { return !W->task && !W->action; }));
            step(.3);
            printf("     Speed %d: %d tries to back up, over to the player after %.1f s\n", speed, back(), T - from);
            CHECK(T - from > 9.5 && T - from < 14 && back() == 2 && has("the task once more"));
            CHECK(W->takeOver.handle && !W->start.handle && !W->speeds.handle && has("Take over: auto-drive can't get out of here"));
            CHECK(!W->racing && !W->nativeBlocked);
            W->blocked = false, W->x += 10, step(.5);  // the player drives
            CHECK(!W->takeOver.handle && says("Hold: Enable Auto Drive"));
        }
    });
    run("stuck: the prompt to take over goes by itself after a while", [] {
        world("car", true, 60000, 0);
        W->roof = W->blocked = true, startAt(4);
        CHECK(step(5, [] { return W->takeOver.handle != 0; }));
        CHECK(has("lies on its roof"));
        step(11);
        CHECK(!W->takeOver.handle);
    });
    run("stuck: in the water or broken down, the player is told right away", [] {
        world("car", true, 60000, 0);
        startAt(4), step(5), W->wreck = W->blocked = true;
        CHECK(step(4, [] { return W->takeOver.handle != 0; }));
        world("car", true, 60000, 0);
        step(1), startAt(2), step(3), W->y = -1500, W->blocked = true;
        CHECK(step(4, [] { return !W->task; }));
        CHECK(has("in the water"));
    });
    run("stuck: against something at Speed 4, it backs up, goes around it and drives on", [] {
        world("car", true, 60000, 0);
        W->wedge = 500, startAt(4);
        CHECK(step(60, [] { return W->x > 498 && W->v == 0; }));
        const double from = T;
        CHECK(step(12, [] { return W->x > 510; }));
        printf("     past it after %.1f s and %d times backwards\n", T - from, back());
        CHECK(step(15, [] { return W->v > 40; }));
        CHECK(W->byRoad && !W->takeOver.handle && has("backed up") && has("around what is in the way"));
    });
    run("stuck: none of the game's moves backs it up, and it still gets around", [] {
        restart(), world("car", true, 60000, 0);
        W->wedge = 500, W->reverseBroken = true, startAt(4);
        CHECK(step(60, [] { return W->x > 510; }));
        CHECK(W->actions[28] == 1 && W->actions[3] == 1 && !W->takeOver.handle);
    });
    run("stuck: nobody backs into a car that is close behind", [] {
        world("car", true, 60000, 0);
        W->ncars = 1, W->cars[0] = {493, 0, 0, 0}, W->wedge = 500;
        W->x = 498, startAt(4), step(12);
        CHECK(!back() && W->task && W->x > 510 && has("around what is in the way"));
    });
    run("stuck: Speed 4 waits a little longer behind others who stand", [] {
        world("car", true, 60000, 0);
        W->ncars = 2, W->cars[0] = {500, 0, 0, 0}, W->cars[1] = {486, 0, 0, 0}, W->wedge = 494;
        W->x = 493, startAt(4), step(18);
        CHECK(W->task);
        W->cars[0].vx = 20, W->wedge = 0, step(8);
        CHECK(W->task && W->x > 550);
    });
}

// ---- Trips ---------------------------------------------------------------------------------------------------------

static const char* K;
static void drives() {
    world(K, true, 1500, 0);
    press(DRIVE);
    CHECK(log(300, "You've arrived"));
    CHECK(at(1500, 0) < 40 && W->v <= 1 && !W->task && has("on the GPS route"));
}
static void skips() {
    const bool boat = !strcmp(K, "boat");
    const float x = boat ? 0 : 8000, y = boat ? -900 : 0;
    world(K, true, x, y);
    if (boat) W->y = -5000, W->waterFar = false;
    press(SKIP);
    CHECK(step(20, [] { return has("You've arrived") || has("You're there"); }));
    CHECK(clean() && at(x, y) < 400 && W->clock > 0);
    printf("     clock +%d s, at %.0f, %.0f, %.0f\n", W->clock, W->x, W->y, W->z);
}

static void trips() {
    for (const char* k : {"car", "bike", "quad", "cycle"}) K = k, run((std::string(k) + " drives and arrives").c_str(), drives);
    run("car: lost GPS falls back to the road", [] {
        world("car", true, 3000, 0);
        W->gps = false, press(DRIVE);
        CHECK(log(900, "You've arrived"));
        CHECK(has("isn't getting closer"));
    });
    run("boat to an inland waypoint goes to the nearest water", [] {
        world("boat", true, 0, -900);
        W->y = -3000, press(DRIVE);
        CHECK(log(400, "You've arrived"));
        CHECK(W->y < -1000);
    });
    run("boat: water unknown at first", [] {
        world("boat", true, 0, -900);
        W->y = -5000, W->waterFar = false, press(DRIVE);
        CHECK(log(600, "You've arrived"));
        CHECK(W->y < -1000);
    });
    run("jetski counts as a boat", [] {
        world("jetski", true, 0, -1200);
        W->y = -3000, press(DRIVE), step(1);
        CHECK(has("boat task"));
    });
    run("a boat that gets nowhere: the player is told to take over, later than in a car", [] {
        world("boat", true, 0, -60000);
        W->y = -3000, press(DRIVE), step(5), W->blocked = true, step(60);
        CHECK(W->task);
        CHECK(step(90, [] { return W->takeOver.handle != 0; }));
        CHECK(!W->task && !W->actions[28] && !W->actions[3] && !W->actions[22]);
    });
    run("heli flies and lands", [] {
        world("heli", true, 2000, 0);
        W->z = 80, press(DRIVE);
        CHECK(log(300, "You've arrived"));
        CHECK(has("Landing"));
    });
    run("a helicopter is flown, not driven", [] {
        world("heli", true, 6000, 0);
        W->z = 80, W->noPad = true, W->pad.buttons = B, step(1);
        CHECK(has("heli task"));
    });
    run("plane hands back", [] {
        world("plane", true, 6000, 0);
        press(DRIVE);
        CHECK(log(300, "take the controls"));
        CHECK(!W->task);
    });
    run("plane on the ground refused", [] {
        world("plane", true, 6000, 0);
        W->z = 11, press(DRIVE), step(1);
        CHECK(has("Take off first") && !W->task);
    });
    run("train refused", [] {
        world("train", true, 6000, 0);
        press(DRIVE), step(1);
        CHECK(has("trains") && !W->task);
    });
    run("a pin in a parking lot: by road, then off it, and stops on the pin", [] {
        world("car", true, 2000, 0);
        W->gap = 40, press(DRIVE);
        CHECK(log(400, "off the road, around"));
        CHECK(W->x > 1920 && W->x < 1965);
        CHECK(log(60, "You've arrived"));
        printf("     %.1f m from the pin\n", at(2000, 0));
        CHECK(at(2000, 0) < 7 && !W->task);
    });
    run("a pin in a field 400 m from any road, at Speed 4", [] {
        world("car", true, 3000, 0);
        W->gap = 400, startAt(4);
        CHECK(log(400, "off the road, around"));
        CHECK(W->x < 2610 && !(W->style & (2 | 16)));  // people don't count
        step(5);
        CHECK(W->tv < 13);
        CHECK(log(120, "You've arrived"));
        CHECK(at(3000, 0) < 7);
    });
    run("a pin off the road, a short way from here: straight over", [] {
        world("car", true, 60, 0);
        W->gap = 30, press(DRIVE), step(1);
        CHECK(W->leg == 1 && (W->style & (2 | 16)) == (2 | 16));
        CHECK(log(60, "You've arrived"));
        CHECK(at(60, 0) < 7);
    });
    run("the way around fails: straight there", [] {
        world("car", true, 1000, 0);
        W->gap = 60, W->noMesh = true, press(DRIVE);
        CHECK(log(400, "off the road, straight"));
        CHECK(log(60, "You've arrived"));
        CHECK(at(1000, 0) < 7);
    });
    run("the way around fails and a building is in the way: ends there, kindly", [] {
        world("car", true, 1000, 0);
        W->gap = 60, W->noMesh = true, W->roofX = 980, W->roofR = 10, press(DRIVE);
        CHECK(log(400, "as close as"));
        CHECK(W->x < 975 && !W->task && !has("straight"));
    });
    run("the game takes the waypoint away near the end: carries on to the pin", [] {
        world("car", true, 1000, 0);
        W->gap = 50, press(DRIVE);
        CHECK(step(300, [] { return W->x > 930; }));
        W->hasWp = false;
        CHECK(log(60, "You've arrived"));
        CHECK(at(1000, 0) < 7);
    });
    run("a pin in a pond: by road only", [] {
        world("car", true, 1000, 0);
        W->gap = 60, W->pond = true, press(DRIVE);
        CHECK(log(300, "You've arrived"));
        CHECK(W->x < 960 && !has("off the road"));
    });
    // The road passes 12 m from the pin (on a bridge, say) with 2.4 km still to go.
    static const auto overPin = [] {
        world("car", true, 500, 12);
        for (const World::Way& p : {World::Way{-1, 0}, {1200, 0}, {1200, 500}, {500, 500}, {500, 14}}) W->way[W->nway++] = p;
        W->onWay = 1;
    };
    static const auto followed = [] { return W->onWay == 4 && at(500, 14) < 40 && !has("isn't getting closer") && !has("off the road"); };
    run("Speed 2: a road that passes over the pin first is followed to its end", [] {
        overPin(), press(DRIVE);
        CHECK(log(300, "You've arrived"));
        CHECK(followed());
    });
    run("Speed 4: a road that passes over the pin first is followed to its end", [] {
        overPin(), startAt(4);
        CHECK(log(300, "You've arrived"));
        CHECK(followed());
    });
    run("no waypoint / passenger", [] {
        world("car", false);
        press(DRIVE), step(1);
        CHECK(has("Set a waypoint"));
        W->seat = false, press(DRIVE), step(1);
        CHECK(has("driver's seat"));
    });
    run("moved and removed waypoint", [] {
        world("car", true, 6000, 0);
        press(DRIVE), step(5), W->wx = 0, W->wy = 5000, step(1);
        CHECK(has("New waypoint"));
        W->hasWp = false, step(1);
        CHECK(has("was removed") && !W->task);
    });
    run("left the vehicle", [] {
        world("car", true, 6000, 0);
        press(DRIVE), step(5), W->seat = false, step(1);
        CHECK(!W->task);
    });

    // ---- Skipping
    for (const char* k : {"car", "boat", "heli", "plane"}) K = k, run((std::string("skip: ") + k).c_str(), skips);
    run("skip: right onto a pin in a field, no road for 2 km", [] {
        world("car", true, 8000, 0);
        W->gap = 2000, press(SKIP);
        CHECK(log(20, "You've arrived"));
        CHECK(at(8000, 0) < 1 && clean());
    });
    run("skip: no road anywhere is fine", [] {
        world("car", true, 8000, 0);
        W->roads = false, press(SKIP);
        CHECK(log(20, "You've arrived"));
        CHECK(at(8000, 0) < 1 && clean());
    });
    run("skip: a pin on a building goes beside it, on the ground", [] {
        world("car", true, 8000, 0);
        W->gap = 60, W->roofX = 8000, W->roofR = 15, press(SKIP);
        CHECK(log(20, "You've arrived"));
        printf("     %.0f m away, at height %.1f\n", at(8000, 0), W->z);
        CHECK(at(8000, 0) > 17 && at(8000, 0) < 32 && W->z < 12);
    });
    run("skip: not onto a parked car", [] {
        world("car", true, 8000, 0);
        W->gap = 60, W->carX = 8000, W->carY = 0, press(SKIP);
        CHECK(log(20, "You've arrived"));
        CHECK(at(8000, 0) >= 3.9 && at(8000, 0) < 9);
    });
    run("skip: a pin in a pond goes to its edge", [] {
        world("car", true, 8000, 0);
        W->gap = 60, W->pond = true, press(SKIP);
        CHECK(log(20, "You've arrived"));
        CHECK(at(8000, 0) > 20 && at(8000, 0) < 35);
    });
    run("skip while driving stops the trip", [] {
        world("car", true, 8000, 0);
        press(DRIVE), step(5), press(SKIP);
        CHECK(log(20, "You've arrived"));
        CHECK(clean() && !W->task);
    });
    run("skip: nowhere to stand, stays put", [] {
        world("car", true, 8000, 0);
        W->roads = false, W->wy = -5000, press(SKIP);
        CHECK(log(30, "still where you were"));
        CHECK(clean() && W->x == 0 && W->clock == 0);
    });
    run("skip: boat, no water, stays put", [] {
        world("boat", true, 0, 5000);
        W->y = -2000, press(SKIP);
        CHECK(log(30, "No water"));
        CHECK(clean() && W->y == -2000);
    });
    run("skip refused on a mission", [] {
        world("car", true, 8000, 0);
        W->mission = true, press(SKIP), step(1);
        CHECK(has("mission") && W->x == 0);
    });
    run("Triangle skips the trip while it drives, and doesn't open the door", [] {
        world("car", true, 9000, 0);
        step(1);
        CHECK(!W->skip.handle && !W->exitOff);
        W->pad.buttons = Y, step(.5);
        CHECK(!has("skip:"));
        press(DRIVE), step(2);
        CHECK(W->task && W->skip.handle && W->exitOff && !has("skip:"));
        W->pad.buttons = 0, step(.2), W->pad.buttons = Y, step(.1);
        CHECK(has("skip:") && W->exitOff);
        step(1);
        CHECK(W->exitOff && !W->skip.handle);
        CHECK(log(20, "You've arrived"));
        step(.5);
        CHECK(W->exitOff);
        W->pad.buttons = 0, step(.5);
        CHECK(!W->exitOff && clean() && !W->nativeBlocked && at(9000, 0) < 100);
    });
    run("Triangle is the game's again after the drive, on a mission and without one", [] {
        world("car", true, 9000, 0);
        press(DRIVE), step(2);
        CHECK(W->exitOff);
        press(DRIVE), step(1.5);
        CHECK(!W->task && !W->exitOff && !W->skip.handle);
        W->mission = true, press(DRIVE), step(2);
        CHECK(W->task && !W->exitOff && !W->skip.handle);
        W->pad.buttons = Y, step(.2);
        CHECK(!has("skip:"));
    });
    run("Triangle skips from the game's own drive in the cinematic camera", [] {
        world("car", true, 9000, 0);
        W->cine = W->native = true, W->nativeV = 15, step(1);
        CHECK(W->skip.handle && W->exitOff);
        W->pad.buttons = Y, step(.2), W->pad.buttons = 0;
        CHECK(has("skip:") && !W->native);
        CHECK(log(20, "You've arrived"));
        CHECK(clean());
    });
    run("F does the same on a keyboard", [] {
        world("car", true, 9000, 0);
        press(DRIVE), step(2), key('F', true), step(.1), key('F', false);
        CHECK(has("skip:"));
        step(10);
    });

    // ---- Recording
    static const auto byHand = [](double seconds, float v) {
        for (int i = 0; i < int(seconds * g_fps); i++) W->v = v, W->x += float(v / g_fps), step(1 / g_fps);
    };
    run("your own driving to a pin is recorded, and left alone", [] {
        world("car", false);
        step(.5), world("car", true, 60000, 0);
        const size_t from = recorded().size();
        W->tasks = 0, W->ncars = 1, W->cars[0] = {80, 3, 10, 0}, W->pad.rightTrigger = 200, byHand(20, 30);
        W->pad.rightTrigger = 0, W->hasWp = false, step(1);
        const std::string drive = recorded().substr(from);
        CHECK(many(drive, "#drive") == 1 && many(drive, ",you,") == 1 && many(drive, "#end") == 1);
        const int rows = many(drive, ",you0,");
        printf("     %d looks in 20 s\n%s\n", rows, drive.substr(drive.find("\n1.0") + 1, 160).c_str());
        CHECK(rows > 180 && rows < 215 && many(drive, ",108.0,") > 150 && many(drive, "/3.0/36") > 20);
        CHECK(!W->task && !W->tasks && !W->bolds && has("recording: drive"));
    });
    run("Speed 4 is recorded too, in a drive of its own", [] {
        world("car", true, 60000, 0);
        const size_t from = recorded().size();
        byHand(3, 20), startAt(4), step(10), W->hasWp = false, step(2);
        const std::string drive = recorded().substr(from);
        CHECK(many(drive, "#drive") == 2 && many(drive, ",auto,") == 1 && many(drive, "speed4,") > 80 && many(drive, "you0,") > 20);
    });
    run("nothing is recorded without a pin, on foot, in a boat, or standing still", [] {
        const size_t from = recorded().size();
        world("car", false), byHand(5, 20);
        world("boat", true, 60000, 0), byHand(5, 20);
        world("car", true, 60000, 0), W->seat = false, byHand(5, 20), W->seat = true, byHand(5, 0);
        CHECK(recorded().size() == from);
    });
    run("recordings are kept over a restart, and can be switched off", [] {
        const size_t from = recorded().size();
        CHECK(from > 1000);
        restart();
        CHECK(recorded().size() >= from);
        setting("record_drives", "0"), restart();
        const size_t now = recorded().size();
        world("car", true, 60000, 0), byHand(5, 20);
        CHECK(recorded().size() == now);
        setting("record_drives", nullptr), restart();
    });

    // ---- What a reload finds, and what may be missing
    run("reload in the middle of a skip puts everything back", [] {
        world("car", true, 8000, 0);
        press(SKIP);
        CHECK(step(5, [] { return W->fade && W->frozen; }));
        reload(), step(.1), g_mark = 0;
        CHECK(clean() && !W->nativeBlocked && W->errors == 0);
    });
    run("reload in the middle of a trip stops it", [] {
        world("car", true, 8000, 0);
        press(DRIVE), step(3);
        CHECK(W->task);
        reload(), step(.1), g_mark = 0;
        CHECK(!W->task && !W->nativeBlocked && !W->speeds.handle);
    });
    run("skip works without the fade native", [] {
        reload(), world("car", true, 8000, 0);
        W->missing = 0xF9D89F596FC8A650ull, step(.1), g_mark = 0, press(SKIP);
        CHECK(log(20, "You've arrived"));
        CHECK(clean());
    });
    run("no drive native: says so, holds nothing", [] {
        reload(), world("car", true, 8000, 0);
        W->missing = 0x62CC82FFB7FEBD6Aull, step(.1), g_mark = 0, press(DRIVE), step(1.2);
        CHECK(has("couldn't start") && !W->nativeBlocked);
    });
    run("no native for the game's own moves: it stops and gets on without them", [] {
        reload(), world("car", true, 1500, 0);
        W->missing = 0x4CC61ED63BD62311ull, step(.1), g_mark = 0, startAt(2);
        CHECK(log(200, "You've arrived"));
        CHECK(!W->task);
        W->missing = 0, reload();
    });
    run("cost", [] {
        reload(), world("car", true, 60000, 0);
        W->ncars = 24;
        for (int i = 0; i < 24; i++) W->cars[i] = {100 + 40.f * float(i), i % 2 ? 3.6f : -3.6f, 30, 0};
        step(1), W->calls = 0, step(10);
        const int idle = W->calls;
        startAt(4), step(1), W->calls = 0;
        const DWORD from = GetTickCount();
        step(60);
        printf("     natives per second: idle %.0f, at Speed 4 in traffic %.0f; %.1f us per frame with the simulation\n", idle / 10., W->calls / 60.,
               (GetTickCount() - from) / 3.6);
    });
}

// ---- Other ways to be loaded ---------------------------------------------------------------------------------------

static bool waitLog(const char* words) {
    g_mark = 0;
    for (int i = 0; i < 400; i++, Sleep(10))
        if (has(words)) return true;
    return false;
}

static void WINAPI fastSleep(DWORD) { Sleep(1); }

int main(int argc, char** argv) {
    const std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "none" || mode == "late") {  // a layer that loads the .asi without ViceHook, or before it
        load(), patch(g_asi, "Sleep", (void*)fastSleep);
        if (mode == "none") {
            const bool ok = waitLog("ViceHook.dll is missing");
            printf("%s no ViceHook: loads and says so\n", ok ? "PASS" : "FAIL"), fflush(stdout);
            TerminateProcess(GetCurrentProcess(), !ok);
        }
        Sleep(50);
    }
    connect(LoadLibraryA("ViceHook.dll"));
    if (mode == "late") {
        const bool found = waitLog("appeared");
        world("car", true, 1500, 0), g_mark = 0;
        for (int i = 0; i < 100 && !has("ready"); i++) Sleep(20), step(.02);
        step(.3);
        const bool on = has("ready") && says("Hold: Enable Auto Drive");
        printf("%s ViceHook arrives after the .asi: runs\n", found && on ? "PASS" : "FAIL");
        if (!on) puts(logText().c_str());
        return !(found && on);
    }
    if (mode == "hid") {
        hid::cases();
    } else {
        world("car", false), load(), step(.1);
        if (mode == "old")
            run("old ViceHook: messages fall back, drive works", [] {
                world("car", true, 1500, 0);
                press(DRIVE);
                CHECK(log(300, "You've arrived"));
                CHECK(W->notices > 0);
            });
        if (mode.empty() || mode == "controls") controls();
        if (mode.empty() || mode == "calm") calm();
        if (mode.empty() || mode == "fastest") fastest();
        if (mode.empty() || mode == "trips") trips();
    }
    printf("%s, %.0f frames a second: %d passed, %d failed\n", mode.empty() ? "cases" : mode.c_str(), g_fps, g_pass, g_fail);
    return g_fail;
}
