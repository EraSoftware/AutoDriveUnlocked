// AutoDriveUnlocked (game version 1.0.2.1): a ViceHook plugin (.asi) for Larp More Better's bin\plugins folder, on VISE.
//
// The game's own auto-drive, from any camera, in land vehicles, boats, helicopters and planes, with a fourth speed
// and a trip skip in your own vehicle. The controls are the game's:
//
//   Set a waypoint and the game's prompt appears: Hold: Enable Auto Drive. Hold B / Circle, or your duck key; hold it again to
//   stop. A tap still ducks.
//   R2 / RT, or your accelerate key        next speed: 1, 2, 3, 4, then 1 again
//   L2 / LT, or your brake key             one speed down
//   Triangle / Y, or F, while it drives    skip the trip; so does holding \ at any time
//   Outside the cinematic camera, steering takes the wheel back.
//
// The game's own driver does all of the driving, at every speed and in every vehicle. The plugin only tells him where to go, how fast, by
// which rules and how boldly. At Speed 4 it also lights the nitrous of a car that has it, and makes its tires grip less for a moment in sharp
// bends, so it drifts. It never touches the wheel, the pedals or the handbrake, and it never moves or turns a vehicle that is being driven.
// (Skipping a trip does put it down at the waypoint.)
//
// In the cinematic camera the game's own auto-drive stays in charge where it works; this plugin only adds Speed 4 above
// its Speed 3 and the skip. The hold is as long as the game's: that time isn't published and its Hold Delay setting may change it, so
// the plugin measures it each time the game's own auto-drive starts, and remembers it in AutoDriveUnlocked.ini. How fast the game drives at
// its Speeds 1 to 3 isn't published either, and it changes with the road. The plugin watches that for as long as the game's own auto-drive
// drives, for each speed limit by itself, and then asks for as much wherever it is used.
//
// At Speeds 1 to 3 cars follow the GPS line, as the game's own auto-drive does: with the cruise task and driving flag 0x4000000. That method, the
// driving-style flags and the lost-route recovery come from Kerosene's Auto Drive (MIT, Copyright (c) 2026 ACDevkit and the Kerosene
// contributors, github.com/ACDevkit/Kerosene: akarakalp #94, D-E-N-U #229, chendaleiQ #181). At Speed 4 the line is only a guide: around a sharp
// turn he follows it, and where the road goes on he finds his own way along that, in whichever lane he likes, to a point of the line far ahead.
//
// ps_pad.h reads PlayStation controllers; pace.h learns Speeds 1 to 3; traffic.h says what others on the road mean for Speed 4, and
// all_vehicles.h where they are; drift.h says when it drifts, and stuck.h when a vehicle gets nowhere; gps_line.h is for the GPS line;
// speed_list.h is for the game's list of speeds. Uses the ViceHook SDK headers main.h and types.h (MIT, github.com/0x000NULL/vicehook).
// ViceHook.dll is looked up while running instead of being imported, so the plugin loads without it too and can say what is missing. It takes
// ViceHook's own DLL or VISE's stand-in for it, whichever the game has. What a car's own controls are called, how the game keeps its prompts and
// its vehicles, and which natives there are, comes from VISE's notes on the game (MIT, github.com/letilav0/vise), and what some of the driving
// flags do from ViceHook's tests in it.

#include <algorithm>
#include <cmath>
#include <deque>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <string>
#include <type_traits>
#include <vector>

#include "all_vehicles.h"
#include "car_inputs.h"
#include "drift.h"
#include "gps_line.h"
#include "main.h"
#include "pace.h"
#include "pilot.h"
#include "ps_pad.h"
#include "side_road.h"
#include "speed_list.h"
#include "stuck.h"
#include "traffic.h"

namespace {

using gps::Vec;

// ---- Settings (AutoDriveUnlocked.ini changes them) -----------------------------------------------------------------

enum Kind { kCar, kBoat, kHeli, kPlane, kNone };  // kCar is any land vehicle, kNone a train

struct Settings {
    int keyDrive = 0;        // a spare key for the hold; none unless the ini names one
    int keySkip = VK_OEM_5;  // backslash
    // Speeds 1 to 3, then the least Speed 4 aims for (it uses the vehicle's top speed when that is higher). A car's or a boat's 1 to 3 are
    // the game's own, once those have been seen; until then a car goes by the road's limit, and by these where there is none.
    double kmh[4][4] = {{45, 65, 90, 160}, {45, 70, 95, 110}, {110, 160, 210, 240}, {220, 300, 380, 450}};
    bool set[4][4] = {};       // the ini names it, so nothing that was seen replaces it
    bool racer = true;         // Speed 4's driver is set up as the game sets up those of its races
    bool ownWay = true;        // and finds his own way along the road; if not, he follows the GPS line like the others
    bool ownDriver = true;     // this plugin drives at Speed 4 by itself; if not, the game's driver does
    bool learn = true;         // it learns how a car handles from whoever drives it
    double drift = 20;         // degrees that the tail comes out in Speed 4's drifts; 0 for none
    bool extendList = true;    // the 4 is added to the game's own list of speeds
    double promptsFor = 15;    // s that the prompts stay on the screen when none of their buttons is used; 0 for always
} g_set;

constexpr WORD kPadDuck = 0x2000;      // B / Circle
constexpr WORD kPadSkip = 0x8000;      // Y / Triangle

constexpr int kDefaultSpeed = 2, kFastest = 4;  // the game starts at Speed 2 of its three

constexpr double kFirstHold = 0.5;  // used until the game's own hold has been measured

// ---- Tuning --------------------------------------------------------------------------------------------------------

// The game's driving flags. GTA V's numbers are off by one from bit 18 up: with those a driver never changes lanes, and stays behind whatever is in
// front. The game's own list only has a hash of each name. These match: StopForCars, StopForPeds, SteerForCars, SteerForPeds, SteerForObjects,
// StopAtLights, GoOffRoadWhenAvoiding, DriveIntoOncomingTraffic, RespectSpeedLimits, GoOncomingWhenAvoiding, UseShortCutLinks and ChangeLanes. For
// bit 3 GTA V's meaning is assumed. Speeds 1 to 3 drive by the rules: they stop for others and at red lights, and keep to their side of the road.
constexpr Hash kStopForCars = 1 << 0, kStopForPeds = 1 << 1, kSteerForCars = 1 << 2, kSteerAroundStopped = 1 << 3;
constexpr Hash kSteerForPeds = 1 << 4, kSteerForObjects = 1 << 5, kStopAtLights = 1 << 7, kOffRoadToAvoid = 1 << 8;
constexpr Hash kIntoOncoming = 1 << 9 | 1 << 15, kRespectLimits = 1 << 14, kShortCuts = 1 << 19, kChangeLanes = 1 << 20;
constexpr Hash kNormalStyle = kStopForCars | kStopForPeds | kSteerAroundStopped | kSteerForObjects | kStopAtLights | kShortCuts | kChangeLanes;
// Speed 4 follows no traffic rule: any lane will do to get past somebody, and people on foot are ignored. The lanes of oncoming traffic are added
// while nobody comes there, and the roadside for as long as he is held up or stuck.
constexpr Hash kFastestStyle = kSteerForCars | kSteerAroundStopped | kSteerForObjects | kChangeLanes;
constexpr Hash kRoadside = kOffRoadToAvoid;
// But told to swerve around cars, he first waits nine seconds behind one that stands, and without that flag he goes round it at once (ViceHook
// tried both in the game, docs/DRIVING.md). So he isn't told to where he is slow and there is a way past.
constexpr Hash kGoesRound = kFastestStyle & ~kSteerForCars;
constexpr Hash kGpsRoute = 0x4000000 | kShortCuts;  // the cruise task follows the player's GPS route, which may go through a lot or an alley

// The game names a control by the lower-case joaat of its name. (The enum dumps list another hash, which the control
// natives don't know: with those, nothing is ever pressed.)
constexpr Hash control(const char* name) {
    uint32_t h = 0;
    for (; *name; name++) {
        h += uint8_t(*name >= 'A' && *name <= 'Z' ? *name + 32 : *name);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    return h + (h << 15);
}
static_assert(control("INPUT_CONTEXT_A") == 0x5181713D && control("INPUT_CONTEXT_B") == 0x3B24C470, "known controls");

// What the player has bound, on any device.
constexpr Hash kInputFaster[] = {control("INPUT_VEH_ACCELERATE"), control("INPUT_VEH_CAR_ACCELERATE"),
                                 control("INPUT_VEH_BOAT_ACCELERATE"), control("INPUT_VEH_FLY_THROTTLE_UP")};
constexpr Hash kInputSlower[] = {control("INPUT_VEH_BRAKE"), control("INPUT_VEH_CAR_BRAKE"), control("INPUT_VEH_BOAT_BRAKE"),
                                 control("INPUT_VEH_FLY_THROTTLE_DOWN")};
// The controller's own buttons, as the game reads them.
constexpr Hash kInputTriangle[] = {control("INPUT_SCRIPT_RUP"), control("INPUT_CONTEXT_Y")};
constexpr Hash kInputExit[] = {control("INPUT_VEH_EXIT"), control("INPUT_ENTER")};
constexpr Hash kInputR2 = control("INPUT_SCRIPT_RT"), kInputL2 = control("INPUT_SCRIPT_LT");
constexpr Hash kInputStickX = control("INPUT_SCRIPT_LEFT_AXIS_X"), kInputStickY = control("INPUT_SCRIPT_LEFT_AXIS_Y");
constexpr Hash kInputPromptCircle = control("INPUT_CONTEXT_B"), kInputPromptTriangle = control("INPUT_CONTEXT_Y");  // drawn in a prompt
constexpr Hash kInputPromptL2 = control("INPUT_CONTEXT_LT"), kInputPromptR2 = control("INPUT_CONTEXT_RT");
// Controls on Circle / B. Which of them the game reports in a vehicle isn't known for sure, so any of the first ones counts
// and the log names those that were down with the button.
struct Named {
    const char* name;
    Hash input;
};
#define CONTROL(NAME) {NAME, control(NAME)}
constexpr Named kCircle[] = {CONTROL("INPUT_VEH_DUCK"), CONTROL("INPUT_DUCK"), CONTROL("INPUT_SCRIPT_RRIGHT"), CONTROL("INPUT_CONTEXT_B"),
                             CONTROL("INPUT_FRONTEND_CANCEL"), CONTROL("INPUT_GAME_MENU_CANCEL"), CONTROL("INPUT_CINEMATIC_CAM_HOLD"),
                             CONTROL("INPUT_CONTEXT_ACTION")};
constexpr int kCircleUsed = 4;
#undef CONTROL
constexpr int kTriggerDown = 76, kTriggerUp = 40;  // of 255
constexpr double kHoldMin = 0.1, kHoldMax = 3;  // a measured hold outside this is not believed
// In the cinematic camera the game gets this long to start its own auto-drive first.
constexpr double kGameFirst = 0.5;
constexpr double kGameFirstUnmeasured = 2;

constexpr int kMissionGoto = 4, kMissionLand = 20;

constexpr double kCheckEvery = 0.25;
constexpr double kArrive[4] = {15, 25, 60, 250};
constexpr double kLastStretchKmh = 40, kLastStretchFastestKmh = 60;
constexpr double kBrake = 4, kBrakeFastest = 8;  // m/s2, to work out where the last stretch begins
constexpr double kEase = 3.5, kEaseFor = 2.5;    // m/s2 and s: Speeds 1 to 3 are not asked to brake harder than that, or it feels like a jolt
constexpr double kRoadEnds = 25, kRoadEndsFor = 0.7;  // m of GPS line left, and seconds, with the pin still further off: the rest is off the road
constexpr double kRetarget = 25;
// The last leg: from the road to a pin in a parking lot, a yard or a field.
constexpr double kOnRoad = 12;              // a pin this close to a road point is on the road
constexpr double kArriveOffRoad = 3;
constexpr double kLegKmh[4] = {15, 22, 30, 45};
constexpr double kLegNear = 80;             // from here the leg can start wherever the car is
constexpr double kLegFar = 250;             // further than this from the end of the road, no leg gets there
constexpr double kLegStuck = 10;            // seconds without getting closer
constexpr double kStillLeg = 3;
constexpr Hash kForPeople = kStopForPeds | kSteerForPeds;  // not at Speed 4
constexpr Hash kLegStyle = kStopForCars | kForPeople | kSteerForCars | kSteerAroundStopped | kSteerForObjects | kOffRoadToAvoid;
constexpr double kNoProgressFor = 45;
constexpr double kProgressStep = 25;
constexpr double kPastEnd = 40;
constexpr double kLandTimeout = 40;
constexpr double kAirborne = 15;
constexpr double kFindWater = 900;  // a boat looks for water by the waypoint again from here
// Speed 4 in a car. Its driver slows down for bends by himself, but he sees them late for a car that is this fast.
constexpr double kRouteEvery = 1;           // seconds between looks at the whole GPS line, and four times as often off it
constexpr double kOnLine = 8;               // m: nearer to it than that the car is on its road
constexpr int kRoutePoints = 450;           // the game's own scripts read no more
constexpr double kNoRouteCap = 36;          // m/s, when the bends ahead can't be seen
constexpr double kFastestEvery = 0.1;       // how often the trip is looked at
constexpr double kBendGrip = 12;            // m/s2 across that the game's driver is trusted with in a bend. A pickup slid off at 17
constexpr double kTopSpare = 1.15;          // a car goes faster than the game's estimate of its top speed, by a tenth in ViceHook's tests
constexpr double kAggressive[2] = {0.6, 1};  // of 1: behind somebody he can't get past, and else, where it means more gas
constexpr double kGuideFar = 2400, kGuideStep = 50;  // m along the GPS line to the point that he drives to, and nearer where that is no good
constexpr double kGuideFirst = 1000, kGuideSlow = 25;  // but no further, and only below that many m/s, until he has shown that he finds his way:
constexpr double kGuideProves = 15;         // m off the straight line to his point, and still on the road
constexpr double kGuideOnRoad = 10;         // m from the line to a road point: one that is any further may be on the other side of a motorway
constexpr double kGuideOff = 25;            // m that the line may move away from his point before he gets another one, and that he may be off it
constexpr double kGuideLate = 4.5, kGuideSoon = 8;  // s before he is there he gets the next one: at the latest, and when the road is clear
constexpr double kGuideSpare = 100, kGuideGains = 300;  // m on top of that, and how much further on the next one is at least
constexpr double kGuideEvery = 2;           // s until he is looked for one again
constexpr double kGuideAstray = 150;        // m further from his point than he has been: his way leads somewhere else
constexpr double kByLine = 5, kOffRoadFor = 0.3;  // m from the GPS line that are on the road for sure; s off the road that are too long
constexpr int kOwnWayFails = 2;             // so often his own way may go wrong in a row until the game is started again
constexpr double kBesideMost = 17;          // m/s: any faster, and he stays off the roadside. It is for getting around a jam
constexpr double kWaits = 10;               // m/s: when he is slower than that, he may stand behind somebody and wait
constexpr double kBesideRoad = 4.5, kBesideFor = 38;  // m to the side and ahead that are looked at before he may use it
constexpr double kBumper = 0.6, kHalfCar = 1.2;  // m: what is lower than that is no obstacle; and half a car's width, with some room
constexpr double kBoostFrom = 11, kBoostGains = 15;  // m/s: from which speed on nitrous is worth it, and how much faster the car may still go
constexpr double kLights = 1.2, kRefills = 6;  // s: nitrous that hasn't lit by then is used up, and is tried again after that
constexpr double kStands = 0.1;             // m/s: to stand still he is asked for that, as 0 may mean something else to the game
constexpr double kGetsAway = 5;             // m/s: he is asked for that much at least when he got stuck
constexpr double kDeadFor = 0.7, kDeadLoses = 0.5, kDeadWait = 3;  // s and m/s2: the engine is dead when full gas makes the car slower; s to the next try
constexpr double kHit = 28, kHitLoss = 3;   // m/s2 and m/s: only a crash slows a car this fast. A guardrail took 32 m/s2, and his brakes manage 20
// Speed 4 and what is solid on the car's own way: the end of a median, a guardrail, a wall. The game's driver may steer into those when he is fast.
constexpr double kSolidFor = 2.2, kSolidLeast = 25, kSolidMost = 150, kSolidNoLine = 30;  // s and m ahead that are looked at; m where the GPS line can't be read
constexpr double kSolidStep = 10;           // m from one look at it to the next
constexpr double kGrazeSpeed = 20, kGrazeFar = 30;  // m/s, where only a corner of the car is in the way, and that is still more than so many m off
constexpr double kSolidSpeed = 10, kSolidBrake = 8, kSolidRoom = 4;  // m/s that he is down to m before it, and with how many m/s2
constexpr double kSolidTurns = 0.6;         // rad: around a sharper turn the car's way isn't known well enough. There he is slow for the bend
constexpr double kSolidDrifts = 0.3;        // s that the car goes on moving to the side for
constexpr double kSmall = 0.7, kLow = 1.4;  // m: a cone or a plastic post is no wider and no higher, and it gives way
constexpr double kHelpless = 2;             // s on its roof, in the water or broken down before the driver gives up
constexpr double kTakeOverFor = 10, kTakenOver = 5;  // s that the player is told to take over, and m of driving that end it sooner
// What the game's drivers can be asked to do for a moment, whatever their task is.
constexpr int kBrakeToStop = 27;
constexpr int kReverse[] = {28, 3, 22};     // GTA V's numbers. The first that works here stays
constexpr double kStopWithin = 6, kReverseFor = 1.6;  // s
constexpr double kReverseFrom = 2.5;        // m free behind the car, or it doesn't back up
constexpr double kAroundKmh = 30, kAroundLeast = 25, kAroundMost = 80;  // around what is in the way: km/h, and m along the road
constexpr double kAroundPast = 12;          // m past the last car of a queue
constexpr double kInQueue = 15;             // m between two standing cars that belong to the same queue

constexpr int kFadeId = 0x0AD5C1F;  // any number works; it only has to be the same when the fade is released
constexpr int kFadeMs = 600;
constexpr double kFadeWait = 2;
constexpr double kStreamMin = 1, kStreamMax = 12;
constexpr double kSettle = 0.7;
constexpr double kSkipHeight[4] = {0, 0, 60, 400};
constexpr double kSkipMin = 100;
constexpr double kSkipToRoad = 5;           // seconds of looking for open ground by the pin before a road will do
constexpr double kFlat = 1.2;               // m: how uneven a car's own footprint may be
constexpr double kCover = 2.5;              // m: anything higher above the ground than this is a roof
constexpr double kClockRate = 30;  // game seconds per real second (GTA V's rate)
constexpr double kMaxSkipClock = 6 * 3600;

constexpr double kPi = 3.14159265358979323846;
const char* const kKindLog[4] = {"car", "boat", "heli", "plane"};

// ---- Files and messages --------------------------------------------------------------------------------------------

HMODULE g_module = nullptr;
HANDLE g_instance = nullptr;
char g_ini[MAX_PATH], g_logPath[MAX_PATH], g_drivesPath[MAX_PATH], g_oldDrivesPath[MAX_PATH];

void log(const char* format, ...) {
    char text[400];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    FILE* f = fopen(g_logPath, "a");
    if (!f) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    fprintf(f, "%02d:%02d:%02d %s\n", t.wHour, t.wMinute, t.wSecond, text);
    fclose(f);
}

// ---- ViceHook ------------------------------------------------------------------------------------------------------

struct Hook {
    HMODULE module = nullptr;
    decltype(&::scriptRegister) scriptRegister = nullptr;
    decltype(&::scriptUnregister) scriptUnregister = nullptr;
    decltype(&::scriptWait) scriptWait = nullptr;
    decltype(&::nativeInit) nativeInit = nullptr;
    decltype(&::nativePush64) nativePush64 = nullptr;
    decltype(&::nativeCall) nativeCall = nullptr;
    decltype(&::nativeExists) nativeExists = nullptr;
    decltype(&::keyboardHandlerRegister) keyboardHandlerRegister = nullptr;
    decltype(&::keyboardHandlerUnregister) keyboardHandlerUnregister = nullptr;
    decltype(&::showNotification) showNotification = nullptr;
    // Newer than the rest, so these may be missing.
    decltype(&::getPadState) getPadState = nullptr;
    decltype(&::getPadKind) getPadKind = nullptr;
    decltype(&::getFlowState) getFlowState = nullptr;
    decltype(&::hudSubtitle) hudSubtitle = nullptr;
    decltype(&::hudPromptFor) hudPromptFor = nullptr;
    decltype(&::hudPromptShown) hudPromptShown = nullptr;
    decltype(&::hudPromptDelete) hudPromptDelete = nullptr;
    BOOL (*textLabelSet)(uint32_t, const char*) = nullptr;
    int (*textLabelGet)(uint32_t, char*, int) = nullptr;
    void* (*getGameBase)() = nullptr;
} g_hook;

// Finds a loaded ViceHook.dll. It is never loaded from here: that is the layer's or VISE's to do, in their own order.
bool findHook() {
    const HMODULE module = GetModuleHandleW(L"ViceHook.dll");
    if (!module) return false;
#define FIND(NAME) g_hook.NAME = reinterpret_cast<decltype(g_hook.NAME)>(reinterpret_cast<void*>(GetProcAddress(module, #NAME)))
    FIND(scriptRegister);
    FIND(scriptUnregister);
    FIND(scriptWait);
    FIND(nativeInit);
    FIND(nativePush64);
    FIND(nativeCall);
    FIND(nativeExists);
    FIND(keyboardHandlerRegister);
    FIND(keyboardHandlerUnregister);
    FIND(showNotification);
    FIND(getPadState);
    FIND(getPadKind);
    FIND(getFlowState);
    FIND(hudSubtitle);
    FIND(hudPromptFor);
    FIND(hudPromptShown);
    FIND(hudPromptDelete);
    FIND(textLabelSet);
    FIND(textLabelGet);
    FIND(getGameBase);
#undef FIND
    g_hook.module = module;
    return g_hook.scriptRegister && g_hook.scriptUnregister && g_hook.scriptWait && g_hook.nativeInit && g_hook.nativePush64 &&
           g_hook.nativeCall && g_hook.nativeExists && g_hook.keyboardHandlerRegister && g_hook.keyboardHandlerUnregister &&
           g_hook.showNotification;
}

// An argument is one 8-byte cell, or two for an entity or a vector.
template <typename T>
void push(const T& value) {
    static_assert(sizeof(T) <= 16, "an argument is one or two cells");
    uint64_t cells[2] = {0, 0};
    memcpy(cells, &value, sizeof(T));
    g_hook.nativePush64(cells[0]);
    if (sizeof(T) > 8) g_hook.nativePush64(cells[1]);
}

template <typename R, typename... A>
R invoke(uint64_t id, A... args) {
    g_hook.nativeInit(id);
    (push(args), ...);
    const uint64_t* cells = g_hook.nativeCall();
    if constexpr (std::is_same_v<R, bool>) {
        return (cells[0] & 0xFF) != 0;
    } else if constexpr (!std::is_void_v<R>) {
        R out{};
        memcpy(static_cast<void*>(&out), cells, sizeof(R));
        return out;
    }
}

void say(const char* format, ...) {
    char text[200];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    log("%s", text);
    if (!g_hook.hudSubtitle || g_hook.hudSubtitle(text, 3000) == 0) g_hook.showNotification(text);
}

double iniNumber(const char* key, double fallback, double low, double high) {
    char text[32];
    GetPrivateProfileStringA("AutoDriveUnlocked", key, "", text, sizeof text, g_ini);
    char* end = nullptr;
    const double v = strtod(text, &end);
    return end != text && v >= low && v <= high ? v : fallback;
}

int iniKey(const char* key, int fallback) {
    char text[32];
    GetPrivateProfileStringA("AutoDriveUnlocked", key, "", text, sizeof text, g_ini);
    char* end = nullptr;
    const long v = strtol(text, &end, 0);
    return end != text && v > 0 && v < 255 ? int(v) : fallback;
}

// ---- Native calls -------------------------------------------------------------------------------------------------

struct Native {
    uint64_t id;
    const char* name;
    int state;  // 0 not looked up yet, 1 there, -1 missing
};
#define NATIVE(NAME, ID) Native NAME = {ID, #NAME, 0}
NATIVE(IS_CINEMATIC_CAM_RENDERING, 0xCE552407408387F8);
NATIVE(IS_SCREEN_FADED_OUT, 0x20D007B80AB8D37F);
NATIVE(INITIATE_SCREEN_FADE_OUT, 0xF9D89F596FC8A650);
NATIVE(REVOKE_SCREEN_FADE_OUT, 0x4CEEDCC24AA10604);
NATIVE(ADD_TO_CLOCK_TIME, 0x88FE2CC95483DAE3);
NATIVE(DOES_ENTITY_EXIST, 0xD1F0E9882BD42914);
NATIVE(FREEZE_ENTITY_POSITION, 0x294E68AB82610485);
NATIVE(GET_ENTITY_COORDS, 0x6C660BB25792A0F9);
NATIVE(GET_ENTITY_HEADING, 0x91D0AAF83DCF226A);
NATIVE(GET_ENTITY_HEIGHT_ABOVE_GROUND, 0x5F709C16F2C4A451);
NATIVE(GET_ENTITY_MODEL, 0x6DEF2C9A2589560C);
NATIVE(GET_ENTITY_SPEED, 0x5ACC207E04945AEF);
NATIVE(IS_ENTITY_UPSIDEDOWN, 0xBE5526B5EF621C25);
NATIVE(IS_ENTITY_IN_WATER, 0x53BB98DC221A3EDA);
NATIVE(SET_ENTITY_COORDS_NO_OFFSET, 0x53E25C7ADC65CCAE);
NATIVE(SET_ENTITY_HEADING, 0xBA3B9AE430D463F9);
NATIVE(IS_ENTITY_A_PED, 0xD225B15A307E896E);
NATIVE(IS_ENTITY_A_VEHICLE, 0xA03313B33C26950B);
NATIVE(IS_WAYPOINT_ACTIVE, 0x3954A11BDFD4E440);
NATIVE(GET_WAYPOINT_COORDS, 0x3C0878C4D64CF2F8);
NATIVE(GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD, 0x9CE61954D5D63565);
NATIVE(GET_CONTROL_NORMAL, 0xACD84A9C13C36472);
NATIVE(IS_CONTROL_PRESSED, 0x6A8DA5B50C5DE432);
NATIVE(DISABLE_CONTROL_ACTION, 0xF863094301664992);
NATIVE(GET_ENTITY_FORWARD_VECTOR, 0xA44F6468DBED263F);
NATIVE(GET_ENTITY_VELOCITY, 0x27306B56B7FA2D4E);
NATIVE(GET_PED_NEARBY_VEHICLES, 0x05DEF27D30079634);
NATIVE(GET_POINTS_COUNT_OF_ROUTE_IN_GPS_SLOT, 0x5A9D873E78161EBA);
NATIVE(GET_POINT_OF_ROUTE_IN_GPS_SLOT, 0xD60E129B40A3CD50);
NATIVE(GET_SEGMENT_SPEED_LIMIT_FOR_VEHICLE, 0x0E2EAF351DD42328);
NATIVE(GET_ROAD_NODE_SPEED_LIMIT, 0x59394921903842F9);
NATIVE(GET_NTH_CLOSEST_VEHICLE_NODE_ID_WITH_HEADING, 0x58088992BEEB1557);
NATIVE(IS_VEHICLE_NODE_ID_VALID, 0x0B0F4C34A7D65FD5);
NATIVE(GET_APPROX_HEIGHT_FOR_POINT, 0x12754704D63DB404);
NATIVE(GET_CLOSEST_VEHICLE_NODE_WITH_HEADING, 0x34DBCCABDC3002B3);
NATIVE(GET_VEHICLE_PED_IS_USING, 0xE5D157829F6B52FE);
NATIVE(IS_PED_DEAD_OR_DYING, 0x7736AFC7CCE82124);
NATIVE(SET_DRIVER_ABILITY, 0xFBD03A3C4E6A0057);
NATIVE(SET_DRIVER_AGGRESSIVENESS, 0x35EFB1C358CE09F7);
NATIVE(SET_DRIVER_RACING_MODIFIER, 0xF15B4D68212A50A5);
NATIVE(SET_VEHICLE_IS_RACING, 0x8B9E8081D61EC556);
NATIVE(SET_VEHICLE_SMOOTH_STEERING, 0x8604DA1A956F997C);
NATIVE(IS_VEHICLE_STOPPED_AT_TRAFFIC_LIGHTS, 0xA6F8F9EADD35F464);
NATIVE(GET_ENTITY_ROTATION_VELOCITY, 0x9749C5EA51F1FB46);
NATIVE(GET_MODEL_DIMENSIONS, 0x2FAB58182347222A);
NATIVE(IS_VEHICLE_DRIVEABLE, 0xF09D8C864792D64E);
NATIVE(TRY_GET_VEHICLE_CONTROL_INPUT_VALUE, 0x2FB102F52A8CC950);
NATIVE(HAS_NITROUS, 0xCAC43A3DF62352DD);
NATIVE(IS_NITROUS_ACTIVE, 0x6A3A984C13B3B0E7);
NATIVE(SET_VEHICLE_CONTROL_INPUT_INT, 0xB400FB7162A3A5BE);
NATIVE(SET_VEHICLE_CONTROL_INPUT_FLOAT, 0x67ECBD982B3D09A5);
NATIVE(SET_VEHICLE_OVERRIDE_CONTROL_INPUTS, 0x25E1A7CCE49C0CF5);
NATIVE(SET_VEHICLE_BRAKE, 0xA1F1DEE0AEDBD5CF);
NATIVE(SET_CONTROL_VALUE_NEXT_FRAME, 0x045C4FA1175DA798);
NATIVE(GET_ENTITY_LOCAL_BOUNDING_BOX, 0x5BEB396E809C3855);
NATIVE(GET_VEHICLE_ENGINE_HEALTH, 0xBC4DDF7E6F240053);
NATIVE(GET_IS_VEHICLE_ENGINE_RUNNING, 0xD33613CFE552CF8A);
NATIVE(IS_VEHICLE_ON_ALL_WHEELS, 0xD69AB11FF2A2EE6A);
NATIVE(SET_VEHICLE_REDUCE_GRIP, 0x119635536CC86D8E);
NATIVE(PLAYER_PED_ID, 0x6471F11FF69D8A77);
NATIVE(IS_PLAYER_IN_VEHICLE_USING_AUTO_DRIVE, 0xBD224F14ACBC17C1);
NATIVE(SET_PLAYER_AUTOPILOT_DISABLED, 0xDE8BEF85898FC871);
NATIVE(IS_PLAYER_VEHICLE_AUTO_DRIVE_ALLOWED, 0xEC17F3A2877D9F8F);
NATIVE(CLEAR_FOCUS, 0x1B6C104179335083);
NATIVE(IS_LOAD_SCENE_ACTIVE, 0x3888A0D530BA20AF);
NATIVE(IS_LOAD_SCENE_LOADED, 0xA3F8F868F6F608E4);
NATIVE(IS_PLAYER_SWITCH_IN_PROGRESS, 0xAD6886E212DF34E0);
NATIVE(LOAD_SCENE_START_SPHERE, 0x40D0E830AEC0755A);
NATIVE(LOAD_SCENE_STOP, 0x63C1863CA574FEE6);
NATIVE(REQUEST_COLLISION_AT_COORD, 0x9D5FCC36F5C8DF0E);
NATIVE(SET_FOCUS_POS_AND_VEL, 0x99BABF1DDA091077);
NATIVE(CLEAR_PED_TASKS, 0xE9500D321E10C3ED);
NATIVE(SET_DRIVE_TASK_CRUISE_SPEED, 0x82CE26F7A3647B42);
NATIVE(SET_DRIVE_TASK_DRIVING_STYLE, 0x827750982531E41C);
NATIVE(TASK_BOAT_MISSION, 0xED8319C0EA379FEC);
NATIVE(TASK_HELI_MISSION, 0x785D414B252FD61E);
NATIVE(TASK_PLANE_MISSION, 0xAB17C477DC8FC32E);
NATIVE(START_SHAPE_TEST_LOS_PROBE, 0x5CE1AA79C886F927);
NATIVE(GET_SHAPE_TEST_RESULT, 0xAEF704E212175383);
NATIVE(IS_POINT_ON_ROAD, 0x03AC94F6EDA40B54);
NATIVE(IS_POSITION_OCCUPIED, 0xBC7CEFEA7DA35C12);
NATIVE(TASK_VEHICLE_GOTO_NAVMESH, 0xC3101D11E6A5114E);
NATIVE(TASK_VEHICLE_DRIVE_TO_COORD, 0x9A6288581D5D55D0);
NATIVE(TASK_VEHICLE_DRIVE_WANDER, 0x62CC82FFB7FEBD6A);
NATIVE(TASK_VEHICLE_TEMP_ACTION, 0x4CC61ED63BD62311);
NATIVE(UI_PROMPT_SET_CONTROL_ACTION, 0x6B5F7DA74ACAD48B);
NATIVE(GET_PED_IN_VEHICLE_SEAT, 0x8F49AC9944BF22DD);
NATIVE(GET_VEHICLE_ESTIMATED_MAX_SPEED, 0x6EAD60F401AD0CBB);
NATIVE(IS_THIS_MODEL_A_BICYCLE, 0xD7CA5AE9D45F5198);
NATIVE(IS_THIS_MODEL_A_BIKE, 0xDEDA33888CCE42E0);
NATIVE(IS_THIS_MODEL_A_BOAT, 0xA48BC4EA86630383);
NATIVE(IS_THIS_MODEL_A_CAR, 0x53852E42645E00E9);
NATIVE(IS_THIS_MODEL_A_HELI, 0x6241EB3F464A92E9);
NATIVE(IS_THIS_MODEL_A_JETSKI, 0xB9874E62FB539C94);
NATIVE(IS_THIS_MODEL_A_PLANE, 0x535078529427C5E3);
NATIVE(IS_THIS_MODEL_A_QUADBIKE, 0xEAFCEB0E8164EABF);
NATIVE(IS_THIS_MODEL_A_TRAIN, 0x3E120E8B03F73707);
NATIVE(SET_HELI_BLADES_FULL_SPEED, 0xEF04CB3267A60B06);
NATIVE(SET_VEHICLE_CAN_ENGINE_MISSFIRE, 0xBC58A442E1F84703);
NATIVE(SET_VEHICLE_ENGINE_ON, 0x3465D18749B305EB);
NATIVE(SET_VEHICLE_FORWARD_SPEED, 0x60ED09180606D50B);
NATIVE(SET_VEHICLE_ON_GROUND_PROPERLY, 0xFE1F80AD8D9CCCDA);
NATIVE(GET_WATER_HEIGHT_NO_WAVES, 0x5D9D3FC0230C96F5);
#undef NATIVE

bool there(Native& n) {
    if (n.state == 0) {
        n.state = g_hook.nativeExists(n.id) ? 1 : -1;
        if (n.state < 0) log("FAILED %s: not found in this game", n.name);
    }
    return n.state > 0;
}

// Runs a native for its effect; false when this game doesn't have it.
template <typename... A>
bool call(Native& n, A... args) {
    if (!there(n)) return false;
    invoke<void>(n.id, args...);
    return true;
}

// A native's result, or `fallback` when this game doesn't have it.
template <typename R, typename... A>
R get(Native& n, R fallback, A... args) {
    return there(n) ? invoke<R>(n.id, args...) : fallback;
}

template <typename... A>
bool is(Native& n, A... args) {
    return get<bool>(n, false, args...);
}

bool sane(double v) { return std::isfinite(v) && std::fabs(v) < 1e6; }

Vector3 vec(double x, double y, double z) {
    Vector3 v;
    v.x = float(x), v.y = float(y), v.z = float(z);
    return v;
}

// The game writes a vector or a float into one of these; it wants them 16-aligned.
struct alignas(16) Out {
    float v[8];
    uint64_t cell() {
        memset(v, 0, sizeof v);
        return reinterpret_cast<uint64_t>(v);
    }
};

struct Pos {
    double x = 0, y = 0, z = 0;
};

double flatDist(const Pos& a, const Pos& b) { return std::hypot(a.x - b.x, a.y - b.y); }

bool exists(const Entity& e) { return e.valid() && is(DOES_ENTITY_EXIST, e); }

bool coords(const Entity& e, Pos* out) {
    if (!there(GET_ENTITY_COORDS)) return false;
    const Vector3 v = invoke<Vector3>(GET_ENTITY_COORDS.id, e, FALSE);
    if (!sane(v.x) || !sane(v.y) || !sane(v.z)) return false;
    *out = {v.x, v.y, v.z};
    return true;
}

double speedOf(const Vehicle& v) {
    const double s = get<float>(GET_ENTITY_SPEED, 0.f, v);
    return sane(s) ? s : 0;
}

double heightOf(const Vehicle& v) {  // above the ground, or -1 when unknown
    const double h = get<float>(GET_ENTITY_HEIGHT_ABOVE_GROUND, -1.f, v, TRUE);
    return sane(h) ? h : -1;
}

bool waypoint(Pos* out) {
    if (!is(IS_WAYPOINT_ACTIVE) || !there(GET_WAYPOINT_COORDS)) return false;
    const Vector3 v = invoke<Vector3>(GET_WAYPOINT_COORDS.id);
    if (!sane(v.x) || !sane(v.y)) return false;
    *out = {v.x, v.y, sane(v.z) ? v.z : 0};
    return true;
}

// The player's ped and the vehicle they are driving. Returns null, or the reason they can't.
const char* driver(Ped* ped, Vehicle* vehicle) {
    *ped = get<Entity>(PLAYER_PED_ID, Entity());
    if (!exists(*ped) || is(IS_PED_DEAD_OR_DYING, *ped, TRUE)) return "You can't do that right now";
    *vehicle = get<Entity>(GET_VEHICLE_PED_IS_USING, Entity(), *ped, FALSE);
    if (!exists(*vehicle) || get<Entity>(GET_PED_IN_VEHICLE_SEAT, Entity(), *vehicle, -1) != *ped)
        return "Get in the driver's seat first";
    return nullptr;
}

Kind kindOf(const Vehicle& vehicle) {
    const uint64_t model = get<uint64_t>(GET_ENTITY_MODEL, 0, vehicle);  // the full key: a 32-bit one is not found
    if (model == 0) return kCar;
    if (is(IS_THIS_MODEL_A_PLANE, model)) return kPlane;
    if (is(IS_THIS_MODEL_A_HELI, model)) return kHeli;
    if (is(IS_THIS_MODEL_A_BOAT, model) || is(IS_THIS_MODEL_A_JETSKI, model)) return kBoat;
    if (is(IS_THIS_MODEL_A_TRAIN, model)) return kNone;
    if (is(IS_THIS_MODEL_A_CAR, model) || is(IS_THIS_MODEL_A_BIKE, model) || is(IS_THIS_MODEL_A_QUADBIKE, model) ||
        is(IS_THIS_MODEL_A_BICYCLE, model))
        return kCar;
    // Craft the checks above may not name.
    return is(IS_ENTITY_IN_WATER, vehicle) ? kBoat : kCar;
}

// ---- Places --------------------------------------------------------------------------------------------------------

Out g_out1, g_out2;

// The height of the terrain on the whole map, loaded or not.
bool mapHeight(double x, double y, double* z) {
    const double h = get<float>(GET_APPROX_HEIGHT_FOR_POINT, NAN, float(x), float(y));
    if (!sane(h) || h <= -200 || h >= 2000) return false;
    *z = h;
    return true;
}

// The ground under a point, only where the game has loaded it.
bool loadedGround(double x, double y, double fromZ, double* z) {
    if (!is(GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD, vec(x, y, fromZ), g_out1.cell(), g_out2.cell())) return false;
    if (!sane(g_out1.v[0])) return false;
    *z = g_out1.v[0];
    return true;
}

// The heading of a road node in radians, which is how this build gives it (VISE's notes on PATH). GTA V's were in degrees.
double headingOfNode(double h) { return !sane(h) ? 0 : std::fabs(h) > 2 * kPi + 0.01 ? h * kPi / 180 : h; }

// The road point nearest `at` (within maxDist), with its heading in radians.
bool roadNear(const Pos& at, double maxDist, double otherZ, Pos* road, double* heading) {
    double heights[3] = {at.z, otherZ, at.z};
    mapHeight(at.x, at.y, &heights[2]);
    bool found = false;
    double best = maxDist;
    for (double z : heights) {
        if (!is(GET_CLOSEST_VEHICLE_NODE_WITH_HEADING, vec(at.x, at.y, z), g_out1.cell(), g_out2.cell(), 1, 3.0f, FALSE)) continue;
        const Pos node = {g_out1.v[0], g_out1.v[1], g_out1.v[2]};
        if (!sane(node.x) || !sane(node.y) || !sane(node.z)) continue;
        const double d = flatDist(node, at);
        if (d >= best) continue;
        *road = node, *heading = headingOfNode(g_out2.v[0]), best = d, found = true;
    }
    return found;
}

// The water surface at a point; false on land.
bool waterAt(double x, double y, double* z) {
    double ground = 0;
    const bool known = mapHeight(x, y, &ground);
    if (!is(GET_WATER_HEIGHT_NO_WAVES, vec(x, y, ground + 40), g_out1.cell())) return false;
    const double water = g_out1.v[0];
    if (!sane(water) || (known && ground > water + 0.5)) return false;
    *z = water;
    return true;
}

bool underWater(double x, double y, double ground) {
    return is(GET_WATER_HEIGHT_NO_WAVES, vec(x, y, ground + 5), g_out1.cell()) && sane(g_out1.v[0]) && g_out1.v[0] > ground + 0.3;
}

// Open ground a car can stand on: not under a roof, not on one, and not under water. `roadZ` is the height of a road
// nearby and `away` how far that is; NAN when there is none.
bool openGround(double x, double y, double roadZ, double away, double* z) {
    double high = 0, top = 0, low = 0;
    if (!mapHeight(x, y, &high)) high = 0;
    if (!loadedGround(x, y, std::fmax(high, std::isfinite(roadZ) ? roadZ : 0) + 60, &top)) return false;
    if (std::isfinite(roadZ)) {
        // Something lower as well: the top is a roof or a bridge, and below it is indoors.
        if (loadedGround(x, y, roadZ + kCover, &low) && top - low > kCover) return false;
        if (top - roadZ > 4 + 0.4 * away) return false;
    }
    if (underWater(x, y, top)) return false;
    *z = top;
    return true;
}

// Open ground for a whole car, level enough and with nothing parked on it.
bool parkingSpot(double x, double y, double roadZ, double away, bool empty, Pos* out) {
    double z = 0, corner = 0;
    if (!openGround(x, y, roadZ, away, &z)) return false;
    for (double dx : {-2.5, 2.5})
        for (double dy : {-2.5, 2.5})
            if (!openGround(x + dx, y + dy, roadZ, away, &corner) || std::fabs(corner - z) > kFlat) return false;
    const Vector3 at = vec(x, y, z + 1);
    if (empty && is(IS_POSITION_OCCUPIED, at, 2.5f, FALSE, TRUE, FALSE, FALSE, FALSE, Entity(), FALSE)) return false;
    *out = {x, y, z};
    return true;
}

// The nearest such spot to a pin, up to 55 m away: that much of the place is loaded.
bool parkingNear(const Pos& pin, bool haveRoad, const Pos& road, Pos* out) {
    for (bool empty : {true, false})
        for (double radius : {0., 3.5, 7., 11., 16., 22., 30., 40., 55.}) {
            const int around = radius == 0 ? 1 : radius < 12 ? 8 : 12;
            for (int i = 0; i < around; i++) {
                const double a = i * 2 * kPi / around, x = pin.x + radius * std::cos(a), y = pin.y + radius * std::sin(a);
                if (parkingSpot(x, y, haveRoad ? road.z : NAN, haveRoad ? flatDist(road, {x, y, 0}) : 0, empty, out)) return true;
            }
        }
    return false;
}

// Water at a point and 12 m around it.
bool openWater(double x, double y, Pos* out) {
    double z = 0, ignored = 0;
    if (!waterAt(x, y, &z)) return false;
    if (!waterAt(x + 12, y, &ignored) || !waterAt(x - 12, y, &ignored) || !waterAt(x, y + 12, &ignored) || !waterAt(x, y - 12, &ignored))
        return false;
    *out = {x, y, z};
    return true;
}

bool waterNear(const Pos& at, Pos* out) {
    if (openWater(at.x, at.y, out)) return true;
    for (double radius : {25., 50., 90., 140., 200., 300., 450., 700.})
        for (int i = 0; i < 12; i++) {
            const double a = i * kPi / 6;
            if (openWater(at.x + radius * std::cos(a), at.y + radius * std::sin(a), out)) return true;
        }
    return false;
}

// ---- What a reload would leave behind ------------------------------------------------------------------------------

// ViceHook can unload a plugin at any moment and no native may be called then. What this one still holds is noted in the
// process's environment, and the next copy puts it back.
constexpr const char* kHeldName = "AUTODRIVEUNLOCKED_HELD";
constexpr const char* kHeldPrompt = "AUTODRIVEUNLOCKED_PROMPT";
constexpr const char* kHeldSpeedPrompt = "AUTODRIVEUNLOCKED_PROMPT2";
constexpr const char* kHeldSkipPrompt = "AUTODRIVEUNLOCKED_PROMPT3";
constexpr const char* kHeldTakeOverPrompt = "AUTODRIVEUNLOCKED_PROMPT4";
enum Held { kHeldTask = 1, kHeldBlock = 2, kHeldSkip = 4, kHeldRacer = 8, kHeldManner = 16, kHeldTires = 32, kHeldInputs = 64, kHeldBrakes = 128 };
int g_held = 0;

void hold(int what, bool on) {
    const int now = on ? g_held | what : g_held & ~what;
    if (now == g_held) return;
    g_held = now;
    char text[8];
    snprintf(text, sizeof text, "%d", now);
    SetEnvironmentVariableA(kHeldName, now ? text : nullptr);
}

// Sets a driver up as the game's own scripts set up those of its races, or puts that back. This steers nothing and pushes nothing: it is what
// sort of driver he is.
void raceSetup(const Ped& ped, const Vehicle& vehicle, bool on) {
    if (exists(vehicle)) {
        call(SET_VEHICLE_IS_RACING, vehicle, BOOL(on));
        call(SET_VEHICLE_SMOOTH_STEERING, vehicle, BOOL(on));
        call(SET_VEHICLE_CAN_ENGINE_MISSFIRE, vehicle, BOOL(!on));
    }
    if (exists(ped)) call(SET_DRIVER_RACING_MODIFIER, ped, on ? 1.0f : 0.0f);
}

int releaseLeftovers() {  // returns what those were
    char text[16] = "";
    for (const char* name : {kHeldPrompt, kHeldSpeedPrompt, kHeldSkipPrompt, kHeldTakeOverPrompt}) {
        if (!GetEnvironmentVariableA(name, text, sizeof text)) continue;
        if (g_hook.hudPromptDelete) g_hook.hudPromptDelete(atoi(text));
        SetEnvironmentVariableA(name, nullptr);
    }
    if (!GetEnvironmentVariableA(kHeldName, text, sizeof text)) return 0;
    const int held = atoi(text);
    SetEnvironmentVariableA(kHeldName, nullptr);
    log("putting back what was held before a reload (%d)", held);
    const Ped ped = get<Entity>(PLAYER_PED_ID, Entity());
    const Vehicle vehicle = exists(ped) ? get<Entity>(GET_VEHICLE_PED_IS_USING, Entity(), ped, FALSE) : Entity();
    if (held & kHeldRacer) raceSetup(ped, vehicle, false);
    if ((held & kHeldTires) && exists(vehicle)) call(SET_VEHICLE_REDUCE_GRIP, vehicle, FALSE);
    if ((held & kHeldInputs) && exists(vehicle)) call(SET_VEHICLE_OVERRIDE_CONTROL_INPUTS, vehicle, FALSE);
    if ((held & kHeldBrakes) && exists(vehicle)) call(SET_VEHICLE_BRAKE, vehicle, 0.f);
    if (held & kHeldSkip) {
        if (exists(vehicle)) call(FREEZE_ENTITY_POSITION, vehicle, FALSE);
        call(LOAD_SCENE_STOP);
        call(CLEAR_FOCUS);
        call(REVOKE_SCREEN_FADE_OUT, kFadeId, kFadeMs, 21);
    }
    if ((held & kHeldTask) && exists(ped)) call(CLEAR_PED_TASKS, ped, FALSE, FALSE);
    if (held & kHeldBlock) call(SET_PLAYER_AUTOPILOT_DISABLED, FALSE, FALSE);
    return held;
}

// ---- Auto-drive ----------------------------------------------------------------------------------------------------

enum class Phase { Driving, Stopping, Landing, Reversing };

struct Trip {
    bool on = false;
    Ped ped;
    Vehicle vehicle;
    Kind kind = kCar;
    Phase phase = Phase::Driving;
    double phaseUntil = 0, nextCheck = 0;
    bool handsOff = false;  // the player has let go of the controls since the start
    Pos wp, dest;
    bool gpsLost = false, lastStretch = false, findWater = false;
    bool ownWay = true;        // Speed 4 finds his own way, and is on it to this point of the GPS line
    bool guided = false;
    Pos guide, guideFrom;      // that he got it at
    double nextGuide = 0, guideLeast = 0;  // when to look for the next point; the fewest metres that were left to this one
    double onRoad = 0;         // when he was on a road
    stuck::Watch stuck;
    double triedAt = -9;       // when he last gave gas
    bool noDrifts = false;     // one went wrong
    bool roadside = false;     // he may leave the road to get out of where he is stuck
    double helpless = 0;       // s on its roof, in the water or broken down
    double stillSince = -1;    // on the last leg
    int retries = 0;           // how often he has backed up
    Pos backedFrom;
    bool rejoining = false;    // he is on his way around what is in the way, back to the road
    Pos rejoinAt;
    double rejoinUntil = 0;
    double roadLeft = 1e9;             // m to where this drive's road ends, along the route when that is known
    // A pin away from the road: by road to the point nearest to it, then the last leg.
    enum Leg { kNoLeg, kAround, kStraight } leg = kNoLeg;  // around what is in the way, or straight at it
    bool offRoad = false, haveRoad = false;
    bool noPin = false;    // the game has taken the waypoint away, as it does close to it
    Pos road;
    double legClosest = 0, legSince = 0;
    const char* ending = "You've arrived";
    double told = 0;       // m/s: the speed the driver was last given
    Hash style = 0;        // and his driving flags
    double endsSince = -1;  // since when the GPS line has been at its end, with the pin still further off
    double closest = 0, progressRef = 0, noProgress = 0;
    double onLine = -1, lineBack = 0;  // m of GPS line left at the last sign of progress; seconds since a lost one is back
};

double g_clock = 0;
double g_nextPromptLook = 0;  // 0: right away
int g_speed = kDefaultSpeed;  // 1 to 3 as in the game, 4 is this plugin's
Trip g_trip;
bool g_gameBlocked = false;  // the game's own auto-drive is switched off while this one runs

bool fastest() { return g_speed == kFastest; }

// ---- Speeds 1 to 3: the game's own ----

// The limit of the road node by a vehicle, as the game has it, or -1.
double nodeLimit(const Vehicle& v) {
    Pos at;
    if (!coords(v, &at)) return -1;
    const Vector3 f = get<Vector3>(GET_ENTITY_FORWARD_VECTOR, Vector3(), v);
    alignas(16) int lanes[4] = {};
    for (int nth = 1; nth <= 3; nth++) {
        const int node = get<int>(GET_NTH_CLOSEST_VEHICLE_NODE_ID_WITH_HEADING, 0, vec(at.x, at.y, at.z), nth, g_out1.cell(),
                                  reinterpret_cast<uint64_t>(lanes), 1, 3.0f, FALSE);
        if (!is(IS_VEHICLE_NODE_ID_VALID, node)) continue;
        if (std::fabs(std::sin(headingOfNode(g_out1.v[0]) - std::atan2(-f.x, f.y))) > 0.6) continue;  // that is the road across
        return get<float>(GET_ROAD_NODE_SPEED_LIMIT, -1.f, node, FALSE);
    }
    return -1;
}

// The speed limit of the road a vehicle is on. At a junction it is briefly unknown, or that of the road across.
struct RoadLimit {
    double now = 0;  // m/s; 0 where there is none

    double look(const Vehicle& v) {
        if (v != of) of = v, now = other = next = 0, seen = -99;
        if (g_clock < next) return now;
        next = g_clock + kEvery;
        const double limit = read(v);
        if (limit <= 0) {
            if (g_clock - seen > 8) now = 0;
            return now;
        }
        seen = g_clock;
        if (std::fabs(limit - now) < 0.3) return other = now;
        if (std::fabs(limit - other) > 0.3) other = limit, since = g_clock;
        if (now <= 0 || g_clock - since > 0.3) now = limit;
        return now;
    }

private:
    static constexpr double kEvery = 0.2;
    Vehicle of;
    double other = 0, since = 0, seen = -99, next = 0;
    bool answers = false, miles = false;
    double silent = 0;  // s of driving without an answer
    enum { kUntried, kAsks, kNever } nodes = kUntried;

    static bool likely(double limit) { return sane(limit) && limit >= 2 && limit <= 100; }

    double read(const Vehicle& v) {
        double limit = get<float>(GET_SEGMENT_SPEED_LIMIT_FOR_VEHICLE, -1.f, v, FALSE);
        if (likely(limit)) answers = true;
        else limit = answers ? -1 : askNode(v);
        if (!likely(limit)) return 0;
        // No road here is that fast in m/s.
        if (limit > 38 && !miles) miles = true, log("the game gives its road limits in miles an hour (%.0f)", limit);
        return miles ? limit / 2.237 : limit;
    }

    // For when the game never says anything about the vehicle's own road. No other mod is known to ask this way, so the .ini says so
    // for as long as the first time takes: a game that didn't survive it isn't asked again.
    double askNode(const Vehicle& v) {
        if (speedOf(v) > 5) silent += kEvery;
        if (silent < 20 || nodes == kNever) return -1;
        const bool first = nodes == kUntried;
        if (first) {
            nodes = iniNumber("road_nodes", 1, 0, 1) > 0 ? kAsks : kNever;
            log("the game names no speed limit for this vehicle's road%s", nodes == kAsks ? ", so the road nodes are asked" : "");
            if (nodes == kNever) return -1;
            WritePrivateProfileStringA("AutoDriveUnlocked", "road_nodes", "0", g_ini);
        }
        const double limit = nodeLimit(v);
        if (first) {
            WritePrivateProfileStringA("AutoDriveUnlocked", "road_nodes", nullptr, g_ini);
            log("the nearest road node says %.1f", limit);
        }
        return limit;
    }
} g_limit;

// How the game's own auto-drive was seen to drive, and how this plugin does, to compare the two. For cars and for boats.
pace::Table g_theirs[2], g_mine[2];

// How fast the game's auto-drive would go here at Speed 1, 2 or 3 (`i` counts from 0), m/s.
double calmSpeed(const Vehicle& v, Kind kind, int i) {
    if (g_set.set[kind][i]) return g_set.kmh[kind][i] / 3.6;
    const double limit = kind == kCar ? g_limit.look(v) : 0, speed = g_theirs[kind].speed(limit, i);
    static double told = -1;
    static int notes = 0;
    if (std::fabs(speed - told) > 0.5 && notes < 300) {
        notes++, told = speed;
        char road[40] = "no limit here";
        if (limit > 0) snprintf(road, sizeof road, "this road's limit is %.0f km/h", limit * 3.6);
        log("Speed %d: %s, so it drives %.0f%s", i + 1, road, speed * 3.6, g_theirs[kind].seen(limit, i) > 0 ? ", as the game's own does" : " (the game's own wasn't watched on such a road yet)");
    }
    return speed;
}

// How boldly the game's driver drives, which also decides how much gas he gives. For the player's character the game has a setting of
// its own, and nothing tells what that is. So it is left alone: the driver at Speeds 1 to 3 is then the one of the game's own auto-drive.
// Speed 4 needs a bolder one, who is also set up for a race. After that it is put back by the gas that was seen before.
struct Manner {
    double game[3] = {};  // of full gas: seen at each speed of the game's own auto-drive; 0 until then
    double usual = 0;     // the same in this plugin's drives with the setting left alone

    // `race`: he and his car are set up for one. `free`: he isn't behind somebody he can't get past.
    void bold(const Ped& ped, const Vehicle& vehicle, bool race, bool free) {
        setUp(ped, vehicle, race && g_set.racer);
        if (ped != changed) call(SET_DRIVER_ABILITY, ped, 1.0f);
        tell(ped, kAggressive[free]);
    }

    void calm(const Ped& ped, int i) {
        setUp(ped, racing, false);
        if (ped != changed) return;
        const double gas = wanted(i);
        tell(ped, gas > 0 ? pace::boldnessFor(gas) + shift : 0.5);
    }

    // The driver was seen speeding up with this much gas for some more seconds, in the game's own auto-drive or in this plugin's.
    void watch(const Ped& ped, int i, bool games, double gas, double seconds) {
        pace::Peak& peak = games ? gameGas[i] : mine;
        peak.add(gas, seconds);
        double held = 0;
        const double now = peak.value(&held);
        if (held < 1.5) return;
        if (ped != changed) keep(games ? &game[i] : &usual, now, games ? i + 1 : 0);
        if (games) return;
        const double want = wanted(i);
        if (want <= 0 || std::fabs(want - now) < 0.04 || tries >= 4) return;
        tries++;
        log("Speed %d speeds up with %.0f%% gas, the game's own with %.0f%%: evened out", i + 1, now * 100, want * 100);
        if (ped == changed) shift += (want - now) * pace::kBoldnessPerGas;
        tell(ped, pace::boldnessFor(want) + shift);
    }

    // Another one drives now: the car and the driver aren't set up for a race any more.
    void rest() { setUp(racer, racing, false); }

    void changedBefore(const Ped& ped) { changed = ped, told = -1; }  // by a copy of this plugin that is gone

private:
    bool races = false;  // the driver and his car are set up for a race
    Ped racer;
    Vehicle racing;

    void setUp(const Ped& ped, const Vehicle& vehicle, bool on) {
        if (on == races && (!on || (ped == racer && vehicle == racing))) return;
        if (races) raceSetup(racer, racing, false);
        if (on) raceSetup(ped, vehicle, true);
        races = on, racer = ped, racing = vehicle;
        hold(kHeldRacer, on);
    }

    Ped changed;  // whose setting isn't the game's any more
    double told = -1, shift = 0;
    int tries = 0;
    pace::Peak gameGas[3] = {pace::Peak(kGasStep), pace::Peak(kGasStep), pace::Peak(kGasStep)}, mine = pace::Peak(kGasStep);
    static constexpr double kGasStep = 0.02;

    double wanted(int i) const {
        for (int away : {0, 1, 2})
            for (int other : {i - away, i + away})
                if (other >= 0 && other < 3 && game[other] > 0) return game[other];
        return usual;
    }

    void tell(const Ped& ped, double boldness) {
        boldness = std::fmax(0, std::fmin(1, boldness));
        if (ped == changed && std::fabs(boldness - told) < 0.02) return;
        call(SET_DRIVER_AGGRESSIVENESS, ped, float(boldness));
        changed = ped, told = boldness, mine = pace::Peak(kGasStep);
        hold(kHeldManner, true);
    }

    static void keep(double* known, double now, int speed) {
        if (std::fabs(now - *known) < 0.015) return;
        *known = now;
        char key[32], text[16];
        snprintf(key, sizeof key, speed ? "game_gas%d" : "usual_gas", speed);
        snprintf(text, sizeof text, "%.2f", now);
        WritePrivateProfileStringA("AutoDriveUnlocked", key, text, g_ini);
        if (speed) log("the game's Speed %d speeds up with %s of full gas", speed, text);
        else log("with the game's own manners this plugin's driver speeds up with %s of full gas", text);
    }
} g_manner;

// ---- The game's memory and the car's controls ----

constexpr uint64_t kSteering = 0x74D5E091, kThrottle = 0xEA0151DC, kBrakes = 0x0E83633C, kHandbrakes = 0x281E61A5, kBoost = 0x0ED3880E;

double readInput(const Vehicle& v, uint64_t key, double otherwise) {
    alignas(16) float value[4] = {};
    return is(TRY_GET_VEHICLE_CONTROL_INPUT_VALUE, v, key, reinterpret_cast<uint64_t>(value)) && sane(value[0]) ? value[0] : otherwise;
}

// Copies some of the game's memory, or returns false when there is none. It is only ever read, and only like this: asking Windows about an address
// first takes a quarter of a second in memory areas as big as the game's.
bool copyMemory(uint64_t from, void* to, size_t size) {
    SIZE_T copied = 0;
    return from > 0xFFFF && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(from), to, size, &copied) && copied == size;
}

template <typename T>
T peek(uint64_t at) {
    T value = T();
    return copyMemory(at, &value, sizeof value) ? value : T();
}

// Where the game's own program is, when it is version 1.0.2.1: some of its code is then what VISE's notes say. 0 otherwise.
uint64_t knownGame() {
    static constexpr uint64_t kCode = 0x4224167;  // goes through the prompts on the screen
    static constexpr uint8_t kIs[] = {0x48, 0x8B, 0x05, 0xAA, 0xFC, 0x78, 0x06, 0x8B, 0x88, 0xF4, 0x0B, 0x00, 0x00, 0x48, 0x8B, 0x90, 0xF8, 0x0B, 0x00, 0x00};
    static const uint64_t game = [] {
        const uint64_t base = g_hook.getGameBase ? reinterpret_cast<uint64_t>(g_hook.getGameBase()) : 0;
        uint8_t code[sizeof kIs] = {};
        const bool known = base && copyMemory(base + kCode, code, sizeof code) && !memcmp(code, kIs, sizeof kIs);
        log("the game's own lists of prompts and vehicles %s", known ? "can be looked at" : "can't be looked at in this version of the game");
        return known ? base : 0;
    }();
    return game;
}

// The prompts on the screen, as the game keeps them (from VISE's notes, docs/re-deep/prompt-stack-1.0.2.1.md).
struct GamePrompt {
    uint64_t row = 0, linked = 0;  // the prompt, and the script's own part of it where it has one
};
constexpr uint64_t kPromptManager = 0xA9B3E18;
constexpr uint64_t kPromptInputs = 0x30, kPromptButtons = 0x40, kPromptWords = 0xB50;  // in the script's part: up to 4 controls, how many, the words

std::vector<GamePrompt> promptsOnScreen() {
    std::vector<GamePrompt> all;
    const uint64_t game = knownGame(), manager = game ? peek<uint64_t>(game + kPromptManager) : 0;
    const uint32_t most = manager ? peek<uint32_t>(manager + 0xBF0) : 0, count = manager ? peek<uint32_t>(manager + 0xBF4) : 0;
    const uint64_t rows = manager ? peek<uint64_t>(manager + 0xBF8) : 0;
    if (most > 64 || count > most) return all;
    for (uint32_t i = 0; i < count; i++) {
        GamePrompt p;
        p.row = peek<uint64_t>(rows + i * 8);
        if (peek<uint8_t>(p.row + 0xDC) & 0x10) p.linked = peek<uint64_t>(p.row + 0x1F0);
        all.push_back(p);
    }
    return all;
}

// ---- What is around the car ----

// One of the vehicles within some 60 m of the player, his own first. The game names those, so it can be asked about them.
struct Nearby {
    Vehicle vehicle;
    Pos at;
};
std::vector<Nearby> g_nearby;
all_vehicles::List g_everyone;     // and those further away too
std::vector<gps::Other> g_others;  // all of them that are on this level, without the player's own
double g_lookedAround = -9;        // when
std::vector<Vec> g_route;
std::vector<double> g_routeZ;  // the height of each of its points
double g_nextRoute = 0;
bool g_heightsFit = false;

struct Size {
    double length = 4.8, width = 2, height = 1.5;
    bool measured = false;  // the game said so
};

// What the game wrote into the two corners, as a size; false when that can't be one.
bool sizeFromCorners(Size* size) {
    const double x = g_out2.v[0] - g_out1.v[0], y = g_out2.v[1] - g_out1.v[1], z = g_out2.v[2] - g_out1.v[2];
    if (!sane(x) || !sane(y) || !sane(z) || x < 0.3 || y < 0.8 || z < 0.4 || x > 8 || y > 30 || z > 10) return false;
    *size = {std::fmax(x, y), std::fmin(x, y), z, true};
    return true;
}

// How big a vehicle is, by its model.
Size sizeOf(uint64_t model, const Vehicle* vehicle = nullptr) {
    static std::vector<std::pair<uint64_t, Size>> known;
    for (const auto& k : known)
        if (k.first == model) return k.second;
    Size size;
    bool good = model && call(GET_MODEL_DIMENSIONS, model, g_out1.cell(), g_out2.cell()) && sizeFromCorners(&size);
    // It isn't sure that the game answers that for every model. Then the vehicle itself may tell.
    if (!good && vehicle) good = call(GET_ENTITY_LOCAL_BOUNDING_BOX, *vehicle, g_out1.cell(), g_out2.cell()) && sizeFromCorners(&size);
    if ((good || vehicle) && known.size() < 1024) known.push_back({model, size});
    return size;
}

Size sizeOf(const Vehicle& vehicle) { return sizeOf(get<uint64_t>(GET_ENTITY_MODEL, 0, vehicle), &vehicle); }

void readNearby(const Trip& t, const Pos& at) {
    g_nearby = {{t.vehicle, at}};
    alignas(16) uint64_t out[8] = {};
    struct {
        uint64_t unknown;
        uint32_t count, most, size, more[5];
        Vehicle is[32];
    } list;
    if (!call(GET_PED_NEARBY_VEHICLES, t.ped, reinterpret_cast<uint64_t>(out)) || !copyMemory(out[0], &list, sizeof list)) return;
    Pos p;
    for (uint32_t i = 0; i < std::min<uint32_t>(list.count, std::size(list.is)); i++)
        if (list.is[i] != t.vehicle && exists(list.is[i]) && coords(list.is[i], &p)) g_nearby.push_back({list.is[i], p});
}

// The vehicle that the game names, at a place where its own list has one: that is a moment behind for one that drives.
const Nearby* namedAt(double x, double y, double speed) {
    const auto n = std::find_if(g_nearby.begin(), g_nearby.end(), [&](const Nearby& n) { return std::hypot(n.at.x - x, n.at.y - y) < 2 + 0.06 * speed; });
    return n == g_nearby.end() ? nullptr : &*n;
}

// Whether the game's list of all vehicles could be read. It isn't believed when the player's own car isn't in it, where that is.
bool readEveryone(const Vehicle& mine) {
    static int wrong = 0;
    static bool told[2] = {};
    if (!knownGame()) return false;
    const bool read = g_everyone.look(g_clock, knownGame(), copyMemory);
    const auto& all = g_everyone.vehicles;
    if (read && all.empty()) return false;  // none has been there for long enough yet
    const bool good = std::any_of(all.begin(), all.end(), [&](const all_vehicles::Vehicle& v) {
        const Nearby* n = namedAt(v.x, v.y, std::hypot(v.vx, v.vy));
        return n && n->vehicle == mine;
    });
    wrong = good ? 0 : wrong + 1;
    if ((good || wrong == 5) && !told[good]) {
        told[good] = true;
        log(good ? "vehicles far ahead: the game's own list has %d" : "vehicles far ahead can't be seen: the game's own list of %d is something else here", int(all.size()));
    }
    return good;
}

// How high the road is by a point, where the GPS line says so; NAN elsewhere.
double roadHeight(double x, double y) {
    double best = 30, z = NAN;
    if (g_routeZ.size() != g_route.size()) return z;
    for (size_t i = 0; i + 1 < g_route.size(); i++) {
        const Vec a = g_route[i], b = g_route[i + 1];
        const double dx = b.x - a.x, dy = b.y - a.y, l2 = dx * dx + dy * dy;
        if (l2 < 1e-4 || std::fabs(a.x - x) + std::fabs(a.y - y) > 400) continue;
        const double k = std::fmax(0, std::fmin(1, ((x - a.x) * dx + (y - a.y) * dy) / l2)), d = std::hypot(a.x + dx * k - x, a.y + dy * k - y);
        if (d < best) best = d, z = g_routeZ[i] + (g_routeZ[i + 1] - g_routeZ[i]) * k;
    }
    return z;
}

constexpr double kFarthest = 600, kFarBehind = 150;  // m

void lookAround(const Trip& t, const Pos& at) {
    g_lookedAround = g_clock;
    g_others.clear();
    const Vector3 f = get<Vector3>(GET_ENTITY_FORWARD_VECTOR, Vector3(), t.vehicle);
    const double ownRoad = roadHeight(at.x, at.y);
    // Near enough, and on this level: not on a bridge over this road. A hill is no reason to leave one out.
    const auto matters = [&](const Pos& p) {
        const double away = flatDist(p, at), ahead = (p.x - at.x) * f.x + (p.y - at.y) * f.y;
        if (away > kFarthest || (away > kFarBehind && ahead < 0)) return false;
        const double road = roadHeight(p.x, p.y);
        if (std::isfinite(road) && std::isfinite(ownRoad)) return std::fabs(p.z - road - (at.z - ownRoad)) < 4.5 + 0.01 * away;
        return std::fabs(p.z - at.z - f.z * ahead) < 6 + 0.05 * away;
    };
    const auto toward = [](Vec way, double least) { return gps::length(way) > least ? way * (1 / gps::length(way)) : Vec(); };

    readNearby(t, at);
    for (const Nearby& n : g_nearby) {
        if (n.vehicle == t.vehicle || !matters(n.at)) continue;
        const Vector3 v = get<Vector3>(GET_ENTITY_VELOCITY, Vector3(), n.vehicle, 0), nose = get<Vector3>(GET_ENTITY_FORWARD_VECTOR, Vector3(), n.vehicle);
        const Size size = sizeOf(n.vehicle);
        g_others.push_back({{n.at.x, n.at.y}, {v.x, v.y}, toward({nose.x, nose.y}, 0.2), size.length, size.width});
    }
    if (!readEveryone(t.vehicle)) return;
    for (const all_vehicles::Vehicle& v : g_everyone.vehicles) {
        const Vec velocity = {v.vx, v.vy};
        if (!matters({v.x, v.y, v.z}) || namedAt(v.x, v.y, gps::length(velocity))) continue;
        const Size size = sizeOf(peek<uint64_t>(v.model + all_vehicles::kModelKey));
        g_others.push_back({{v.x, v.y}, velocity, toward(velocity, 1), size.length, size.width});
    }
}

// Looks along a line. Unknown when the game has no result left for it: it keeps ten at a time, for all scripts together.
enum class Ray { Unknown, Free, Hit };
struct Struck {
    Pos at;
    Entity what;  // a vehicle, a person or an object; none for what belongs to the map
    bool upright = false;  // a side of something, and not the ground, which faces up
};

Ray look(const Entity& without, const Pos& from, const Pos& to, Struck* struck) {
    if (!there(START_SHAPE_TEST_LOS_PROBE) || !there(GET_SHAPE_TEST_RESULT)) return Ray::Unknown;
    const int test = invoke<int>(START_SHAPE_TEST_LOS_PROBE.id, vec(from.x, from.y, from.z), vec(to.x, to.y, to.z), -1, without, 7);
    if (test <= 0) return Ray::Unknown;
    alignas(16) uint64_t hit[2] = {}, what[2] = {};
    alignas(16) float end[4] = {}, normal[4] = {};
    const int status = invoke<int>(GET_SHAPE_TEST_RESULT.id, test, reinterpret_cast<uint64_t>(hit), reinterpret_cast<uint64_t>(end),
                                   reinterpret_cast<uint64_t>(normal), reinterpret_cast<uint64_t>(what), TRUE);
    if (status != 2) return Ray::Unknown;
    if (!(hit[0] & 0xFF)) return Ray::Free;
    struck->at = {end[0], end[1], end[2]}, struck->upright = std::fabs(normal[2]) < 0.7;
    static_assert(sizeof(Entity) == sizeof what);
    memcpy(static_cast<void*>(&struck->what), what, sizeof what);
    return Ray::Hit;
}

// Whether something stands between two points: a pole, a wall, a tree, a vehicle or a person. The ground itself, which faces up, doesn't count.
bool inBetween(const Vehicle& mine, const Pos& from, const Pos& to) {
    Struck struck;
    return look(mine, from, to, &struck) == Ray::Hit && struck.upright;
}

// A cone or a plastic post: the car drives over it.
bool givesWay(const Entity& object) {
    const uint64_t model = get<uint64_t>(GET_ENTITY_MODEL, 0, object);
    if (!model || !call(GET_MODEL_DIMENSIONS, model, g_out1.cell(), g_out2.cell())) return false;
    const double x = g_out2.v[0] - g_out1.v[0], y = g_out2.v[1] - g_out1.v[1], z = g_out2.v[2] - g_out1.v[2];
    return x > 0 && y > 0 && z > 0 && x < kSmall && y < kSmall && z < kLow;
}

// Whether a place is inside one of the other vehicles. The game doesn't say so by itself for those far away: it names only the ones around the player, and a
// ray that meets another one meets something without a name.
bool insideOther(const Pos& p) {
    const double late = g_clock - g_lookedAround;
    if (late > 1) return false;
    for (const gps::Other& o : g_others) {
        const Vec to = Vec{p.x, p.y} - (o.at + o.velocity * late);
        if (std::fabs(to.x) + std::fabs(to.y) > 25) continue;
        const Vec nose = gps::length(o.nose) > 0 ? o.nose : Vec{1, 0};
        const double wide = (gps::length(o.nose) > 0 ? o.width : o.length) / 2 + 0.35;
        if (std::fabs(gps::dot(to, nose)) < o.length / 2 + 0.6 && std::fabs(gps::dot(to, gps::leftOf(nose))) < wide) return true;
    }
    return false;
}

const char* g_solidWas = "";  // for the log: what solidBetween found last

// The same as inBetween, but only for what stays where it is and stops a car: no vehicles, which traffic.h is for, nor who sits in them, no people, and
// nothing that gives way. It looks on behind those. `at`: where that is; `people`: those on foot count as well.
bool solidBetween(const Vehicle& mine, Pos from, const Pos& to, Pos* at = nullptr, bool people = false) {
    Entity without = mine;
    for (int i = 0; i < 6; i++) {
        Struck struck;
        if (look(without, from, to, &struck) != Ray::Hit || !struck.upright) return false;
        const bool named = exists(struck.what), person = named && is(IS_ENTITY_A_PED, struck.what), inside = insideOther(struck.at);
        const bool passes = inside || (named && (is(IS_ENTITY_A_VEHICLE, struck.what) || (person && (!people || exists(get<Entity>(GET_VEHICLE_PED_IS_USING, Entity(), struck.what, FALSE)))) || givesWay(struck.what)));
        if (!passes) {
            if (at) *at = struck.at;
            g_solidWas = person ? "a person" : named ? "an object" : struck.what.valid() ? "something that the game doesn't name" : "a part of the map";
            return true;
        }
        if (named) without = struck.what;
        from = struck.at;
        const double left = std::hypot(to.x - from.x, to.y - from.y);
        for (double gone = 0.4; insideOther(from); gone += 0.4) {  // on from behind that vehicle
            if (gone >= left) return false;
            const double k = gone / left;
            from = {struck.at.x + (to.x - struck.at.x) * k, struck.at.y + (to.y - struck.at.y) * k, struck.at.z + (to.z - struck.at.z) * k};
        }
    }
    return false;
}

Vec facing(const Vehicle& v) {
    const Vector3 f = get<Vector3>(GET_ENTITY_FORWARD_VECTOR, Vector3(), v);
    return {f.x, f.y};
}

// The GPS line on the map. The slot that holds the waypoint's isn't documented: it is the one that ends nearest to it.
std::vector<Vec> findRoute(const Pos& wp, const Pos& at, int* used, double* best, std::vector<double>* heights = nullptr) {
    std::vector<Vec> route;
    *best = 1e9;
    *used = -1;
    for (int slot = 0; slot < 3; slot++) {
        const int count = std::min(get<int>(GET_POINTS_COUNT_OF_ROUTE_IN_GPS_SLOT, 0, slot), kRoutePoints);
        std::vector<Vec> points;
        std::vector<double> zs;
        for (int i = 0; i < count; i++) {
            alignas(16) int index[4] = {i};
            if (!is(GET_POINT_OF_ROUTE_IN_GPS_SLOT, slot, reinterpret_cast<uint64_t>(index), g_out1.cell()) || !sane(g_out1.v[0]) ||
                !sane(g_out1.v[1]) || (g_out1.v[0] == 0 && g_out1.v[1] == 0))
                break;
            points.push_back({g_out1.v[0], g_out1.v[1]});
            zs.push_back(sane(g_out1.v[2]) ? g_out1.v[2] : 0);
        }
        if (points.size() < 2) continue;
        const auto toWaypoint = [&](const Vec& p) { return std::hypot(p.x - wp.x, p.y - wp.y); };
        if (toWaypoint(points.front()) < toWaypoint(points.back())) std::reverse(points.begin(), points.end()), std::reverse(zs.begin(), zs.end());
        gps::Path path;
        const double end = toWaypoint(points.back());
        if (end >= *best || !gps::along(points, {at.x, at.y}, &path)) continue;
        *best = end, *used = slot;
        route = std::move(points);
        if (heights) *heights = std::move(zs);
    }
    return route;
}

void readRoute(const Trip& t, const Pos& at) {
    if (g_clock < g_nextRoute) return;
    g_nextRoute = g_clock + kRouteEvery;
    const bool had = !g_route.empty();
    double best = 0;
    int used = 0;
    g_route = findRoute(t.wp, at, &used, &best, &g_routeZ);
    // The heights are only used when they fit the car's own, on the line. Off it the game soon makes a new one, from where the car is.
    gps::Place here;
    static bool toldHeights = false;
    if (gps::place(g_route, {at.x, at.y}, facing(t.vehicle), &here) && std::fabs(here.side) < kOnLine) {
        const double z = roadHeight(at.x, at.y);
        g_heightsFit = std::isfinite(z) && std::fabs(z - at.z) < 4;
        if (!toldHeights) toldHeights = true, log(g_heightsFit ? "the GPS line has the road's height too" : "the GPS line's heights can't be used (%.0f, the car is at %.0f)", z, at.z);
    } else {
        g_nextRoute = g_clock + kRouteEvery / 4;
    }
    if (!g_heightsFit) g_routeZ.clear();
    static bool told = false;
    if (g_route.empty() ? had || !told : !had) {
        told = true;
        if (used < 0) log("the GPS line can't be read here, so Speed 4 goes no faster than %.0f km/h", kNoRouteCap * 3.6);
        else log("GPS line read from slot %d, %d points, ends %.0f m from the waypoint", used, int(g_route.size()), best);
    }
}

// Whether a road point's heading is that of a stretch of road, one way or the other.
bool sameRoad(double heading, const Vec& goes) { return std::fabs(gps::dot({-std::sin(heading), std::cos(heading)}, goes)) > 0.75; }

// Whether Speed 4's driver has shown that he finds his own way along a road, the last time it mattered, and how often it went wrong since then.
struct {
    bool works = false;
    int failed = 0;
} g_ownWay;

void ownWayWorks(bool works) {
    g_ownWay = {works, works ? 0 : g_ownWay.failed + 1};
    WritePrivateProfileStringA("AutoDriveUnlocked", "own_way_works", works ? "1" : "0", g_ini);
}

// On a road that goes on without a sharp turn, Speed 4 finds his own way along it, in any of its lanes. The GPS line only says where to: to a point
// of it far ahead, and long before he is there, as he would slow down for that, to the next one. For a turn he gets back to the line. So he never
// takes another road than the one that the plugin knows the bends of. `clear`: nobody is close ahead; `roadside`: he may leave the road just now. True
// when he has another point than before, or none any more.
bool guideOn(Trip& t, const Pos& at, double speed, bool clear, bool roadside) {
    const bool had = t.guided, whole = int(g_route.size()) < kRoutePoints;
    const auto failed = [&](const char* how) {
        log("%s: for the rest of this trip he follows the GPS line", how), ownWayWorks(false);
        return t.ownWay = t.guided = false, true;
    };
    if (had && clear && !g_ownWay.works && t.stuck.trying() && flatDist(at, t.guideFrom) < kGuideSpare) return failed("he doesn't get on with his own way");
    if (!g_set.ownWay || !t.ownWay || g_ownWay.failed >= kOwnWayFails || t.gpsLost || t.stuck.trying()) return t.guided = false, had;
    gps::Place here, there;
    const bool line = gps::place(g_route, {at.x, at.y}, facing(t.vehicle), &here);
    const double off = std::fabs(here.side);
    const bool onRoad = line && !here.wrongWay && (off < kByLine || (off < kGuideOff && (roadside || is(IS_POINT_ON_ROAD, vec(at.x, at.y, at.z), t.vehicle))));
    if (!had || onRoad || g_route.empty()) t.onRoad = g_clock;
    if (g_clock - t.onRoad > kOffRoadFor) return failed("his own way led off the road");
    if (had && onRoad && !g_ownWay.works) {
        const Vec from{t.guideFrom.x, t.guideFrom.y}, to = Vec{t.guide.x, t.guide.y} - from;
        if (std::fabs(gps::dot(gps::leftOf(to), Vec{at.x, at.y} - from)) > kGuideProves * gps::length(to)) ownWayWorks(true), log("his own way goes along the road");
    }
    double left = 0;  // m to the point he has; the end of the line is as good as any
    if (had && !line) {
        left = flatDist(t.guide, at);
    } else if (had && gps::place(g_route, {t.guide.x, t.guide.y}, {}, &there) && std::fabs(there.side) < kGuideOff) {
        left = there.along - here.along, t.guideLeast = std::fmin(t.guideLeast, left);
        if (left > t.guideLeast + kGuideAstray) return failed("his own way led somewhere else");
        if (whole && there.along > gps::lengthOf(g_route) - kArrive[kCar]) left = 1e9;
    }
    const double late = kGuideLate * speed + kGuideSpare, soon = kGuideSoon * speed + kGuideSpare, least = std::fmax(left, late) + kGuideGains;
    if (left > (clear ? soon : late) || (g_clock < t.nextGuide && (left > late || !had))) return false;
    if (!had && (here.wrongWay || off > kOnLine || speed < kWaits)) return false;  // the line gets him onto the road, and going
    t.nextGuide = g_clock + kGuideEvery;
    gps::Path way;
    gps::along(g_route, {at.x, at.y}, &way, facing(t.vehicle), kGuideFar);
    const double most = std::fmin(g_ownWay.works ? kGuideFar : speed < kGuideSlow ? kGuideFirst : 0, gps::untilTurn(way));
    for (double ahead = most; line && ahead > least; ahead -= ahead > 1000 ? 2 * kGuideStep : kGuideStep) {
        double along = here.along + ahead, heading = 0;
        Vec goes;
        Pos road;
        const Vec p = gps::pointAfter(g_route, &along, &goes);
        if (!whole && along < here.along + least) break;  // as far as the line was read
        const double z = roadHeight(p.x, p.y), otherZ = std::isfinite(z) ? z : at.z;
        // The game doesn't know its roads any further than it has loaded them. And it has to be this road, not one that crosses it, on a bridge or not.
        if (!roadNear({p.x, p.y, otherZ}, kGuideStep, otherZ, &road, &heading) || !sameRoad(heading, goes)) continue;
        if (!gps::place(g_route, {road.x, road.y}, {}, &there) || std::fabs(there.side) > kGuideOnRoad) continue;
        if (std::fabs(road.z - roadHeight(road.x, road.y)) > 4) continue;
        t.guide = road, t.guideFrom = at, t.guideLeast = there.along - here.along;
        log("the next point on his way is %.0f m ahead", t.guideLeast);
        return t.guided = true;
    }
    if (left > late) return false;
    static bool told = false;
    if (line && most > least && !told) told = true, log("the game knows no road point far enough ahead on the GPS line, so he follows the line for now");
    t.guided = false;
    return had;
}

// m free behind the car, up to 12.
double roomBehind(const Trip& t, const Pos& at) {
    lookAround(t, at);
    const Vec way = facing(t.vehicle);
    const Size size = sizeOf(t.vehicle);
    double room = 12;
    for (const gps::Other& o : g_others) {
        const Vec to = o.at - Vec{at.x, at.y};
        const double behind = -gps::dot(to, way);
        if (behind > 1 && std::fabs(gps::dot(to, gps::leftOf(way))) < (o.width + size.width) / 2 + 0.3) room = std::fmin(room, behind - (o.length + size.length) / 2);
    }
    return room;
}

// Who stands right in front of the car: somebody who may drive on, or a vehicle without a driver.
enum class Front { Nobody, Somebody, Parked };

Front inFront(const Trip& t, const Pos& at, double reach = 2.2) {
    if (g_clock - g_lookedAround > 0.3) lookAround(t, at);
    const Vec way = facing(t.vehicle);
    Front front = Front::Nobody;
    for (const Nearby& n : g_nearby) {
        if (n.vehicle == t.vehicle || std::fabs(n.at.z - at.z) > 3) continue;
        const Vec to = {n.at.x - at.x, n.at.y - at.y};
        const double ahead = gps::dot(to, way);
        if (ahead < 1 || ahead > 14 || std::fabs(gps::dot(to, gps::leftOf(way))) > reach || speedOf(n.vehicle) > 3) continue;
        if (exists(get<Entity>(GET_PED_IN_VEHICLE_SEAT, Entity(), n.vehicle, -1))) return Front::Somebody;
        front = Front::Parked;
    }
    return front;
}

// The way ahead as the GPS line has it, or straight on when the car isn't on that.
gps::Path wayAhead(const Vehicle& vehicle, const Pos& at, bool* onLine = nullptr) {
    const Vec me = {at.x, at.y}, nose = facing(vehicle);
    gps::Path path;
    const bool on = gps::along(g_route, me, &path, nose);
    if (onLine) *onLine = on;
    return on ? path : gps::straight(me, nose);
}

// What is beside the car's lane: a drop or water, something to run into, or room for it.
enum class Beside { Drop, Solid, Room };

struct Lane {
    const Vehicle& vehicle;
    const Pos& at;
    const gps::Path& path;
    bool solidOnly = false;  // cars and people beside the lane don't count: they are looked at by themselves
    double climbs = get<Vector3>(GET_ENTITY_FORWARD_VECTOR, Vector3(), vehicle).z, road = roadHeight(at.x, at.y);

    // The ground `ahead` m further on and `left` m beside the lane. `bumper`: that place, as high as a bumper.
    Beside ground(double ahead, double left, Pos* bumper) const {
        const size_t i = std::min(size_t((gps::kBehind + ahead) / gps::kStep), path.p.size() - 1);
        const Vec p = path.p[i] + gps::leftOf(path.tangent(i)) * (path.side + left);
        const double there = roadHeight(p.x, p.y), expected = at.z + (std::isfinite(there) && std::isfinite(road) ? there - road : climbs * ahead);
        double z = 0;
        if (!loadedGround(p.x, p.y, expected + 2, &z) || z < expected - 2 || underWater(p.x, p.y, z)) return Beside::Drop;
        *bumper = {p.x, p.y, z + kBumper};
        return z > expected + 0.8 ? Beside::Solid : Beside::Room;
    }

    // And whether the car could move over to there: nothing stands between that and the lane.
    Beside beside(double ahead, double left, Pos* bumper) const {
        Pos lane;
        const Beside is = ground(ahead, left, bumper);
        if (is != Beside::Room || ground(ahead, 0, &lane) != Beside::Room) return is;
        const double edge = 1 + kHalfCar / std::fabs(left);
        const Pos end = {lane.x + (bumper->x - lane.x) * edge, lane.y + (bumper->y - lane.y) * edge, bumper->z};
        return (solidOnly ? solidBetween(vehicle, lane, end) : inBetween(vehicle, lane, end)) ? Beside::Solid : is;
    }
};

// Whether he may use the roadside of the next stretch: a drop on one of its sides, something to run into on both, or room.
Beside besideTheRoad(const Trip& t, const Pos& at) {
    const gps::Path path = wayAhead(t.vehicle, at);
    const Lane lane{t.vehicle, at, path};
    const double end = std::fmin(kBesideFor, double(path.p.size() - 1) * gps::kStep - gps::kBehind);
    bool room = false;
    for (const double left : {-kBesideRoad, kBesideRoad}) {
        bool open = true;
        Pos last, here;
        for (double ahead = 8; ahead <= end; ahead += 7.5, last = here) {
            const Beside is = lane.beside(ahead, left, &here);
            if (is == Beside::Drop) return is;
            if (is == Beside::Solid || (ahead > 8 && inBetween(t.vehicle, last, here))) open = false;
        }
        room |= open;
    }
    return room ? Beside::Room : Beside::Solid;
}

// How far the car could move over to each side, up to two lanes, and how much of that is road. It has to stay that way for the next second and a half:
// a gap in a median is no lane. `shut`: something solid is close on both sides right now, as between the booths of a toll plaza.
traffic::Room roomBeside(const Lane& lane, double speed, bool* shut) {
    const auto isRoad = [&](const Pos& bumper) { return is(IS_POINT_ON_ROAD, vec(bumper.x, bumper.y, bumper.z - kBumper), lane.vehicle); };
    const double second = std::clamp(speed, 15., 60.);
    traffic::Room room;
    for (const int side : {0, 1}) room.free[side] = room.road[side] = 2 * traffic::kLane;
    *shut = true;
    bool first = true;
    for (const double ahead : {5., 0.5 * second, second, 1.5 * second}) {
        Pos own, there;
        // Where the game doesn't know its own ground there, or that this is a road, neither says anything about what is beside it.
        const bool known = lane.ground(ahead, 0, &own) == Beside::Room, road = known && isRoad(own);
        for (const int side : {0, 1}) {
            double free = 0, paved = 0;
            for (const double over : {traffic::kLane, 2 * traffic::kLane}) {
                if (known && lane.beside(ahead, side ? -over : over, &there) != Beside::Room) break;
                if (paved == free && (!road || isRoad(there))) paved = over;
                free = over;
            }
            if (first && (!known || free > 0)) *shut = false;
            room.free[side] = std::fmin(room.free[side], free), room.road[side] = std::fmin(room.road[side], paved);
        }
        first = false;
    }
    return room;
}

// How far ahead of the car's nose something solid stands in its way, m; -1 when nothing is seen there. The way is the road's, as far beside the GPS line
// as the car is now, and as wide as the car. Further off only its middle counts, as nobody drives that straight. `graze`: only a corner of the car would
// touch it, and a small turn is enough to get by.
double solidAhead(const Vehicle& vehicle, const Pos& at, const gps::Path& path, bool line, const traffic::Mine& me, bool* graze) {
    *graze = false;
    const double reach = line ? std::clamp(kSolidLeast / 2 + kSolidFor * me.speed, kSolidLeast, kSolidMost) : kSolidNoLine;
    const double climbs = get<Vector3>(GET_ENTITY_FORWARD_VECTOR, Vector3(), vehicle).z;
    double z = 0;
    if (!loadedGround(at.x, at.y, at.z + 1, &z)) return -1;
    double road = roadHeight(at.x, at.y);
    const size_t first = size_t(gps::kBehind / gps::kStep);
    if (first >= path.p.size()) return -1;
    const Vec begins = path.tangent(first);
    Pos last[3];
    bool had = false;
    for (double ahead = 5, before = 0; ahead <= reach; before = ahead, ahead += kSolidStep) {
        const size_t i = first + size_t(ahead / gps::kStep + 0.5);
        if (i + 1 >= path.p.size()) break;
        const Vec goes = path.tangent(i), left = gps::leftOf(goes);
        if (gps::dot(goes, begins) < std::cos(kSolidTurns)) break;
        const Vec p = path.p[i] + left * (me.side + traffic::moves(me.across, std::min(kSolidDrifts, ahead / std::max(me.speed, 1.))));
        const double there = roadHeight(p.x, p.y), expected = z + (std::isfinite(there) && std::isfinite(road) ? there - road : climbs * (ahead - before));
        if (!loadedGround(p.x, p.y, expected + 2, &z) || z < expected - 2) break;  // the game hasn't loaded it, or there is no ground
        road = there;
        const double half = me.width / 2 * (1 - 0.6 * std::clamp((ahead - 50) / 100, 0., 1.));
        double nearest = 1e9;
        bool middle = false;
        for (const int side : {0, 1, 2}) {
            const Vec e = p + left * ((side - 1) * half);
            const Pos now = {e.x, e.y, z + kBumper};
            Pos hit;
            if (had && solidBetween(vehicle, last[side], now, &hit)) nearest = std::fmin(nearest, before + std::fmin(flatDist(last[side], hit), ahead - before)), middle |= side == 1;
            last[side] = now;
        }
        if (nearest < 1e9) return *graze = !middle, std::fmax(nearest - me.length / 2, 0);
        had = true;
    }
    return -1;
}

// Whether the car has left the road: the game knows the road here, and the car isn't on it.
bool besideRoad(const Vehicle& vehicle, const Pos& at, const gps::Path& path, bool line) {
    const size_t here = size_t(gps::kBehind / gps::kStep);
    if (!line || here >= path.p.size()) return false;
    return is(IS_POINT_ON_ROAD, vec(path.p[here].x, path.p[here].y, at.z), vehicle) && !is(IS_POINT_ON_ROAD, vec(at.x, at.y, at.z), vehicle);
}

// Whether the car can run wide in a bend, by a lane to the left (`over` above 0) or to the right, for the next second and a half.
bool roomToRunWide(const Lane& lane, double over) {
    Pos last, here;
    for (double ahead = 5; ahead < 25; ahead += 7, last = here)
        if (lane.beside(ahead, over, &here) != Beside::Room || (ahead > 5 && inBetween(lane.vehicle, last, here))) return false;
    return true;
}

bool gameAutoDrive() { return is(IS_PLAYER_IN_VEHICLE_USING_AUTO_DRIVE); }

int g_tasksGiven = 0;  // to the game's driver, so far

// ---- The wheel and the pedals of a car -----------------------------------------------------------------------------

// The ways there are to tell a car's wheel and pedals something. Which of them this game takes isn't known beforehand, so they are tried one after the other
// until the car does what it is told. All of them are the game's own ways in: nothing here pushes the car.
struct Controls {
    enum Way { kNone, kStraight, kNative, kNativeBrakes, kPad, kTaken, kOther, kWays };
    int way = kNone;
    double flip = 1;       // -1 where steering goes the other way round

    static const char* name(int way) {
        static const char* const names[] = {"none", "straight to the car's controls", "the native for a control, for one frame", "that one, and the native for the brakes", "as a controller's sticks",
                                            "the native, with the car's inputs taken over", "the native in its second mode"};
        return names[way];
    }

    // On every frame. False when that can't be done at all.
    bool tell(const Vehicle& v, const pilot::Pedals& p, bool handbrake) {
        const double steer = flip * p.steer;
        if (way == kStraight) {
            uint64_t cells[2];
            static_assert(sizeof(Vehicle) == sizeof cells);
            memcpy(cells, &v, sizeof cells);
            if (!direct.ready(knownGame(), copyMemory) || !direct.on(cells)) return false;
            constexpr int kFor = 100;  // ms: longer than a slow frame takes
            return direct.send(kSteering, float(steer), kFor) && direct.send(kThrottle, float(p.gas), kFor) && direct.send(kBrakes, float(p.brake), kFor) &&
                   direct.send(kHandbrakes, handbrake, kFor);
        }
        if (way == kPad) {
            if (!there(SET_CONTROL_VALUE_NEXT_FRAME)) return false;
            const auto press = [](Hash control, double value) { call(SET_CONTROL_VALUE_NEXT_FRAME, 0, control, float(value)); };
            press(control("INPUT_VEH_MOVE_LR"), -steer);  // to the right is positive there
            for (const Hash c : {control("INPUT_VEH_ACCELERATE"), control("INPUT_VEH_CAR_ACCELERATE")}) press(c, std::fmax(p.gas, 0));
            for (const Hash c : {control("INPUT_VEH_BRAKE"), control("INPUT_VEH_CAR_BRAKE")}) press(c, std::fmax(p.brake, -p.gas));
            press(control("INPUT_VEH_HANDBRAKE"), handbrake);
            return true;
        }
        if (!there(SET_VEHICLE_CONTROL_INPUT_FLOAT)) return false;
        if (way == kTaken) {
            if (!there(SET_VEHICLE_OVERRIDE_CONTROL_INPUTS)) return false;
            hold(kHeldInputs, true), call(SET_VEHICLE_OVERRIDE_CONTROL_INPUTS, v, TRUE);
        }
        const auto told = [&](uint64_t key, double value) { call(SET_VEHICLE_CONTROL_INPUT_FLOAT, v, key, float(value), way == kOther ? 1 : 0); };
        told(kSteering, steer), told(kThrottle, p.gas), told(kHandbrakes, handbrake);
        if (way != kNativeBrakes) return told(kBrakes, p.brake), true;
        if (!there(SET_VEHICLE_BRAKE)) return false;
        return hold(kHeldBrakes, true), call(SET_VEHICLE_BRAKE, v, float(p.brake));
    }

    void letGo(const Vehicle& v) {
        if ((g_held & kHeldInputs) && exists(v)) call(SET_VEHICLE_OVERRIDE_CONTROL_INPUTS, v, FALSE);
        if ((g_held & kHeldBrakes) && exists(v)) call(SET_VEHICLE_BRAKE, v, 0.f);
        hold(kHeldInputs | kHeldBrakes, false);
    }

    // How full a car's nitrous is, from 0 to 1, or -1 where the game's memory doesn't tell. It is only read.
    double nitrous(const Vehicle& v) {
        uint64_t cells[2];
        memcpy(cells, &v, sizeof cells);
        bool lit = false;
        if (!direct.ready(knownGame(), copyMemory) || !direct.on(cells)) return -1;
        const double full = direct.nitrous(&lit);
        // It has to say the same as the game's own native, or it isn't what it is taken for. The two may differ for a frame.
        wrong = full >= 0 && lit != is(IS_NITROUS_ACTIVE, v) ? wrong + 1 : 0;
        if (wrong > 10) lies = true;
        return lies ? -1 : full;
    }

    const char* why() const { return way == kStraight ? direct.why() : "the game doesn't have that native"; }

    // For the log: what is known of the straight way.
    void explain(const Vehicle& v) {
        uint64_t cells[2];
        memcpy(cells, &v, sizeof cells);
        char text[1500] = "";
        if (!direct.ready(knownGame(), copyMemory) || !direct.on(cells)) return log("  the car's controls can't be looked at: %s", direct.why());
        const int length = direct.dump(text, sizeof text);
        for (int i = 0; i < length; i += 300) log("  its controls: %.300s", text + i);
    }

private:
    car_inputs::Direct direct;
    int wrong = 0;
    bool lies = false;
} g_controls;

// ---- Speed 4's own driver ------------------------------------------------------------------------------------------

// Drives the car at Speed 4: the wheel, the gas and the brakes themselves. pilot.h decides where to and how fast; this is its eyes and hands in the game.
// The game's driver has nothing to do meanwhile: his task is taken from him, so that nobody else moves the controls. He gets one again at Speeds 1 to 3, and
// for the last leg off the road.
// Before the first time it finds out which way of telling the controls works. For that it waits for a straight and empty piece of road, up to where the game's
// driver takes the car, slowly. When none works it says so and doesn't drive.
struct OwnDriver {
    bool on = false;           // it drives right now
    const char* quits = nullptr;  // why there is no Speed 4
    const char* lost = nullptr;  // why it doesn't get any further
    bool owes = false;         // the game's driver needs his task back
    pilot::Plan plan;
    pilot::Hands hands;
    pilot::Pedals told;        // what the controls were told last
    pilot::Rescue rescue;

    int state() const { return on ? rescue.on ? 3 : astray ? 4 : 2 : probing ? 1 : 0; }
    // It has the car to itself at Speed 4, from now on or already.
    bool takes() const { return mine() && (g_controls.way || probing) && !failed; }
    // It still has to find out how, and the game's driver takes the car to a good place for that.
    bool tests() const { return mine() && !g_controls.way && !probing && !failed; }
    static constexpr double kTestSpeed = 60 / 3.6;
    static constexpr const char* kCantMove = "Speed 4: this mod can't move the wheel here. The log says why";

    // Ten times a second at Speed 4: looks around, and plans.
    void think(const Trip& t, const Pos& at, double speed) {
        if (t.vehicle != vehicle) getIn(t.vehicle);
        if (!mine()) return;
        if (failed) return void(quits = kCantMove);
        readPose(t.vehicle, at);
        lookAround(t, at);
        const Vec me{at.x, at.y}, nose = facing(t.vehicle);
        pilot::Line now;
        // It goes on straight behind its end, so that there is something to steer by up to there.
        std::vector<Vec> way = g_route;
        if (way.size() >= 2) {
            Vec last = way.back() - way[way.size() - 2];
            for (size_t i = way.size() - 2; i-- > 0 && gps::length(last) < 2;) last = way.back() - way[i];
            if (gps::length(last) > 0.1) way.push_back(way.back() + last * (60 / gps::length(last)));
        }
        now.set(way, me, nose, 420);
        if (now.length() < 24) now.set(way, me, {}, 420);  // it faces another way, and is some way off it
        const bool gps = now.length() >= 24 && !t.gpsLost;
        if (gps) byGps = now, lineSeen = gpsSeen = g_clock;
        if (astray) line = roadAhead(me, nose), astray = line.length() >= 24;
        if (!astray) turnsBack = false;
        if (!astray && !gps && on && g_clock >= nextStray) {
            // It is so far from the line by now that there is none.
            nextStray = g_clock + 0.5, side.begin(me, pose.v > 3 ? Vec{std::cos(pose.course), std::sin(pose.course)} : nose, groundBy(at), {t.wp.x, t.wp.y});
            const pilot::Line other = roadAhead(me, nose, 14);
            if (other.length() >= 36) line = other, goStray(0, 0, "no GPS line here");
        }
        if (astray && g_clock - gpsSeen > 60) astray = false, nextStray = g_clock + 60;  // there won't be one any more: it stops, and gives up
        if (astray) lineSeen = g_clock;
        else if (gps) {
            // The game's line jumps from lane to lane now and then. What is known beside it stays where it is.
            double s0 = 0, d0 = 0, s1 = 0, d1 = 0;
            if (line.length() >= 24 && oncoming < 1e8) line.find(me, &s0, &d0), now.find(me, &s1, &d1), oncoming += std::fabs(d1 - d0) < 8 ? d1 - d0 : 0;
            line = now;
        }
        else if (on && g_clock - lineSeen > 8) return void(lost = "the GPS line is gone");
        else if (!on && g_controls.way && g_clock - std::fmax(lineSeen, asked) > 3) return void(quits = "Speed 4 needs a GPS line to the waypoint");
        if (is(IS_NITROUS_ACTIVE, t.vehicle)) nitrousAt = g_clock;
        if (g_clock - lineSeen > 0.05) return;  // it stops until there is one again
        pilot::Me mine = lookFrom(at, nose);
        if (!g_controls.way || probing) return notGood = probing ? nullptr : badForTest(mine), findOut(t);
        if (!on) begin(t, mine.d);

        const auto think = [&] { return planOn(planner, mine, t); };
        plan = think();
        if (lookAlong(at)) plan = think();  // something new stands there
        if (otherRoad(t, at, nose, gps)) {
            mine = lookFrom(at, nose), plan = think();
            if (lookAlong(at)) plan = think();
        }
        hands.take(plan, line, g_clock);
        hurry.look(plan, mine.v, kFastestEvery);

        // Whether it has to be got out of somewhere first.
        const double d = mine.d;
        const Vec goes = line.goes(0), aim = line.at(std::fmin(std::fmax(9, std::fabs(d) * 0.8), line.length() - 4), 0) - me;
        trouble.now = g_clock, trouble.v = along(), trouble.d = d, trouble.ok = plan.ok;
        trouble.aside = std::atan2(gps::dot(gps::leftOf(goes), nose), gps::dot(goes, nose)), trouble.aim = std::atan2(gps::dot(gps::leftOf(nose), aim), gps::dot(nose, aim));
        trouble.waits = (!strcmp(plan.why, "car") || !strcmp(plan.why, "oncoming")) && !(pose.v < 1.5 && inFront(t, at, 3.4) == Front::Parked);  // even where that stands only half in its way
        bool car = false;
        trouble.patience = pose.v < 1.5 && freeSide(d) != 0 ? 3 : 9;  // with a free lane beside it nobody waits for long
        trouble.ahead = trouble.behind = 10;  // when it is faster nobody asks
        if (pose.v < 5) trouble.behind = freeAlong(at, nose * -1), trouble.ahead = freeAlong(at, nose, -0.1, &car);
        const double front = toOthers(nose), back = toOthers(nose * -1);
        if (front < trouble.ahead) trouble.ahead = front, car = true;
        trouble.behind = std::fmin(trouble.behind, back);
        // Whether there is room to steer past what it stands in front of. Behind a car it waits, as that will go on.
        const double aside2 = std::fabs(plan.to - d), circle = 1 / std::fmax(pilot::Hands::turnsBy(3) * hands.car.turning(3), 0.05);
        const bool close = (pose.v < 2.5 && trouble.ahead < 1.6 && plan.v[pilot::Plan::kTicks] > 2) || (pose.v < 3.5 && trouble.ahead < 9.5 && aside2 > 0.6 && trouble.ahead < 0.8 * std::sqrt(std::fmax(4 * circle * std::fmin(aside2, circle) - aside2 * aside2, 0)));
        trouble.tight = close && !car, holdsBack = close && car && trouble.ahead < 2;
        trouble.gets = plan.s[pilot::Plan::kTicks];
        // Its tail swings out to the side that the line isn't on.
        trouble.straight = false;
        if (const double tail = trouble.aim > 0 ? -1 : 1, edge = d + tail * hands.car.width / 2; pose.v < 5)
            for (size_t i = 0; i < 2 && i < slices.size(); i++) trouble.straight |= (slices[i].solid & pilot::cells(std::fmin(edge, edge + tail * 0.7), std::fmax(edge, edge + tail * 0.7))) != 0;
        // Between two parked cars, or a car and a wall.
        bool past = true;  // the way along the road is free from here
        for (const pilot::Other& o : others) past &= std::fabs(o.vs) > 2 || o.s < -1 || o.s > 12 || std::fabs(o.d - d) > (o.width + hands.car.width) / 2 + 0.2;
        if (pose.v > 4 || (past && trouble.ahead > 5)) trouble.between = 0;
        else if (!trouble.between && pose.v < 1.5 && trouble.ahead < 5.5 && trouble.behind < 5.5) trouble.between = freeSide(d);
        trouble.comes = comesFromBehind(nose), trouble.passes = passesBy();
        const bool was = rescue.on;
        if (rescue.wanted(trouble) && !was && notes++ < 300)
            log("own driver has to get out of something at %.0f, %.0f, %.0f: %.1f m beside the line, %.0f degrees off its way, %.0f m free ahead and %.0f behind, kept by %s", at.x, at.y, at.z, d,
                trouble.aside * 180 / kPi, trouble.ahead, trouble.behind, *plan.why ? plan.why : "nothing"), explainWay();
        if (was && !rescue.on && notes++ < 300) log("own driver is back on its way");
        metres += speed * kFastestEvery;
        if (flatDist(at, anchor) > 15) anchor = at, anchored = g_clock;
        if (g_clock - anchored > 40) lost = "it got nowhere";
        if (g_clock > nextSave) save();
    }

    // Everything that a plan on `line` needs: what stands along it, and who drives there.
    pilot::Me lookFrom(const Pos& at, Vec) {
        scan(at);
        double s = 0, d = 0;
        line.find({at.x, at.y}, &s, &d);
        const Vec goes = line.goes(0), moves{std::cos(pose.course), std::sin(pose.course)};
        const double v = std::fmax(along(), 0);
        pilot::Me mine{d, gps::dot(gps::leftOf(goes), moves) * v, v, hands.car.length, hands.car.width};
        seeOthers(mine);
        return mine;
    }
    pilot::Plan planOn(pilot::Planner& by, const pilot::Me& mine, const Trip& t) {
        // Along a road that it didn't mean to take it isn't in such a hurry, as the new way may turn off soon.
        const bool slow = tries || (astray && g_clock - strayedAt > 2);
        if (turnsBack && !tries) return by.plan(hands.car, line, slices, others, mine, known, oncoming, 0, std::fmax(mine.v - 2.5, 1), hurry.is);
        return by.plan(hands.car, line, slices, others, mine, known, oncoming, slow ? 0 : t.roadLeft - 14, slow ? std::fmax(kStrayV, mine.v - 1) : 4, hurry.is);
    }

    // ---- When it is on another road than the GPS line ----

    bool astray = false;  // it follows the road that it is on, and not the GPS line

    // Whether it changes from the one to the other now. It leaves the GPS line where that can't be reached any more: behind the barrier of an exit ramp, or past
    // a turn that it missed. Backing up on a road costs more than going on until the game has a new way from there, as a driver would.
    bool otherRoad(const Trip& t, const Pos& at, Vec nose, bool gps) {
        const Vec me{at.x, at.y};
        const auto endOf = [](const pilot::Plan& p) { return p.s[pilot::Plan::kTicks]; };
        // A plan along the other line, as if it had changed already.
        const auto test = [&](const pilot::Line& to, pilot::Plan* is, pilot::Me* mine) {
            line = to, tries = true, oncoming = 1e9;
            *mine = lookFrom(at, nose), *is = planOn(trial, *mine, t), tries = false, trial.forget();
        };
        double s = 0, d = 0;
        if (gps) byGps.find(me, &s, &d);
        const Vec goes = gps ? byGps.goes(0) : nose;
        const double aside = std::fabs(std::atan2(gps::dot(gps::leftOf(goes), nose), gps::dot(goes, nose)));
        const pilot::Line was = line;
        const double wasOncoming = oncoming, wasSeen = oncomingSeen;
        pilot::Plan is;
        pilot::Me mine;
        if (!astray) {
            const bool blocked = !plan.ok || (plan.v[pilot::Plan::kTicks] < 7 && (!strcmp(plan.why, "solid") || !strcmp(plan.why, "narrow") || !*plan.why));
            // Or it is much too fast for a turn that the line takes, as that was only just put there.
            const auto tooFast = [&](const pilot::Line& way) {
                for (double ahead = 6; ahead < std::fmin(130, way.length()); ahead += 6)
                    if (pose.v * pose.v > 1.6 * hands.car.holds / std::fmax(std::fabs(way.bend(ahead)), 1e-4) + 1.7 * hands.car.brakes * ahead) return true;
                return false;
            };
            const bool late = gps && pose.v > 12 && tooFast(byGps);
            const bool off = late || std::fabs(d) > 14 || (aside > 1.1 && (aside < 2 || pose.v > 8)), waits = pose.v < 3 && !strcmp(plan.why, "car"), wants = gps && ((blocked && std::fabs(d) > 4) || off || waits);
            wantsFor = wants ? wantsFor + kFastestEvery : 0;
            if (wantsFor < (waits ? 1.2 : 0.25) || g_clock < nextStray) return false;
            nextStray = g_clock + 0.4;
            side.begin(me, pose.v > 3 ? Vec{std::cos(pose.course), std::sin(pose.course)} : nose, groundBy(at), {t.wp.x, t.wp.y});
            const pilot::Line other = roadAhead(me, nose, 14);
            if (other.length() < 36 || (late && tooFast(other))) return false;
            test(other, &is, &mine);
            // From a stand it may take a moment until there is a way out; at speed the other road has to be better right away.
            if ((is.ok && endOf(is) > endOf(plan) + (waits ? 25 : 10)) || (off && pose.v > 3 && is.ok) || (rescue.on && is.ok && endOf(is) > endOf(plan) + 10)) {
                return goStray(d, aside, plan.ok ? "the other way is better" : "no way back to it"), true;
            }
            line = was, oncoming = wasOncoming, oncomingSeen = wasSeen;
            return lookFrom(at, nose), false;
        }
        // It took the road for going another way than it does: from the car once more.
        badFor = !plan.ok || (plan.v[pilot::Plan::kTicks] < 3 && strcmp(plan.why, "car") && strcmp(plan.why, "oncoming") && !side.ends) ? badFor + kFastestEvery : 0;
        if (badFor > 0.25) {
            badFor = -0.4;
            const side_road::Road old = side;
            side.begin(me, pose.v > 3 ? Vec{std::cos(pose.course), std::sin(pose.course)} : nose, groundBy(at), {t.wp.x, t.wp.y});
            const pilot::Line other = roadAhead(me, nose, 14);
            if (other.length() >= 36) {
                test(other, &is, &mine);
                if (is.ok && endOf(is) > endOf(plan) + 5) return planner.forget(), true;
                line = was, oncoming = wasOncoming, oncomingSeen = wasSeen, lookFrom(at, nose);
            }
            side = old;
        }
        const double left = side.ahead(me);
        const char* over = nullptr;
        if (side.ends && left < 14 + pose.v) over = "this road ends";
        if (g_clock - strayedAt > 90) over = "there was no new way for too long";
        // The new way leads back the way it came: then it has to turn round. It slows down in its lane for that, and the rest is what Rescue does.
        if (gps && g_clock - strayedAt > 1) backwards = aside > 2 && std::fabs(d) < 15 ? backwards + kFastestEvery : aside < 1.2 ? 0 : backwards;
        turnsBack = backwards > 2.5;
        if (turnsBack && gps && pose.v < 3.5) over = "the way goes back";
        if (over) {
            astray = turnsBack = false, nextStray = g_clock + 25, planner.forget();
            if (gps) line = byGps, oncoming = 1e9;
            if (notes++ < 300) log("own driver: %s after %.0f s and %.0f m, so it gets back to the GPS line, which is %.0f m beside it", over, g_clock - strayedAt, metres - strayFrom, d);
            return gps;
        }
        if (!gps || turnsBack || std::fabs(d) > 6 || aside > 0.6 || g_clock < nextTest) return goodFor = std::fabs(d) > 6 || !gps ? 0 : goodFor, false;
        nextTest = g_clock + 0.15;
        test(byGps, &is, &mine);
        goodFor = is.ok && endOf(is) > 0.8 * endOf(plan) - 3 ? goodFor + 0.2 : 0;
        if (goodFor >= 0.6) {
            astray = false, wantsFor = 0, nextStray = g_clock + 1, planner.forget();
            if (notes++ < 300) log("own driver: back on the GPS line after %.0f s and %.0f m", g_clock - strayedAt, metres - strayFrom);
            return true;
        }
        line = was, oncoming = wasOncoming, oncomingSeen = wasSeen;
        return lookFrom(at, nose), false;
    }

    void goStray(double d, double aside, const char* why) {
        astray = true, strayedAt = g_clock, strayFrom = metres, goodFor = backwards = 0, turnsBack = false, oncoming = 1e9, planner.forget(), rescue.forget(g_clock);
        if (notes++ < 300) log("own driver: off the GPS line's road, %.1f m beside it and %.0f degrees off its way (%s), so it goes on along this one until there is a new way", d, aside * 180 / kPi, why);
    }

    static double groundBy(const Pos& at) { double z = 0; return loadedGround(at.x, at.y, at.z + 1, &z) ? z : at.z - 0.5; }

    // The line along the road that it is on.
    pilot::Line roadAhead(Vec me, Vec nose, int steps = 5) {
        const side_road::Eyes eyes{
            [](Vec p, double about, double* z) { return loadedGround(p.x, p.y, about + 2, z) && *z > about - 1.8 && !underWater(p.x, p.y, *z); },
            [this](Vec p, double z) { return is(IS_POINT_ON_ROAD, vec(p.x, p.y, z), vehicle); },
            [this](Vec a, double za, Vec b, double zb) { return solidBetween(vehicle, {a.x, a.y, za + kBumper + 0.1}, {b.x, b.y, zb + kBumper + 0.1}); }};
        side.look(eyes, me, steps);
        pilot::Line line;
        line.set(side.p, me, pose.v > 3 ? Vec{std::cos(pose.course), std::sin(pose.course)} : nose, side_road::kSees);
        return line;
    }

    // On which side of the car there is room for it: 1 for the left, -1 for the right, and 0 for none.
    double freeSide(double d) const {
        for (const double side : {d <= 0.5 ? 1. : -1., d <= 0.5 ? -1. : 1.}) {
            const double to = d + side * 3.2, half = hands.car.width / 2;
            bool free = true;
            for (size_t i = 0; i < 3 && i < slices.size(); i++) free &= !(slices[i].solid & pilot::cells(to - half, to + half));
            for (const pilot::Other& o : others) free &= std::fabs(o.vs) > 2 || o.s < -5 || o.s > 14 || std::fabs(o.d - to) > o.width / 2 + half + 0.1;
            if (free) return side;
        }
        return 0;
    }

    // m to the next other vehicle in front of the car or behind it.
    double toOthers(Vec way) const {
        double least = 99;
        for (const gps::Other& o : g_others) {
            const Vec to = o.at - pose.at, nose = gps::length(o.nose) > 0 ? o.nose : way;
            const double along = gps::dot(to, way), turned = std::fabs(gps::dot(nose, way)), across = std::sqrt(std::fmax(1 - turned * turned, 0));
            const double length = o.length * turned + o.width * across, width = o.width * turned + o.length * across;
            if (along > 0 && std::fabs(gps::dot(to, gps::leftOf(way))) < (width + hands.car.width) / 2 + 0.2) least = std::fmin(least, std::fmax(along - (length + hands.car.length) / 2, 0));
        }
        return least;
    }

    // s until somebody who comes from behind would be where the car backs up to; 0 when he is there.
    double comesFromBehind(Vec nose) const {
        double least = 99;
        for (const gps::Other& o : g_others) {
            const double v = gps::length(o.velocity);
            if (v < 1.5 || gps::dot(o.velocity, nose) < 0.5 * v) continue;
            // Where its own way passes the place that the car would back up to.
            const Vec to = pose.at - nose * (hands.car.length / 2 + 3) - o.at, goes = o.velocity * (1 / v);
            const double left = gps::dot(to, goes), beside = std::fabs(gps::dot(to, gps::leftOf(goes)));
            if (left < 0 || beside > (o.width + hands.car.width) / 2 + 0.7) continue;
            least = std::fmin(least, std::fmax(left - o.length / 2 - 3, 0) / v);
        }
        return least;
    }

    // s until somebody drives past within a car's turning circle.
    double passesBy() const {
        double least = 99;
        for (const gps::Other& o : g_others) {
            const Vec to = o.at - pose.at;
            const double v2 = gps::dot(o.velocity, o.velocity);
            if (v2 < 9) continue;
            const double when = -gps::dot(to, o.velocity) / v2;  // it is nearest then
            if (when > -0.3 && gps::length(to + o.velocity * when) < 9) least = std::fmin(least, std::fmax(when, 0));
        }
        return least;
    }

    // On every frame at Speed 4: the wheel and the pedals. `stop`: the trip is over, and it only has to come to a stop.
    void drive(const Trip& t, double dt, bool boosted, bool stop) {
        if (!on && !probing) return;
        Pos at;
        if (!coords(t.vehicle, &at)) return letGo("the car is gone");
        if (cleared != g_tasksGiven) cleared = g_tasksGiven, call(CLEAR_PED_TASKS, t.ped, FALSE, FALSE);
        readPose(t.vehicle, at);
        if (probing) return probe(at, dt);
        compare(dt);
        noteHit(at, dt);
        const bool odd = boosted || g_clock - hitAt < 1 || !onWheels();
        trouble.now = g_clock, trouble.v = along();
        bool holds = false;
        const bool blind = stop || !hands.has(g_clock);
        if (blind) told = {0, 0, stop ? 0.6 : 0.4}, holds = pose.v < 0.7;
        else if (rescue.on) told = rescue.look(trouble, dt);
        else if (along() < -0.5) told = {0, 0, 0.6};
        else if (trouble.tight || holdsBack) told = {0, 0, 0.4};
        else told = hands.look(pose, planner.grip, dt, odd || besideIt(at)), holds = pose.v < 0.7 && hands.wantsSpeed < 0.7;
        if (holds) told = {0, 0, 0.3};
        if (!g_controls.tell(vehicle, told, holds)) return blame("the controls can't be told anything", false);
        watchAnswers(dt, odd || blind);
        if (!stop) stopFrom = -1;
        else if (stopFrom < 0) stopFrom = g_clock, stopSpeed = pose.v;
    }
    bool stopsBadly(double speed) const { return stopFrom >= 0 && g_clock - stopFrom > 1.2 && speed > 3 && speed > stopSpeed - 2.5; }

    // When Speed 4 ends, or the trip.
    void letGo(const char* why) {
        g_controls.letGo(vehicle);
        if (!on && !probing) return;
        if (on && notes++ < 300) {
            log("own driver off after %.0f s and %.0f m, at %.0f km/h: %s", g_clock - since, metres, pose.v * 3.6, why);
            if (frames > 30) log("  the wheel read what it was told on %.0f%% of %d frames, the gas on %.0f%%, the brakes on %.0f%%", 100. * same[0] / frames, frames, 100. * same[1] / frames, 100. * same[2] / frames);
        }
        if (on) save();
        if (probing) g_controls.way = 0;
        on = probing = astray = turnsBack = holdsBack = false, wantsFor = badFor = goodFor = backwards = nextStray = 0, trouble.tight = false, trouble.between = 0, told = {}, owes = true, planner.forget(), rescue.forget(g_clock);
    }

    // Learns how a car handles from whoever drives it, when that isn't this driver: the player as well. On every frame.
    void watch(double dt) {
        if (on || probing || !g_set.learn) return;
        Ped ped;
        Vehicle v;
        if (driver(&ped, &v) || kindOf(v) != kCar) return feel.forget();
        if (v != vehicle) getIn(v);
        if (!isCar) return;
        Pos at;
        if (!coords(v, &at)) return;
        readPose(v, at);
        if (dt > 0 && (lastV - pose.v) / std::fmax(dt, 0.01) > 21) hitAt = g_clock;
        lastV = pose.v;
        // A controller's brake trigger pulls the gas below 0: that is the brake as long as the car goes ahead.
        double gas = readInput(v, kThrottle, 0), brake = readInput(v, kBrakes, 0);
        if (gas < 0 && along() > 2) brake = std::fmax(brake, -gas), gas = 0;
        const bool odd = g_clock - hitAt < 1 || along() < 0 || gas < 0 || readInput(v, kHandbrakes, 0) > 0.3 || is(IS_NITROUS_ACTIVE, v) || !onWheels() || besideIt(at);
        feel.watch(hands.car, {pose.v, pose.turns, std::remainder(pose.nose - pose.course, 2 * kPi), readInput(v, kSteering, 0), gas, brake, odd}, pilot::Hands::turnsBy(pose.v), dt);
        watched += pose.v * dt;
        if (g_clock > nextSave) save();
    }

    // A clear road ahead and the car straight on it: good for nitrous. Once lit it is held down as long as there is speed to gain and nothing to brake or to turn
    // hard for: a short press gains next to nothing.
    bool boosts() {
        const bool may = on && !rescue.on && plan.ok && told.brake < 0.02 && g_clock - hitAt > 1;
        // Only the next seconds count: further on it always slows down in its plan, as it hasn't seen the road there yet.
        const auto gains = [&](double seconds) { double most = 0; for (int k = 0; k * pilot::Plan::kTick <= seconds; k++) most = std::fmax(most, plan.v[size_t(k)]); return most - pose.v; };
        const auto brakes = [&](double seconds) { double most = 0; for (int k = 0; (k + 1) * pilot::Plan::kTick <= seconds; k++) most = std::fmax(most, (plan.v[size_t(k)] - plan.v[size_t(k) + 1]) / pilot::Plan::kTick); return most; };
        if (boosting) boosting = may && told.gas > 0.3 && std::fabs(told.steer) < 0.25 && gains(2) > 0.5 && brakes(1.2) < 1.5;
        else boosting = may && told.gas > 0.9 && std::fabs(told.steer) < 0.1 && gains(3) > 5 && brakes(2.4) < 1 && pose.v > kBoostFrom;
        return boosting;
    }
    bool boosting = false;

    // For the log, when something went wrong.
    void explain() const {
        double s = 0, d = 0;
        if (line.p.size() > 2) line.find(pose.at, &s, &d);
        log("  own driver: %.1f m beside the line, on its way to %.1f m, kept down by %s, plan %s, %.1f m off it, wants %.0f km/h; steering %.2f, gas %.2f, brakes %.2f; the road |%s|%s", d, plan.to,
            *plan.why ? plan.why : "nothing", plan.ok ? "good" : "bad", hands.off, hands.wantsSpeed * 3.6, told.steer, told.gas, told.brake, across(0).c_str(), across(int(pose.v / pilot::kSlice)).c_str());
    }

    std::string across(int slice) const { return drawn(size_t(slice) < slices.size() ? slices[size_t(slice)] : pilot::Slice()); }
    double comesFrom() const { return oncoming; }  // m to the left of the line, from where on others come towards the car
    double hurries() const { return hurry.is; }

    void newTrip() {
        lost = quits = nullptr, blames = alarms = 0, asked = g_clock, stopFrom = -1;
        if (!g_controls.way) failed = false, trying = tried = 0, std::fill(std::begin(failures), std::end(failures), 0);  // another try: the last time may have been unlucky
    }
    void newSpeed() { quits = nullptr, asked = g_clock; }

private:
    static constexpr double kSees = 220, kAcross = 15.5;  // m ahead, and to each side

    Vehicle vehicle;
    uint64_t model = 0;
    bool isCar = false, failed = false;
    pilot::Planner planner;
    pilot::Planner trial;       // for a look at the other road
    pilot::Line line, byGps;    // what it drives along, and the GPS line
    side_road::Road side;
    static constexpr double kStrayV = 27;  // m/s along another road at most
    bool tries = false, holdsBack = false, turnsBack = false;
    double wantsFor = 0, badFor = 0, goodFor = 0, backwards = 0, strayedAt = -99, strayFrom = 0, nextStray = 0, nextTest = 0;
    pilot::Pose pose;
    pilot::Hurry hurry;
    pilot::Rescue::Look trouble;
    pilot::Feel feel;  // for others' driving
    std::vector<pilot::Slice> slices;
    std::vector<pilot::Other> others;
    double known = 0, oncoming = 1e9, oncomingSeen = -99, lineSeen = -99, gpsSeen = -99;
    std::deque<std::pair<double, double>> speeds;  // when, and m/s: the last tenth of a second
    double since = 0, metres = 0, nextSave = 0, watched = 0, hitAt = -9, lastV = 0, anchored = 0, stopFrom = -1, stopSpeed = 0, nitrousAt = -99, wheelsAt = -99, nextWhy = 0;
    bool wheelsKnown = false;
    Pos anchor;
    int notes = 0, cleared = -1;

    // What was seen across the road at one place of it. A single look can be wrong: something that the game doesn't name may just have driven there. So it looks
    // again, and what counts is what two of the last three looks saw.
    struct Scan {
        Vec at, goes;
        double z = 0, when = 0, first = 0;  // when it looked last, and for the first time
        double from = 0;                    // m from the car the last time
        int looks = 0;
        pilot::Slice is;
        pilot::Cells saw[3] = {};           // the last looks, the newest first
        const char* what = "";              // for the log: what stood there
        bool sure() const { return looks > 1 && saw[0] == saw[1]; }
    };
    struct Found { Vec at; double first, when; const char* what; bool sure; };
    std::vector<Scan> scans;
    std::vector<Found> found;  // what stands on the car's way in between

    bool mine() const { return g_set.ownDriver && isCar; }
    double along() const { return forward; }  // m/s the way its nose points: below 0 backwards
    double forward = 0;

    void begin(const Trip& t, double d) {
        on = true, owes = false, proven = g_controls.way, since = anchored = g_clock, metres = 0, frames = 0, noBrakes = strays = 0, hitAt = -9, lastV = pose.v, coords(t.vehicle, &anchor);
        same[0] = same[1] = same[2] = 0, hands.start(), rescue.forget(g_clock), hurry.is = 0, lost = nullptr;
        call(CLEAR_PED_TASKS, t.ped, FALSE, FALSE), cleared = g_tasksGiven;
        g_manner.rest();
        if (notes++ < 300) log("own driver on at %.0f km/h, %.1f m beside the GPS line: %s", pose.v * 3.6, d, g_controls.name(g_controls.way));
    }

    // ---- The car ----

    void getIn(const Vehicle& v) {
        letGo("another car");
        if (watched > 0 || metres > 0) save();
        vehicle = v, model = get<uint64_t>(GET_ENTITY_MODEL, 0, v), scans.clear(), found.clear(), feel.forget(), watched = metres = 0;
        isCar = model && !is(IS_THIS_MODEL_A_BIKE, model) && !is(IS_THIS_MODEL_A_BICYCLE, model);
        const Size size = sizeOf(v);
        pilot::Car car;
        car.length = size.measured ? size.length : 5.4, car.width = size.measured ? size.width : 2.1;
        const double falls = size.measured ? 9.8 * size.width / (0.8 * size.height) : 14;  // m/s2 across that tips it over
        car.most = std::clamp(1.15 * falls, 7., 26.), car.holds = std::fmin(car.holds, 0.9 * car.most);
        const double top = get<float>(GET_VEHICLE_ESTIMATED_MAX_SPEED, 0.f, v);
        if (sane(top) && top > 10) car.guess(top);
        // Somebody has driven this model before.
        char key[40], text[160] = "";
        snprintf(key, sizeof key, "car_%016llx", static_cast<unsigned long long>(model));
        GetPrivateProfileStringA("AutoDriveUnlocked", key, "", text, sizeof text, g_ini);
        double n[7] = {};
        const bool knows = sscanf(text, "%lf %lf %lf %lf %lf %lf %lf", n, n + 1, n + 2, n + 3, n + 4, n + 5, n + 6) == 7 &&
                           std::all_of(n, n + 7, [](double x) { return std::isfinite(x) && x > 0.1 && x < 30; });
        if (knows) {
            for (int i = 0; i < pilot::Car::kAt; i++) car.knows(i, std::clamp(n[i], 0.3, 3.));
            car.holds = std::clamp(n[4], 5., car.most), car.brakes = std::clamp(n[5], 4., 18.), car.pulls = std::clamp(n[6], 0.15, 3.2);
        }
        hands.car = car, sharper = 1;
        if (notes++ < 300)
            log("car %016llx, %.1f m long, %.1f m wide, %.1f m high%s; %s", static_cast<unsigned long long>(model), car.length, car.width, size.height, size.measured ? "" : " (a guess: the game doesn't say)",
                !isCar ? "the own driver leaves two wheels to the game's" : knows ? "how it handles is known from before" : "how it handles isn't known yet");
    }

    void save() {
        nextSave = g_clock + 30;
        if (metres + watched < 300) return;
        const pilot::Car& c = hands.car;
        char key[40], text[160], was[160] = "";
        snprintf(key, sizeof key, "car_%016llx", static_cast<unsigned long long>(model));
        snprintf(text, sizeof text, "%.2f %.2f %.2f %.2f %.1f %.1f %.2f", c.turns[0], c.turns[1], c.turns[2], c.turns[3], c.holds, c.brakes, c.pulls);
        GetPrivateProfileStringA("AutoDriveUnlocked", key, "", was, sizeof was, g_ini);
        if (!strcmp(was, text)) return;
        WritePrivateProfileStringA("AutoDriveUnlocked", key, text, g_ini);
        if (notes++ < 300)
            log("this car so far, from %s driving: it turns %.2f/%.2f/%.2f/%.2f, holds %.0f m/s2, brakes with %.0f, pulls %.2f", on ? "its own" : g_trip.on || gameAutoDrive() ? "the game's" : "your", c.turns[0], c.turns[1], c.turns[2],
                c.turns[3], c.holds, c.brakes, c.pulls);
    }

    void readPose(const Vehicle& v, const Pos& at) {
        const Vector3 m = get<Vector3>(GET_ENTITY_VELOCITY, Vector3(), v, 0), r = get<Vector3>(GET_ENTITY_ROTATION_VELOCITY, Vector3(), v);
        const Vec nose = facing(v);
        pose.at = {at.x, at.y}, pose.v = std::hypot(m.x, m.y), pose.nose = std::atan2(nose.y, nose.x);
        forward = gps::dot({m.x, m.y}, nose);
        pose.course = pose.v > 2 ? std::atan2(m.y, m.x) : pose.nose, pose.turns = sane(r.z) ? r.z : 0;
    }

    // Whether all of its wheels are on the ground. It isn't known for sure that the game says so for every car: if it never does, that isn't believed.
    bool onWheels() {
        const bool says = get<bool>(IS_VEHICLE_ON_ALL_WHEELS, true, vehicle);
        if (says) wheelsAt = g_clock, wheelsKnown = true;
        return says || !wheelsKnown || g_clock - wheelsAt > 3;
    }

    // Whether it is off the road, where a car holds less than it does anywhere else: nothing is learned from that.
    bool besideIt(const Pos& at) {
        if (g_clock >= nextGround) nextGround = g_clock + 0.2, beside = !is(IS_POINT_ON_ROAD, vec(at.x, at.y, at.z), vehicle);
        return beside;
    }
    double nextGround = 0;
    bool beside = false;

    // On every frame. No brakes slow a car down like that.
    void noteHit(const Pos& at, double dt) {
        // Over a tenth of a second and more: in a single frame the speed can jump by 5 km/h while the car only brakes. And more than its brakes can do in that time.
        lastV = pose.v, speeds.push_back({g_clock, pose.v});
        while (speeds.size() > 2 && g_clock - speeds[1].first >= 0.1) speeds.pop_front();
        const double over = g_clock - speeds.front().first, gone = speeds.front().second - pose.v;
        if (dt <= 0 || over > 0.4 || gone < (told.brake > 0.05 ? 1.8 : 1.2) + (1.25 * pilot::brakesGive(told.brake) * hands.car.brakes + 3) * over) return;
        const bool again = g_clock - hitAt < 1;
        hitAt = g_clock, speeds.clear();
        if (again || notes++ >= 300) return;
        log("hit something at %.0f, %.0f, %.0f: from %.0f to %.0f km/h", at.x, at.y, at.z, (pose.v + gone) * 3.6, pose.v * 3.6);
        explain();
    }

    // ---- Whether the car does what it is told ----

    int frames = 0, same[3] = {}, blames = 0;
    double noBrakes = 0, strays = 0;

    // Before the controls are told anything new: whether they read what they were told on the last frame.
    void compare(double dt) {
        const double steer = g_controls.flip * told.steer;
        // The game turns the front wheels a little less than it is told when the car is fast, and against a slide. In the recorded drives that was up to half of what
        // it was told and once the angle of the slide, which looked like a wheel that doesn't answer in long bends at 150 km/h.
        const double odds = 0.04 + 0.5 * std::fabs(steer) + 1.3 * std::fmin(std::fabs(std::remainder(pose.nose - pose.course, 2 * kPi)), 0.1);
        const bool steers = std::fabs(readInput(vehicle, kSteering, 9) - steer) < (pose.v > 8 ? odds : 0.04), gas = std::fabs(readInput(vehicle, kThrottle, 9) - told.gas) < 0.06, brakes = std::fabs(readInput(vehicle, kBrakes, 9) - told.brake) < 0.06;
        const double some = std::fmin(1, dt / 0.7);
        frames++, same[0] += steers, same[1] += gas, same[2] += brakes, obeys[0] += (steers - obeys[0]) * some, obeys[1] += ((gas && brakes) - obeys[1]) * some;
    }

    void watchAnswers(double dt, bool odd) {
        if (rescue.on || odd) return void(noBrakes = strays = 0);
        // The surest sign: the wheel or the pedals read something else than they are told, and they did read it before.
        for (const int i : {0, 1}) {
            read[i] |= frames > 60 && obeys[i] > 0.95;
            if (read[i] && obeys[i] < 0.15) return blame(i ? "the pedals don't read what they are told any more" : "the wheel doesn't read what it is told any more", false);
        }
        noBrakes = told.brake > 0.5 && pose.v > 8 && hands.feel.gained() > -1.5 ? noBrakes + dt : 0;
        strays = hands.feel.strays > 0.6 && pose.v > 8 ? strays + dt : 0;
        if (noBrakes > 0.7) return blame("the brakes don't answer", obeys[1] > 0.8);
        if (strays > 1.5) return blame("the car doesn't go where it is steered", obeys[0] > 0.8);
    }
    // For how much of the last moments the controls read what they were told.
    double obeys[2] = {1, 1};  // the wheel, and the pedals
    bool read[2] = {};         // they did at some time

    // The way that the controls are told doesn't work after all, or so it seems. As long as they read what they are told, it isn't that: then it keeps the car,
    // as a test needs a straight road, and until there is one the game's driver would have it.
    void blame(const char* why, bool reads) {
        explain();
        const int way = g_controls.way;
        noBrakes = strays = 0;
        if (proven == way && reads && ++alarms <= 5) {
            hands.feel.strays = 0;
            return log("own driver: %s, but the controls read what they are told, so it goes on", why);
        }
        const bool once = proven == way && blames == 0;
        log("own driver: %s. The way was: %s. It is %s", why, g_controls.name(way), once ? "tried once more" : "tested again");
        letGo(why);
        blames++, obeys[0] = obeys[1] = 1, read[0] = read[1] = false;
        if (once) return;
        g_controls.way = 0, trying = way, again = 0;
        if (blames >= 3) tried |= 1 << way, nextWay();
    }

    // ---- Finding out how to tell them ----

    bool probing = false;
    const char* notGood = nullptr;  // why this is no place for a test
    int proven = 0, alarms = 0;  // the way that has been seen to work, and how often that was in doubt on this trip
    int trying = 0, tried = 0, spoiled = 0, again = 0, failures[Controls::kWays] = {};
    double probeFrom = 0, goodSince = -1, gives = 0, asked = 0, longest = 0;
    bool shown[2] = {};
    std::string trace;
    Vec probeAt, probeGoes;
    struct Sum {
        double steer = 0, gas = 0, brake = 0, turns = 0, v0 = -1, v1 = 0, t0 = 0, t1 = 0;
        int n = 0, m = 0;
        double gains() const { return t1 - t0 > 0.05 ? (v1 - v0) / (t1 - t0) : 0; }
    } sums[2];
    double before = 0;
    static constexpr double kRest = 0.12, kPulse = 0.7, kPull = 1.6, kTooHard = 3.4, kLate = 0.35;  // s; s to each side; m/s2 across, so it moves over by less than a metre; s until it answers
    static constexpr double kGas = 0.7, kBrake = 0.3;

    // The next way that wasn't tried yet, or none.
    void nextWay() {
        for (trying = 1; trying < Controls::kWays && (tried >> trying & 1);) trying++;
        if (trying < Controls::kWays) return;
        failed = true, quits = kCantMove;
        g_controls.explain(vehicle);
        log("own driver: no way of telling the wheel and the pedals works in this game. Speed 4 is off");
    }

    void findOut(const Trip& t) {
        if (probing || failed) return;
        if (!trying) nextWay(), say("Speed 4: testing the steering on the next straight");
        if (failed) return;
        if (notGood && g_clock > nextWhy) nextWhy = g_clock + 5, log("own driver: no test here yet, as %s", notGood);
        goodSince = notGood ? -1 : goodSince < 0 ? g_clock : goodSince;
        if (goodSince < 0 || g_clock - goodSince < 0.4) return;
        startProbe(t);
    }

    const char* badForTest(const pilot::Me& me) const {
        if (me.v < 9) return "the car is too slow";
        if (me.v > 26) return "the car is too fast";
        if (g_clock - hitAt < 3) return "it has just hit something";
        if (g_clock - nitrousAt < 3) return "there was nitrous a moment ago";
        if (known < 2 * me.v) return "the road ahead isn't known yet";
        if (std::fabs(me.d) > 9 || std::fabs(me.vd) > 0.6 || std::fabs(pose.turns) > 0.05 || std::fabs(std::remainder(pose.nose - pose.course, 2 * kPi)) > 0.04) return "the car isn't going straight on";
        for (double s = 0; s < 3 * me.v; s += pilot::Line::kStep)
            if (std::fabs(line.bend(s)) > 0.003) return "the road bends";
        for (const pilot::Other& o : others)
            if (std::fabs(o.d - me.d) < 3.2 && o.s > -12 + 2 * std::fmin(me.v - o.vs, 0.) && o.s < 14 + 3 * std::fmax(me.v - o.vs, 0.)) return "somebody is near";
        return tight(me.d, 1, 2.5 * me.v) ? "there isn't enough room beside the car" : nullptr;
    }

    void startProbe(const Trip& t) {
        probing = true, owes = false, rights = 0, probeFrom = g_clock, sums[0] = sums[1] = Sum(), before = pose.v, probeAt = pose.at, probeGoes = {std::cos(pose.course), std::sin(pose.course)};
        g_controls.way = trying, g_controls.flip = 1, longest = 0, shown[0] = shown[1] = false, trace.clear(), lastV = pose.v;
        call(CLEAR_PED_TASKS, t.ped, FALSE, FALSE), cleared = g_tasksGiven;
        gives = std::clamp(kPull / (pose.v * pose.v * pilot::Hands::turnsBy(pose.v) * hands.car.turning(pose.v) * sharper), 0.015, 0.25);
    }

    // On every frame of it: nothing for a moment, then the wheel to the left with gas, then to the right with the brakes. The controls are read back, and the
    // car is watched. Nobody else drives at that time, so nothing but this can turn it like that.
    void probe(const Pos& at, double dt) {
        const double s = g_clock - probeFrom, off = gps::dot(gps::leftOf(probeGoes), pose.at - probeAt);
        const int side = s < kRest + kPulse ? 0 : 1;
        const double into = s - kRest - side * kPulse;
        longest = std::fmax(longest, dt), noteHit(at, dt);
        const double steer = readInput(vehicle, kSteering, 0), gas = readInput(vehicle, kThrottle, 0), brake = readInput(vehicle, kBrakes, 0);
        char one[80];
        snprintf(one, sizeof one, " %.2f:%.2f/%.2f/%.2f>%.3f/%.1f", s, steer, gas, brake, pose.turns, pose.v);
        trace += one;
        // It turns sharper than was thought: that shows long before the car is far aside or points somewhere else. Then it is steered less the next time.
        if (const double pull = std::fabs(pose.turns) * pose.v; !rights && s >= kRest && into > 0.06 && !side && pull > kTooHard) {
            sharper = std::fmin(sharper * std::clamp(pull * kLate / std::fmin(into, kLate) / kPull, 1.4, 6.), 10.);
            log("own driver: this car turns sharper than expected (%.1f m/s2 after %.2f s, %.2f m aside), so the next test steers %.1f times less", pull, into, off, sharper);
            rights = g_clock, rightsBy = pose.turns > 0 ? 1 : -1;
        }
        if (rights > 0) {
            // But first back to where it pointed before, as it goes on turning for a moment.
            const double wrong = std::remainder(std::atan2(probeGoes.y, probeGoes.x) - pose.nose, 2 * kPi), turns = 4 * wrong - 0.6 * pose.turns;
            if ((std::fabs(wrong) < 0.012 && std::fabs(pose.turns) < 0.06) || g_clock - rights > 1.2) return rights = 0, judged(false, nullptr);
            told = {rightsBy * std::clamp(turns / std::fmax(pose.v, 5) / (pilot::Hands::turnsBy(pose.v) * hands.car.turning(pose.v) * std::fmin(sharper, 3)), -gives, gives), 0, 0};
            g_controls.tell(vehicle, told, false);
            return;
        }
        const char* spoils = std::fabs(off) > 2 ? "the car went too far aside" : !onWheels() ? "a wheel left the ground" : g_clock - hitAt < 1 ? "it hit something" : longest > 0.12 ? "a frame took too long" : nullptr;
        if (s < kRest) return;
        if (into < kPulse && !spoils) {
            Sum& sum = sums[side];
            if (into > 0.15) sum.steer += steer, sum.gas += gas, sum.brake += brake, sum.n++;
            if (into > kLate) sum.turns += pose.turns, sum.m++;
            if (into > 0.25) { if (sum.v0 < 0) sum.v0 = pose.v, sum.t0 = g_clock; sum.v1 = pose.v, sum.t1 = g_clock; }
            told = side ? pilot::Pedals{-gives, 0, kBrake} : pilot::Pedals{gives, kGas, 0};
            if (!g_controls.tell(vehicle, told, false)) return log("  %s can't be done: %s", g_controls.name(trying), g_controls.why()), judged(false, "it can't be done here");
            if (into > 0.3 && !shown[side]) shown[side] = true, g_controls.explain(vehicle);
            return;
        }
        told = {};
        const auto mean = [](double all, int n) { return n ? all / n : 0; };
        const Sum &l = sums[0], &r = sums[1];
        if (!spoils && (l.m < 4 || r.m < 4)) spoils = "there were too few frames";
        const double steered = (mean(l.steer, l.n) - mean(r.steer, r.n)) / (2 * gives), gased = mean(l.gas, l.n), braked = mean(r.brake, r.n);
        const double middle = (before + pose.v) / 2, should = 2 * gives * pilot::Hands::turnsBy(middle) * hands.car.turning(middle) * std::fmax(middle, 3);
        const double turns = (mean(l.turns, l.m) - mean(r.turns, r.m)) / should;
        log("way %d, %s, at %.0f km/h: told to steer %.2f to each side, the wheel read %.2f and %.2f, and the car turned %.2f of what it should. Gas %.2f read %.2f and gave %.1f m/s2", trying, g_controls.name(trying),
            before * 3.6, gives, mean(l.steer, l.n), mean(r.steer, r.n), turns, kGas, gased, l.gains());
        log("  brakes %.2f read %.2f and gave %.1f; %.1f m aside, %d and %d frames, the longest %.0f ms%s%s", kBrake, braked, r.gains(), off, l.n, r.n, longest * 1000, spoils ? ". Cut short: " : "", spoils ? spoils : "");
        for (size_t i = 0; i < trace.size(); i += 350) log("  s:wheel/gas/brakes>turns/speed %s", trace.substr(i, 350).c_str());
        // A car that turns sharper than expected gets too far aside. That is no reason to doubt what was seen until then, and the next time it is steered less.
        const bool read = std::fabs(steered) > 0.6 && std::fabs(steered) < 1.4 && gased > 0.45 && braked > 0.15;
        const bool clear = std::fabs(off) > 2 && std::fabs(off) < 3 && onWheels() && g_clock - hitAt >= 1 && longest <= 0.12 && l.m >= 4 && r.m >= 4 && read && turns > 0.5 && steered > 0;
        if (l.m && r.m) sharper = std::clamp(std::fabs(turns), 1., 3.) * std::fmax(sharper / 3, 1.);
        if (clear) spoils = nullptr;
        if (spoils && ++spoiled < 6) return judged(false, nullptr);
        // Both have to agree: what the controls say, and what the car does. Where they don't, or it turns the other way, it has to do it twice.
        const bool reads = read;
        const bool does = !spoils && std::fabs(turns) > 0.25 && std::fabs(turns) < 4 && r.gains() < -2 && l.gains() > r.gains() + 2.5;
        if (!does) return judged(false, reads ? "the controls say yes, but the car doesn't do it" : "the car doesn't do it");
        const double flip = turns > 0 ? 1 : -1;
        if (!(reads && steered * turns > 0) && (again == 0 || flip != seenFlip)) return again = 1, seenFlip = flip, log("  that has to happen twice"), judged(false, nullptr);
        g_controls.flip = flip;
        judged(true, nullptr);
    }
    double rights = 0, rightsBy = 1;  // since when it steers back after a test that was cut short, and which way the wheel works
    double seenFlip = 1, sharper = 1;  // how much sharper than expected it turned in the last test

    void judged(bool good, const char* why) {
        probing = false, goodSince = -1, told = {};
        if (good) {
            log("own driver: that works%s", g_controls.flip < 0 ? ", the other way round" : "");
            char number[8];
            snprintf(number, sizeof number, "%d", g_controls.way);
            WritePrivateProfileStringA("AutoDriveUnlocked", "hands", number, g_ini);
            WritePrivateProfileStringA("AutoDriveUnlocked", "hands_flipped", g_controls.flip < 0 ? "1" : "0", g_ini);
            failures[trying] = again = 0, proven = g_controls.way;
            return say("Speed 4: this mod's own driver has the car");
        }
        g_controls.letGo(vehicle);
        g_controls.way = 0, owes = true;
        if (!why) return;  // the place wasn't good after all: once more
        // Twice, as something else may have been wrong the first time.
        log("  so not like that: %s%s", why, ++failures[trying] < 2 ? ". Once more, to be sure" : "");
        spoiled = again = 0;
        if (failures[trying] < 2) return;
        tried |= 1 << trying;
        if (iniNumber("hands", 0, 0, 99) == trying) WritePrivateProfileStringA("AutoDriveUnlocked", "hands", nullptr, g_ini);
        nextWay();
    }

    // What it knows of a piece of the road: a character for each m from the left to the right.
    static std::string drawn(const pilot::Slice& slice) {
        std::string all;
        for (int i = 0; i * 4 < pilot::kCells - 1; i++) {
            const pilot::Cells m = pilot::Cells(15) << (pilot::kCells - 5 - i * 4);
            all += !slice.known ? '?' : slice.solid & m ? '#' : slice.maybe & m ? '+' : slice.paved & m ? '=' : '.';
        }
        return all;
    }

    // How many rays side by side it takes to find a post that is 0.4 m thick in front of the car.
    static constexpr int kMostRays = 9;
    int raysAcross() const { return std::clamp(int(std::ceil(hands.car.width / 0.4)) + 1, 5, kMostRays); }

    // m free from the car's front or back, up to 10: to anything that stands there, or a drop. `room`: m more than the car is wide, to each side.
    double freeAlong(const Pos& at, Vec way, double room = -0.1, bool* car = nullptr) {
        const Vec left = gps::leftOf(way), from = pose.at + way * (hands.car.length / 2 - 0.4);
        double z = 0, least = 10;
        if (!loadedGround(at.x, at.y, at.z + 1, &z)) return least;
        const int rays = raysAcross();
        for (int i = 0; i < rays; i++) {
            const double side = 2. * i / (rays - 1) - 1;
            const Vec a = from + left * (side * (hands.car.width / 2 + room)), b = a + way * 10.4;
            double far2 = 0;
            Struck struck;
            if (!loadedGround(b.x, b.y, z + 3, &far2) || far2 < z - 4) far2 = z;
if (look(vehicle, {a.x, a.y, z + kBumper + 0.1}, {b.x, b.y, far2 + kBumper + 0.1}, &struck) != Ray::Hit || !struck.upright) continue;
            const double gone = std::fmax(std::hypot(struck.at.x - a.x, struck.at.y - a.y) - 0.4, 0);
            if (gone < least && car) *car = insideOther(struck.at) || (exists(struck.what) && is(IS_ENTITY_A_VEHICLE, struck.what));
            least = std::fmin(least, gone);
        }
        for (const double ahead : {2., 4., 6., 8.}) {
            const Vec p = from + way * (ahead + 0.4);
            double there = 0;
            if (!loadedGround(p.x, p.y, z + 2, &there) || there < z - 1.6 || underWater(p.x, p.y, there)) { least = std::fmin(least, ahead - 1); break; }
        }
        return least;
    }

    // ---- Its eyes ----

    // Whether something solid stands between two places across the road, `room` m beside the car's own sides, for so many m.
    bool tight(double d, double room, double metres) const {
        const double half = hands.car.width / 2 + room;
        for (size_t i = 0; i < slices.size() && i * pilot::kSlice <= metres; i++)
            if (!slices[i].known || (slices[i].solid & pilot::cells(d - half, d + half))) return true;
        return false;
    }

    void seeOthers(const pilot::Me& me) {
        others.clear();
        for (const gps::Other& o : g_others) {
            pilot::Other is;
            line.find(o.at, &is.s, &is.d);
            if (is.s < -58 || is.s >= line.length() - 1 || std::fabs(is.d) > 16) continue;
            const Vec goes = line.goes(std::fmax(is.s, 0)), nose = gps::length(o.nose) > 0 ? o.nose : goes;
            is.vs = gps::dot(o.velocity, goes), is.vd = gps::dot(o.velocity, gps::leftOf(goes));
            const double along = std::fabs(gps::dot(nose, goes)), beside = std::fabs(gps::dot(nose, gps::leftOf(goes)));
            is.length = o.length * along + o.width * beside, is.width = o.width * along + o.length * beside;
            others.push_back(is);
            // Where others come towards the car, there is their side of the road.
            if (is.vs < -4 && is.d > me.d - 1 && std::fabs(is.vd) < 2) {
                const double from = is.d - 1.7;
                if (from < oncoming || g_clock - oncomingSeen > 10) oncoming = from, oncomingSeen = g_clock;
                else if (from < oncoming + 1.5) oncomingSeen = g_clock;
            }
        }
        if (g_clock - oncomingSeen > 12) oncoming = 1e9;
    }

    static constexpr double kInTheWay = 7.5, kAgain = 0.35, kNear = 100;  // m to each side of the line; s until it looks again; m where the game has everything loaded

    // The road ahead, slice by slice. What was seen of it stays known; so a few new ones are enough each time, and a few more looks at those where something stands.
    void scan(const Pos& at) {
        const int kMostNew = scans.empty() ? 16 : 8, kMostAgain = 6;
        scans.erase(std::remove_if(scans.begin(), scans.end(), [&](const Scan& s) { return gps::length(s.at - pose.at) > 260 || g_clock - s.when > 40; }), scans.end());
        found.erase(std::remove_if(found.begin(), found.end(), [&](const Found& f) { return g_clock - f.when > 6; }), found.end());
        const int many = int(std::fmin(kSees, line.length() - 6) / pilot::kSlice);
        slices.assign(size_t(std::max(many, 0)), pilot::Slice());
        double z = 0;
        known = 0;
        if (!loadedGround(at.x, at.y, at.z + 1, &z)) return;
        // Which of them is for which slice.
        std::vector<size_t> which;
        std::vector<int> by;  // cells that it is off the line
        int fresh = 0;
        for (int i = 0; i < many; i++) {
            const Vec mid = line.at(i * pilot::kSlice, 0), goes = line.goes(i * pilot::kSlice);
            size_t best = scans.size(), other = best;  // `other`: from where the line was before it jumped twice. Better than nothing until all of it is looked at anew
            double nearest = 3.1, nearestOther = 3.1;
            for (size_t j = 0; j < scans.size(); j++) {
                const Scan& s = scans[j];
                const double along = std::fabs(gps::dot(s.at - mid, goes));
                if (along >= 3.1 || gps::dot(s.goes, goes) <= 0.985 || std::fabs(s.z - z) >= 3) continue;
                const double aside = std::fabs(gps::dot(s.at - mid, gps::leftOf(goes)));
                if (along < nearest && aside < 6) nearest = along, best = j;
                if (along < nearestOther && aside < 10) nearestOther = along, other = j;
            }
            if (best == scans.size()) {
                Scan now;
                if (fresh++ >= kMostNew && other == scans.size()) break;
                if (fresh > kMostNew) best = other;
                else if (!lookAcross(mid, goes, z, &now)) break;
                else {
                    now.first = g_clock, now.from = i * pilot::kSlice, now.looks = 1, now.saw[0] = now.is.solid;
                    if (now.from >= kNear) std::swap(now.is.maybe, now.is.solid);
                    scans.push_back(now);
                }
            }
            which.push_back(best), by.push_back(int(std::lround(gps::dot(scans[best].at - mid, gps::leftOf(goes)) / pilot::kCell)));
            z = scans[best].z, known = (i + 1) * pilot::kSlice;
        }
        // Those to look at again: first the ones that the car is about to meet, and where the last two looks don't agree.
        std::vector<std::pair<double, size_t>> again;
        for (size_t i = 0; i < which.size(); i++) {
            const Scan& s = scans[which[i]];
            const double ago = g_clock - s.when, ahead = double(i) * pilot::kSlice;
            const pilot::Cells all = shifted(s.is.solid | s.saw[0], by[i]), inWay = pilot::cells(-kInTheWay, kInTheWay);
            const bool something = (all & inWay) != 0, late = ahead < kNear && s.from >= kNear;  // from afar the game may not have had everything there yet
            if (!late && (!something || ago < (s.sure() ? ahead < kNear ? 1 : 2.5 : kAgain))) continue;
            if (ago < kAgain) continue;
            again.push_back({ahead + (all & pilot::cells(wayAt(ahead) - 1.6, wayAt(ahead) + 1.6) ? 0 : 60) + (s.sure() ? 100 : 0), i});
        }
        std::sort(again.begin(), again.end());
        for (size_t n = 0; n < again.size() && n < size_t(kMostAgain); n++) {
            const size_t i = again[n].second;
            Scan& s = scans[which[i]];
            Scan now;
            if (!lookAcross(s.at, s.goes, s.z, &now)) { s.when = g_clock; continue; }
            // What was seen from afar says nothing any more once it has been looked at from nearby.
            const double from = double(i) * pilot::kSlice;
            const pilot::Cells was = s.is.solid | s.is.maybe;
            if (s.from >= kNear && from < kNear) s.looks = 0, s.saw[0] = s.saw[1] = s.saw[2] = now.is.solid;
            s.saw[2] = s.looks > 1 ? s.saw[1] : s.saw[0], s.saw[1] = s.saw[0], s.saw[0] = now.is.solid;
            const pilot::Cells twice = (s.saw[0] & s.saw[1]) | (s.saw[0] & s.saw[2]) | (s.saw[1] & s.saw[2]);
            s.from = from, s.looks++, s.when = g_clock, s.is.paved = now.is.paved, s.is.maybe = 0;
            s.is.solid = s.looks == 2 ? s.saw[0] & s.saw[1] : twice;
            if (s.from < kNear) s.is.solid |= s.saw[0];  // here nothing waits for a second look before it counts
            else s.is.maybe = s.is.solid | s.saw[0], s.is.solid = 0;
            const pilot::Cells gone = shifted(was & ~s.is.solid, by[i]) & pilot::cells(-kInTheWay, kInTheWay);
            if (gone && s.from < kNear && g_clock - toldGone > 3 && notes++ < 300) toldGone = g_clock, log("nothing stands there after all: %s, %.0f m ahead, %.1f m beside the line, first seen %.0f s ago", s.what, s.from, middleOf(gone), g_clock - s.first);
            if (*now.what) s.what = now.what;
        }
        std::vector<double> edges[2];  // where something solid begins on each side
        for (size_t i = 0; i < which.size(); i++) {
            const Scan& s = scans[which[i]];
            slices[i] = s.is, slices[i].solid = shifted(s.is.solid, by[i]), slices[i].maybe = shifted(s.is.maybe, by[i]), slices[i].paved = shifted(s.is.paved, by[i]);
            const pilot::Cells all = slices[i].solid | slices[i].maybe;
            edges[0].push_back(99), edges[1].push_back(99);
            for (int c = pilot::kMiddle + 5; c < pilot::kCells; c++) if (all >> c & 1) { edges[0].back() = (c - pilot::kMiddle) * pilot::kCell; break; }
            for (int c = pilot::kMiddle - 5; c >= 0; c--) if (all >> c & 1) { edges[1].back() = (pilot::kMiddle - c) * pilot::kCell; break; }
        }
        // A barrier that goes on for long divides two roads, or a road from what is beside it: a gap in it is no way through. That is one where it stands on both
        // sides of the gap for a while, about as far from the line.
        constexpr size_t kGap = 4, kLong = 3;  // slices
        for (const int side : {0, 1}) {
            const std::vector<double>& e = edges[side];
            for (size_t i = 0; i < e.size(); i++) {
                const auto stands = [&](long from, long step, double* where) {
                    int n = 0;
                    double sum = 0;
                    for (long k = 0, j = from; k < long(kGap + kLong) && n < int(kLong) && j >= 0 && j < long(e.size()); k++, j += step) {
                        if (e[size_t(j)] > 90) { if (n) return false; continue; }
                        if (n && std::fabs(e[size_t(j)] - sum / n) > 1.2) return false;
                        sum += e[size_t(j)], n++;
                    }
                    *where = n ? sum / n : 0;
                    return n == int(kLong);
                };
                double before = 0, after = 0;
                if (!stands(long(i) - 1, -1, &before) || !stands(long(i) + 1, 1, &after) || std::fabs(before - after) > 1.2) continue;
                const double from = std::fmax(before, after) + 0.6;
                (i * pilot::kSlice < kNear ? slices[i].solid : slices[i].maybe) |= side ? pilot::cells(-kAcross - 1, -from) : pilot::cells(from, kAcross + 1);
            }
        }
        for (const Found& f : found) mark(f);
        touch(at);
    }

    static double middleOf(pilot::Cells c) {
        double sum = 0;
        int n = 0;
        for (int i = 0; i < pilot::kCells; i++) if (c >> i & 1) sum += (i - pilot::kMiddle) * pilot::kCell, n++;
        return n ? sum / n : 0;
    }

    // m to the left of the line where the car means to be, so far on.
    double wayAt(double s) const {
        for (int k = 0; k < pilot::Plan::kTicks; k++) if (plan.s[k + 1] >= s) return plan.d[k];
        return plan.d[pilot::Plan::kTicks];
    }

    // Standing or nearly so, it feels its way: where rays as wide as the car meet nothing in front of it, nothing is in its way, whatever it took the road for. Unless
    // it then doesn't get on there.
    void touch(const Pos& at) {
        const Vec nose{std::cos(pose.nose), std::sin(pose.nose)};
        if (on && !rescue.on && told.gas > 0.4 && pose.v < 0.6) pushes = pushes < 0 ? g_clock : pushes;
        else pushes = -1;
        if (pushes >= 0 && g_clock - pushes > 1.2) dontPush = pose.at, dontPushAt = g_clock;
        if (pose.v > 5 || (g_clock - dontPushAt < 20 && gps::length(pose.at - dontPush) < 6)) return;
        // With some room to turn, or else just as wide as it needs.
        double free = std::fmin(freeAlong(at, nose), freeAlong(at, nose, 0.9)), half = hands.car.width / 2 + 1;
        if (free < 4) free = freeAlong(at, nose, 0.2), half = hands.car.width / 2 + 0.3;
        if (free < 3) return;
        const double from = hands.car.length / 2 - 0.4;
        pilot::Cells opened = 0;
        size_t next = 0;
        for (double x = 0; x <= from + free - 0.5; x += 0.5) {
            double s = 0, d = 0;
            line.find(pose.at + nose * x, &s, &d);
            for (; next < slices.size() && double(next) * pilot::kSlice <= s; next++) {
                const pilot::Cells here = pilot::cells(d - half, d + half);
                if (next) opened |= slices[next].solid & here;
                slices[next].solid &= ~here;
            }
        }
        if (opened && g_clock - toldOpen > 5 && notes++ < 300) {
            toldOpen = g_clock;
            log("the way is free after all: nothing is in front of the car for %.0f m", free);
            explainWay();
        }
    }
    double pushes = -1, dontPushAt = -99, toldOpen = -99, toldGone = -99;
    Vec dontPush;

    // For the log: what it takes the next metres of the road for, and since when.
    void explainWay() const {
        double s0 = 0, d0 = 0;
        int lines = 0;
        if (line.p.size() > 2) line.find(pose.at, &s0, &d0);
        for (const Scan& s : scans) {
            const double ahead = gps::dot(s.at - pose.at, Vec{std::cos(pose.nose), std::sin(pose.nose)}), away = gps::length(s.at - pose.at);
            if (ahead < 0 || away > 30 || !(s.is.solid & pilot::cells(d0 - 2.5, d0 + 2.5)) || lines++ > 4) continue;
            log("  %.0f m away: %s, %d looks, the first %.1f s ago and the last %.1f s ago from %.0f m; the road |%s|", away, *s.what ? s.what : "no ground there", s.looks, g_clock - s.first, g_clock - s.when, s.from, drawn(s.is).c_str());
        }
        for (const Found& f : found)
            if (gps::length(f.at - pose.at) < 30) log("  %.0f m away: %s on its way, seen %.1f s ago", gps::length(f.at - pose.at), f.what, g_clock - f.when);
    }

    static pilot::Cells shifted(pilot::Cells c, int by) { return (by > 0 ? c << by : c >> -by) & ((pilot::Cells(1) << pilot::kCells) - 1); }

    void mark(const Found& f) {
        if (g_clock - f.when > (f.sure ? 3 : 0.8)) return;
        double s = 0, d = 0;
        line.find(f.at, &s, &d);
        const int i = int(s / pilot::kSlice + 0.5);
        if (s > 0 && i < int(slices.size())) slices[size_t(i)].solid |= pilot::cells(d - 0.35, d + 0.35);
    }

    // Looks across the road at one place: from its middle outwards until something solid, a drop or water, and beyond that where it is thin, as the booths
    // of a toll plaza are. False where the game hasn't loaded the ground yet.
    bool lookAcross(Vec mid, Vec goes, double expected, Scan* out) {
        const Vec left = gps::leftOf(goes);
        const double there = roadHeight(mid.x, mid.y), own = roadHeight(pose.at.x, pose.at.y);
        const auto ground = [&](double d, double about, double* z) {
            const Vec p = mid + left * d;
            return loadedGround(p.x, p.y, about + 2, z) && *z > about - 2;
        };
        double z = 0;
        if (!ground(0, expected, &z)) {
            // A steep stretch: by the GPS line's own height.
            if (!std::isfinite(there) || !std::isfinite(own) || std::fabs(there - expected) > 8 || !ground(0, there, &z)) return false;
        }
        const auto place = [&](double d, double z) { const Vec p = mid + left * d; return Pos{p.x, p.y, z + kBumper}; };
        const auto road = [&](double d, double z) { const Vec p = mid + left * d; return is(IS_POINT_ON_ROAD, vec(p.x, p.y, z), vehicle); };
        const auto beside = [&](const Pos& p) { return gps::dot(left, Vec{p.x, p.y} - mid); };
        out->at = mid, out->goes = goes, out->z = z, out->when = g_clock;
        pilot::Slice& is = out->is;
        is.known = true;
        const bool roads = road(0, z);
        is.paved = roads ? pilot::cells(-1.85, 1.85) : ~pilot::Cells(0);  // where the game doesn't take the middle for a road, it can't tell the rest
        // Something in the middle of it, which can't be seen from inside: from a little before.
        const Vec before = mid - goes * (pilot::kSlice / 2), after = mid + goes * (pilot::kSlice / 2);
        Pos hit;
        if (solidBetween(vehicle, {before.x, before.y, z + kBumper + 0.1}, {after.x, after.y, z + kBumper + 0.1}, &hit)) is.solid |= pilot::cells(-0.6, 0.6), out->what = g_solidWas;
        for (const double side : {1., -1.}) {
            const auto both = [&](double a, double b) { return side > 0 ? pilot::cells(a, b) : pilot::cells(-b, -a); };
            double last = 0, lastZ = z;
            for (const double d : {3.7, 7.4, 11.1, 14.8}) {
                double nowZ = 0;
                const auto dry = [&](double there, double* itsZ) { return ground(side * there, lastZ, itsZ) && !underWater(mid.x + left.x * side * there, mid.y + left.y * side * there, *itsZ); };
                if (!dry(d, &nowZ)) {
                    // It ends somewhere on the way there. Taken for the first of it, the last lane before a drop would always seem too narrow to go past anybody in.
                    double ends = last, beyond = d, someZ = 0;
                    while (beyond - ends > 0.5) ((dry((ends + beyond) / 2, &someZ) ? ends : beyond) = (ends + beyond) / 2);
                    Pos stands;
                    if (ends > last + 0.4 && dry(ends, &someZ) && solidBetween(vehicle, place(side * last, lastZ), place(side * ends, someZ), &stands)) ends = std::fmin(ends, side * beside(stands)), out->what = g_solidWas;
                    if (roads && ends > last + 1.85 && road(side * (last + 1.85 + ends) / 2, lastZ)) is.paved |= both(last + 1.85, ends);
                    is.solid |= both(std::fmax(ends, last > 0 ? last + 0.3 : 1.1), kAcross + 1);
                    break;
                }
                const Pos from = place(side * last, lastZ), to = place(side * d, nowZ);
                if (solidBetween(vehicle, from, to, &hit)) {
                    const double begins = side * beside(hit);
                    out->what = g_solidWas;
                    // What stands right on the line has another side as well, however wide it is.
                    const bool thin = solidBetween(vehicle, to, from, &hit) && (side * beside(hit) - begins < 1.6 || (last == 0 && begins < 0.3));
                    is.solid |= both(begins - 0.05, thin ? side * beside(hit) + 0.05 : kAcross + 1);
                    if (!thin) break;
                }
                if (roads && road(side * d, nowZ)) is.paved |= both(d - 1.85, d + (d > 14 ? 1 : 1.85));
                last = d, lastZ = nowZ;
            }
        }
        return true;
    }

    // And along the way that it is about to drive, as wide as the car: what stands between two slices. True when there is something new.
    bool lookAlong(const Pos& at) {
        const double reach = std::clamp(plan.v[0] * plan.v[0] / (1.4 * planner.brake) + 15, 30., std::fmin(known, kNear));
        double z = 0;
        if (!loadedGround(at.x, at.y, at.z + 1, &z)) return false;
        const int rays = raysAcross();
        Vec last[kMostRays];
        double lastZ = z, next = hands.car.length / 2 + 1;
        bool had = false, news = false;
        for (int k = 0; k <= pilot::Plan::kTicks && next < reach; k++) {
            if (plan.s[k] < next && k < pilot::Plan::kTicks) continue;
            const double s = std::fmax(plan.s[k], next);
            const Vec goes = line.goes(s), p = line.at(s, plan.d[k]), left = gps::leftOf(goes);
            if (!loadedGround(p.x, p.y, lastZ + 2, &z) || z < lastZ - 2.5) break;
            for (int side = 0; side < rays; side++) {  // so close to each other that no post is missed, as far as that matters yet
                const Vec now = p + left * ((2. * side / (rays - 1) - 1) * (hands.car.width / 2 - 0.05));
                Pos hit;
                if (had && (side % 3 == 0 || side == rays - 1 || s < 70) && solidBetween(vehicle, {last[side].x, last[side].y, lastZ + kBumper}, {now.x, now.y, z + kBumper}, &hit, true)) {
                    const Vec there{hit.x, hit.y};
                    bool same = false;
                    for (Found& f : found) {
                        if (gps::length(f.at - there) >= 0.6) continue;
                        news |= g_clock - f.when > (f.sure ? 3 : 0.8), same = true, f.sure |= g_clock - f.first > 0.3, f.when = g_clock;
                        if (news) mark(f);
                    }
                    if (!same && found.size() < 60) found.push_back({there, g_clock, g_clock, g_solidWas, false}), mark(found.back()), news = true;
                }
                last[side] = now;
            }
            had = true, lastZ = z, next = s + 6;
        }
        return news;
    }
};

OwnDriver g_own;

// ---- Speed 4 in a car ----

// What the game's driver is asked for at Speed 4, when the own one does not drive. The wheel, the pedals, the way through a bend and the way past others are all his. This only says
// how fast he may go at most, how boldly he drives, and whether he may use the lanes of oncoming traffic or the roadside to get past somebody.
struct Racer {
    double asks = 0;                // m/s
    const char* why = "";           // what keeps that down, if anything does
    Hash style = kFastestStyle;
    bool clear = true;              // nobody close ahead
    bool boosts = false;            // and a good place for nitrous
    bool mayDrift = false;          // a bend ahead, nobody near, and room to run wide in it
    double leads = 0;               // rad: the way the road goes there
    double hitAt = -9;              // when it last hit something
    double solid = -1;              // m to something solid in the car's way, -1 for none
    bool offRoad = false;           // it isn't on the road
    bool shut = false;              // something solid stands close on both sides
    traffic::Room room;
    traffic::Ahead ahead;

    void look(const Trip& t, const Pos& at, double speed) {
        const double dt = g_clock - looked;
        if (dt <= 0) return;
        if (dt > 1) stretchOver(), bends = traffic::Lately(kBendsFor), sides = traffic::Widest(), ahead = traffic::Ahead(), roadside = crosses = false, solids = traffic::Lately(kSolidSure), held = traffic::Lately(kSolidHeld);
        dt_ = dt > 1 ? 0 : dt;
        looked = g_clock;

        const Size size = sizeOf(t.vehicle);
        bool line = false;
        const gps::Path path = wayAhead(t.vehicle, at, &line);
        lookAround(t, at);
        const std::vector<gps::Seen> seen = gps::see(path, g_others, size.length);
        const Vector3 moves = get<Vector3>(GET_ENTITY_VELOCITY, Vector3(), t.vehicle, 0);
        traffic::Mine mine;
        mine.side = path.side, mine.across = gps::across(path, size_t(gps::kBehind / gps::kStep), {moves.x, moves.y});
        mine.speed = speed, mine.width = size.width, mine.length = size.length;

        const double top = get<float>(GET_VEHICLE_ESTIMATED_MAX_SPEED, 0.f, t.vehicle);
        asks = std::fmax(sane(top) ? top * kTopSpare : 0, g_set.kmh[kCar][kFastest - 1] / 3.6), why = "";
        const auto atMost = [&](double v, const char* because) { if (v < asks) asks = v, why = because; };
        // Two wheels lean over further than four, and what is high for its width falls over.
        const double grip = size.width < 1.2 ? 9 : std::clamp(9.8 * size.width / (0.8 * size.height), 6.5, kBendGrip);
        const double bend = line ? gps::forBends(path, grip) : kNoRouteCap;
        bends.add(g_clock, bend);
        // A new line begins at the car, and the bend that it is in looks wider from there on than it is.
        atMost(path.behind < gps::kBehind ? bends.least() : bend, line ? "bend" : "no line");
        const double alone = asks;
        room = sides.add(g_clock, roomBeside({t.vehicle, at, path, true}, speed, &shut));
        const bool wasHeld = ahead.heldUp;
        ahead.look(g_clock, seen, mine, room, alone, roadside);
        atMost(ahead.most, "car");
        // One look alone may be wrong, so the last two have to agree.
        const double wasSolid = solid;
        bool graze = false;
        solid = solidAhead(t.vehicle, at, path, line, mine, &graze), offRoad = besideRoad(t.vehicle, at, path, line);
        solids.add(g_clock, solid < 0 ? 1e9 : gps::slowingTo(graze && !offRoad && solid > kGrazeFar ? kGrazeSpeed : kSolidSpeed, solid - kSolidRoom, kSolidBrake));
        held.add(g_clock, solids.most());  // and it isn't forgotten when one look misses it
        atMost(held.least(), "solid");
        if (offRoad && !roadside && !t.stuck.trying()) atMost(backOnRoad(seen, mine), "beside");
        if (solid >= 0 && wasSolid < 0 && speed > kSolidSpeed && g_clock - toldSolid > 3 && notes++ < 200)
            toldSolid = g_clock, log("something solid %.0f m ahead at %.0f km/h%s", solid, speed * 3.6, offRoad ? ", beside the road" : "");
        atMost(gps::slowingTo(kLastStretchFastestKmh / 3.6, t.roadLeft - 40, kBrakeFastest), "end");
        asks = std::fmax(asks, t.stuck.trying() ? kGetsAway : kStands);

        const Vec there = path.tangent(std::min(size_t((gps::kBehind + std::clamp(speed * drift::kAhead, 12., 25.)) / gps::kStep + 0.5), path.p.size() - 1));
        leads = std::atan2(there.y, there.x);
        const double turns = std::remainder(leads - std::atan2(moves.y, moves.x), 2 * kPi), over = turns > 0 ? -traffic::kLane : traffic::kLane;
        mayDrift = g_set.drift > 0 && line && grip == kBendGrip && speed < drift::kFastest && std::fabs(turns) > drift::kOver && !t.lastStretch &&
                   !t.stuck.trying() && traffic::alone(seen, mine, over) && roomToRunWide({t.vehicle, at, path}, over);

        clear = traffic::clear(seen, mine);
        if (!ahead.heldUp || speed > kBesideMost) {
            roadside = false;
        } else if (!wasHeld || g_clock >= nextBeside) {
            nextBeside = g_clock + 0.5;
            const Beside beside = besideTheRoad(t, at);
            if (!wasHeld && notes++ < 200)
                log("behind a slower car at %.0f km/h: %s", speed * 3.6,
                    beside == Beside::Room ? "the roadside is free as well" : beside == Beside::Drop ? "a drop or water beside the road, so he stays on it" : "things stand beside the road, so he stays on it");
            roadside = beside == Beside::Room;
        }
        style = speed < kWaits && !ahead.follows ? kGoesRound : kFastestStyle;
        if (roadside || t.roadside) style |= kRoadside;
        // Only where there is a lane on the left: else that is a median, and it ends somewhere.
        crosses = ahead.oncoming && !offRoad && (room.road[0] > 0 || (crosses && !ahead.follows));  // or he is on his way past somebody there
        if (shut) style &= ~kChangeLanes;  // between two walls he stays where he is
        if (crosses || t.stuck.trying()) style |= kIntoOncoming;
        const double gives = std::fmax(0, readInput(t.vehicle, kThrottle, 0)), steers = std::fabs(readInput(t.vehicle, kSteering, 0));
        boosts = clear && solid < 0 && !offRoad && speed > kBoostFrom && asks > speed + kBoostGains && gives > 0.9 && steers < 0.15;
        watch(t, at, speed, seen, mine, steers < 0.15 ? gives : -1);
    }

    // For the log: how it went since the last time.
    void stretchOver() {
        if (time > 10)
            log("Speed 4 for %.0f s: %.0f km/h on average, %.0f at most. Kept down by bends %.0f%% of the time, by cars %.0f%%. On a clear road %.0f%% gas, and all of it %.0f%% of the time",
                time, metres / time * 3.6, fastestSeen * 3.6, 100 * byBends / time, 100 * byCars / time, due > 0 ? 100 * gas / due : 0, due > 0 ? 100 * full / due : 0);
        time = metres = fastestSeen = byBends = byCars = due = gas = full = 0;
    }

private:
    static constexpr double kBendsFor = 1, kSolidSure = 0.12, kSolidHeld = 0.4;  // s
    traffic::Lately bends{kBendsFor}, solids{kSolidSure}, held{kSolidHeld};
    traffic::Widest sides;
    double looked = -9, dt_ = 0, nextBeside = 0, lastSpeed = 0;
    double toldSolid = -9;
    bool roadside = false, crosses = false;
    int notes = 0;
    double time = 0, metres = 0, fastestSeen = 0, byBends = 0, byCars = 0;  // s, m, m/s, s, s
    double due = 0, gas = 0, full = 0;  // s with a clear road and more speed to gain, of that the share of full gas, and s of full gas

    // He is beside the road and shouldn't be: slower than whoever is next to him or just ahead, so that there is room to get back in behind.
    static double backOnRoad(const std::vector<gps::Seen>& seen, const traffic::Mine& mine) {
        double most = 1e9;
        for (const gps::Seen& o : seen)
            if (o.speed > 0 && o.gap > -o.length - mine.length && o.gap < 14 && std::fabs(o.side - mine.side) < 1.6 * traffic::kLane) most = std::fmin(most, o.speed - 3);
        return std::fmax(most, 8);
    }

    // Only for the log. `gives`: how much gas the driver gives, below 0 while he steers.
    void watch(const Trip& t, const Pos& at, double speed, const std::vector<gps::Seen>& seen, const traffic::Mine& mine, double gives) {
        time += dt_, metres += speed * dt_, fastestSeen = std::fmax(fastestSeen, speed);
        if (!strcmp(why, "bend")) byBends += dt_;
        if (!strcmp(why, "car")) byCars += dt_;
        if (clear && asks > speed + 8 && gives >= 0) {
            due += dt_, gas += gives * dt_;
            if (gives > 0.9) full += dt_;
        }
        const double lost = lastSpeed - speed;
        lastSpeed = speed;
        if (dt_ > 0 && lost > std::fmax(kHitLoss, kHit * dt_)) hitAt = g_clock;
        if (hitAt == g_clock && notes++ < 200) {
            const auto nearest = std::min_element(seen.begin(), seen.end(), [&](const gps::Seen& a, const gps::Seen& b) {
                return std::hypot(a.gap, a.side - mine.side) < std::hypot(b.gap, b.side - mine.side);
            });
            char other[80] = "no car near";
            if (nearest != seen.end()) snprintf(other, sizeof other, "the nearest car %.0f m ahead, %.1f m to the left, at %.0f km/h", nearest->gap, nearest->side - mine.side, nearest->speed * 3.6);
            log("hit something at %.0f, %.0f, %.0f: from %.0f to %.0f km/h, asked for %.0f; %s", at.x, at.y, at.z, (speed + lost) * 3.6, speed * 3.6, t.told * 3.6, other);
        }
        if (time > 60) stretchOver();
    }
} g_racer;

// Lights the nitrous of a car that has it, by the car's own control for it. Called on every frame. It isn't lit before it is at least half full; then it burns for
// as long as it is of use.
struct Nitrous {
    void press(const Vehicle& v, bool wanted) {
        if (g_clock - called > 0.5) lit = false, since = g_clock;  // that was on another drive
        called = g_clock;
        const bool burns = is(IS_NITROUS_ACTIVE, v);
        if (!burns && !wanted && !lit) return void(since = g_clock);
        if (!burns && !is(HAS_NITROUS, v)) return void(since = g_clock);
        const double full = g_controls.nitrous(v);
        if (!told && (told = true)) log(full >= 0 ? "how full the nitrous is can be read: %.0f%% now" : "how full the nitrous is can't be read here, so it is given %.0f s to fill up again", full >= 0 ? full * 100 : kUnknownFills);
        if (lit && !burns) {
            lit = false, next = std::fmax(next, g_clock + (full >= 0 ? 0 : kUnknownFills * std::fmin(1, (g_clock - from) / 2)));
            if (notes++ < 100) {
                char left[60] = "";
                if (full >= 0) snprintf(left, sizeof left, ", from %.0f%% full to %.0f%%", began * 100, full * 100);
                log("nitrous for %.1f s: from %.0f to %.0f km/h%s%s", g_clock - from, slow * 3.6, speedOf(v) * 3.6, left, wanted ? ", until it was used up" : "");
            }
        }
        if (!wanted || g_clock < next || (!lit && !burns && full >= 0 && full < kHalfFull)) return void(since = g_clock);
        call(SET_VEHICLE_CONTROL_INPUT_INT, v, kBoost, 2, 0);
        if (is(IS_NITROUS_ACTIVE, v)) {
            since = g_clock;
            if (!lit) lit = true, from = g_clock, slow = speedOf(v), began = full;
        } else if (g_clock - since > kLights) {
            next = g_clock + kRefills;
        }
    }

private:
    static constexpr double kHalfFull = 0.5, kUnknownFills = 20;  // s, where it can't be read: about as long as it took to fill up in the recorded drives
    double since = 0, next = 0, from = 0, slow = 0, called = 0, began = 0;
    bool lit = false, told = false;
    int notes = 0;
} g_nitrous;

// After a hit the engine can be off: the driver gives full gas and the car only rolls. Where the game says so, it is started again at once.
struct Engine {
    // Whether it is off although the game doesn't say so. It then comes back when it is started and the driver gets his task anew.
    bool dead(const Vehicle& v, double speed) {
        if (get<bool>(GET_IS_VEHICLE_ENGINE_RUNNING, true, v)) {
            tries = 0;
        } else if (tries < kTries) {
            if (tries++ == 0) log("the engine is off at %.0f km/h: started again", speed * 3.6);
            call(SET_VEHICLE_ENGINE_ON, v, TRUE, TRUE, FALSE);
        }
        const double gains = g_clock - looked < 1 ? (speed - last) / std::fmax(g_clock - looked, 0.01) : 0;
        looked = g_clock, last = speed;
        const double top = get<float>(GET_VEHICLE_ESTIMATED_MAX_SPEED, 0.f, v);  // from more than that, with nitrous, it gets slower anyway
        if (gains > -kDeadLoses || speed < 3 || speed > 0.8 * top || readInput(v, kThrottle, 0) < 0.9 || readInput(v, kBrakes, 0) > 0.05) since = g_clock;
        if (gains > kDeadLoses) wait = kDeadWait;
        if (g_clock - since < kDeadFor || g_clock < next) return false;
        next = g_clock + wait, wait *= 2;
        return true;
    }

private:
    static constexpr int kTries = 5;  // then it is left at that until the game has said that it runs
    int tries = 0;
    double looked = -9, last = 0, since = 0, next = 0, wait = kDeadWait;
} g_engine;

// Speed 4 in a car, on the road.
bool races(const Trip& t) { return fastest() && t.kind == kCar && !t.leg && !t.rejoining; }

// The tires in Speed 4's drifts: drift.h says when they are to grip less, and this tells the game. Called on every frame.
struct Tires {
    bool loose = false;

    void look(Trip& t, bool driving) {
        const bool may = driving && t.on && races(t) && t.phase == Phase::Driving && !t.noDrifts;
        if (!may || (!g_racer.mayDrift && !slides.in)) return slides = drift::Drift(), letGo(t.vehicle, false);
        const Vector3 goes = get<Vector3>(GET_ENTITY_VELOCITY, Vector3(), t.vehicle, 0);
        const Vec nose = facing(t.vehicle);
        drift::Look now;
        now.speed = std::hypot(goes.x, goes.y), now.course = std::atan2(goes.y, goes.x), now.nose = std::atan2(nose.y, nose.x), now.ahead = g_racer.leads;
        now.may = g_racer.mayDrift && is(IS_VEHICLE_ON_ALL_WHEELS, t.vehicle);
        const bool wasIn = slides.in;
        slides.look(g_clock, now, g_set.drift * kPi / 180);
        if (slides.loose && !loose) since = g_clock, speed = now.speed;
        letGo(t.vehicle, slides.loose);
        if (slides.in && (slides.most > kSpins || g_racer.hitAt > since)) t.noDrifts = true;
        if (!wasIn || (slides.in && !t.noDrifts) || notes++ >= 200) return;
        log("drift at %.0f km/h: the tires were loose for %.2f s, and the tail came out %.0f degrees%s", speed * 3.6, slides.spent, slides.most * 180 / kPi,
            t.noDrifts ? ". That went wrong, so no more of it on this trip" : "");
    }

private:
    static constexpr double kSpins = 0.8;  // rad
    drift::Drift slides;
    double since = 0, speed = 0;
    int notes = 0;
    Vehicle held;

    void letGo(const Vehicle& v, bool now) {
        if (now == loose) return;
        if (now) held = v;
        loose = now;
        if (exists(held)) call(SET_VEHICLE_REDUCE_GRIP, held, BOOL(now));
        hold(kHeldTires, now);
    }
} g_tires;

double targetSpeed(const Trip& t) {  // m/s
    if (t.rejoining) return kAroundKmh / 3.6;
    if (races(t)) return g_own.tests() ? std::fmin(g_racer.asks, OwnDriver::kTestSpeed) : g_racer.asks;
    double v = g_set.kmh[t.kind][g_speed - 1] / 3.6;
    if (fastest()) {
        const double top = get<float>(GET_VEHICLE_ESTIMATED_MAX_SPEED, 0.f, t.vehicle);
        v = std::fmax(v, sane(top) ? top : 0);
    } else if (t.kind == kCar || t.kind == kBoat) {
        v = calmSpeed(t.vehicle, t.kind, g_speed - 1);
    }
    if (t.leg) return std::fmin(v, kLegKmh[g_speed - 1] / 3.6);
    return t.lastStretch ? std::fmin(v, (fastest() ? kLastStretchFastestKmh : kLastStretchKmh) / 3.6) : v;
}

// Speeds 1 to 3 slow down gently. The driver brakes as hard as he can for a speed that suddenly drops, so it is let down bit by bit.
double eased(double target, double told, double speed, double dt) {
    const double from = std::fmin(told > 0 ? told : 1e9, std::fmax(speed, target));
    return std::fmax(target, from - std::fmax(kEase, (from - target) / kEaseFor) * dt);
}

// Keeps the game's own auto-drive off (and stops it) while this one drives, so one hold in the cinematic camera never
// switches one off and the other on.
void blockGameAutoDrive(bool on) {
    if (g_gameBlocked == on) return;
    g_gameBlocked = on;
    hold(kHeldBlock, on);
    call(SET_PLAYER_AUTOPILOT_DISABLED, BOOL(on), BOOL(on));
}

bool onGps(const Trip& t) { return t.kind == kCar && !t.gpsLost && !t.guided; }  // he follows the line

// Speeds 1 to 3. Where the game doesn't tell the road's limit, its driver is asked to keep to it by himself.
Hash calmStyle(const Trip& t) {
    return kNormalStyle | (g_limit.now > 0 || g_set.set[kCar][g_speed - 1] ? 0 : kRespectLimits) | (t.roadside ? kSteerForCars | kRoadside : 0);
}

// Gives the player's ped the game's own driving task for this vehicle.
bool giveTask(Trip& t) {
    const Entity none;
    const Vector3 zero;
    const Pos& d = t.dest;
    const double now = speedOf(t.vehicle);
    Pos at;
    coords(t.vehicle, &at);
    if (races(t) && g_own.takes()) return t.guided = false, true;  // the own driver needs nobody, and takes over within a moment
    g_own.owes = false;
    if (races(t)) g_racer.look(t, at, now), guideOn(t, at, now, g_racer.clear, g_racer.style & kRoadside);
    else t.guided = false;
    t.told = fastest() ? targetSpeed(t) : eased(targetSpeed(t), t.told, now, kCheckEvery);
    const float speed = float(t.told);
    if (t.leg || t.rejoining) t.style = !fastest() ? kLegStyle : t.rejoining ? kGoesRound | kRoadside : kLegStyle & ~kForPeople;
    else t.style = races(t) ? g_racer.style : fastest() ? kFastestStyle : calmStyle(t);
    if (fastest()) g_manner.bold(t.ped, t.vehicle, races(t), races(t) && !g_racer.ahead.follows);
    else g_manner.calm(t.ped, g_speed - 1);

    bool ok = false;
    const char* how = "";
    g_tasksGiven++;
    call(SET_VEHICLE_ENGINE_ON, t.vehicle, TRUE, TRUE, FALSE);
    if (t.rejoining) {
        ok = call(TASK_VEHICLE_GOTO_NAVMESH, t.ped, t.vehicle, vec(t.rejoinAt.x, t.rejoinAt.y, t.rejoinAt.z), speed, t.style, 4.0f);
        call(SET_DRIVE_TASK_CRUISE_SPEED, t.ped, speed);
        how = " around what is in the way";
    } else if (t.leg) {
        if (t.leg == Trip::kAround)
            ok = call(TASK_VEHICLE_GOTO_NAVMESH, t.ped, t.vehicle, vec(d.x, d.y, d.z), speed, t.style, float(kArriveOffRoad * 0.5));
        else  // the last argument is from how far the driver leaves the roads and heads straight for the point
            ok = call(TASK_VEHICLE_DRIVE_TO_COORD, t.ped, t.vehicle, vec(d.x, d.y, d.z), speed, 0, Hash(0), int(t.style),
                      float(kArriveOffRoad * 0.5), float(flatDist(at, d) + 100));
        call(SET_DRIVE_TASK_CRUISE_SPEED, t.ped, speed);
        how = t.leg == Trip::kAround ? " off the road, around obstacles" : " off the road, straight";
    } else if (t.kind == kCar) {
        const Hash style = t.style | (onGps(t) ? kGpsRoute : 0);
        if (onGps(t)) {
            ok = call(TASK_VEHICLE_DRIVE_WANDER, t.ped, t.vehicle, speed, style, TRUE);
            how = " on the GPS route";
        } else {
            const Pos& to = t.guided ? t.guide : t.haveRoad ? t.road : d;
            ok = call(TASK_VEHICLE_DRIVE_TO_COORD, t.ped, t.vehicle, vec(to.x, to.y, to.z), speed, 1, Hash(0), int(style),
                      float(kArrive[kCar] * 0.5), -1.0f);
            if (t.guided) how = " his own way along the roads";
        }
        call(SET_DRIVE_TASK_DRIVING_STYLE, t.ped, style);
        call(SET_DRIVE_TASK_CRUISE_SPEED, t.ped, speed);
    } else {
        if (t.kind == kBoat)  // the last vector isn't in the published signature, but without it a boat hardly moves
            ok = call(TASK_BOAT_MISSION, t.ped, t.vehicle, none, none, vec(d.x, d.y, d.z), kMissionGoto, speed, t.style,
                      float(kArrive[kBoat] * 0.5), 0, zero);
        else if (t.kind == kHeli)
            ok = call(TASK_HELI_MISSION, t.ped, t.vehicle, none, none, vec(d.x, d.y, d.z + 40), kMissionGoto, speed, 20.0f, -1.0f, 150,
                      40.0f, 0, zero, zero);
        else
            ok = call(TASK_PLANE_MISSION, t.ped, t.vehicle, none, none, vec(d.x, d.y, d.z + 200), kMissionGoto, speed, 50.0f, -1.0f, 300,
                      zero, zero);
    }
    log("%s task to %.0f, %.0f, %.0f at %.0f km/h (Speed %d)%s", kKindLog[t.kind], d.x, d.y, d.z, speed * 3.6, g_speed, how);
    return ok;
}

// Whether a car's pin is on a road, and where the road is left for it.
void findRoad(Trip& t, double otherZ) {
    double heading = 0, z = 0;
    t.haveRoad = roadNear(t.wp, 3000, otherZ, &t.road, &heading);
    if (!t.haveRoad) return;
    t.dest.z = t.road.z;
    t.offRoad = flatDist(t.road, t.wp) > kOnRoad && !is(IS_POINT_ON_ROAD, vec(t.wp.x, t.wp.y, t.road.z), t.vehicle);
    // A pin in the water: the road is as far as a car goes.
    if (t.offRoad && waterAt(t.wp.x, t.wp.y, &z)) t.offRoad = false;
    if (!t.offRoad) t.dest = t.road;
}

// Points a trip at a waypoint.
void setTarget(Trip& t, const Pos& wp, const Pos& at) {
    t.wp = wp;
    t.gpsLost = t.guided = t.lastStretch = t.findWater = t.rejoining = false;
    t.stillSince = -1;
    t.retries = 0;
    t.dest = wp;
    t.leg = Trip::kNoLeg;
    t.offRoad = t.haveRoad = t.noPin = false;
    t.ending = "You've arrived";
    if (t.kind == kCar) {
        t.dest.z = at.z;
        findRoad(t, at.z);
        g_nextRoute = 0;
        readRoute(t, at);
    } else if (t.kind == kBoat) {
        // Far-off water may not be known yet: head for the waypoint and look again on the way.
        t.findWater = !waterNear(wp, &t.dest);
        if (t.findWater) t.dest.z = at.z;
    } else {
        mapHeight(wp.x, wp.y, &t.dest.z);
    }
    t.closest = t.progressRef = flatDist(at, t.dest);
    t.noProgress = 0;
}

void stopTrip(const char* message) {
    if (!g_trip.on) return;
    g_trip.on = false;
    g_own.letGo("the trip is over");
    g_racer.stretchOver();
    if (exists(g_trip.ped)) {
        call(CLEAR_PED_TASKS, g_trip.ped, FALSE, FALSE);
        g_manner.calm(g_trip.ped, kDefaultSpeed - 1);  // the game's own auto-drive has the same driver
    }
    hold(kHeldTask, false);
    if (message) say("%s", message);
}

// When the driver can't get out of somewhere by himself, the player is told to take over, by the game's own kind of prompt.
struct TakeOver {
    bool on = false;

    void begin(const Pos& at) { on = true, from = at, until = g_clock + kTakeOverFor; }

    // Until the player has driven a few metres.
    bool look() {
        Ped ped;
        Vehicle vehicle;
        Pos at;
        if (on && (g_trip.on || g_clock > until || driver(&ped, &vehicle) || !coords(vehicle, &at) || flatDist(at, from) > kTakenOver)) on = false;
        return on;
    }

private:
    Pos from;
    double until = 0;
} g_takeOver;

void giveUp(const Pos& at, const char* why) {
    log("giving up at %.0f, %.0f, %.0f: %s", at.x, at.y, at.z, why);
    stopTrip("Take over: auto-drive can't get out of here");
    g_takeOver.begin(at);
    g_nextPromptLook = 0;
}

double arriveAt(const Trip& t) { return t.offRoad ? kArriveOffRoad : kArrive[t.kind]; }

// Off the road and to the pin.
void startLeg(Trip& t, const Pos& at) {
    double ground = 0;
    if (openGround(t.dest.x, t.dest.y, t.haveRoad ? t.road.z : NAN, t.haveRoad ? flatDist(t.road, t.dest) : 0, &ground)) t.dest.z = ground;
    t.leg = there(TASK_VEHICLE_GOTO_NAVMESH) ? Trip::kAround : Trip::kStraight;
    t.rejoining = false;
    t.legClosest = flatDist(at, t.dest);
    t.legSince = g_clock;
    t.stillSince = -1;
    t.retries = 0;
}

// Nothing to drive into on a straight line: no water, and no bank or wall in the ground's height.
bool straightIsClear(const Pos& from, const Pos& to) {
    const int steps = std::max(1, int(flatDist(from, to) / 5));
    double last = from.z, z = 0;
    for (int i = 1; i <= steps; i++) {
        const double k = double(i) / steps;
        if (!openGround(from.x + (to.x - from.x) * k, from.y + (to.y - from.y) * k, last, 5, &z) || std::fabs(z - last) > 2.5) return false;
        last = z;
    }
    return true;
}

void startTrip(int speed) {
    Trip t;
    if (const char* why = driver(&t.ped, &t.vehicle)) return say("%s", why);
    Pos wp, at;
    if (!waypoint(&wp)) return say("Set a waypoint on the map first");
    t.kind = kindOf(t.vehicle);
    if (t.kind == kNone) return say("Auto-drive doesn't work in trains");
    if (t.kind == kPlane) {
        const double height = heightOf(t.vehicle);
        if (height >= 0 && height < kAirborne) return say("Take off first, then start auto-drive");
    }
    if (!coords(t.vehicle, &at)) return;
    t.nextCheck = g_clock + kCheckEvery;
    setTarget(t, wp, at);
    if (flatDist(at, t.dest) < arriveAt(t)) return say("You're already there");
    if (t.offRoad && flatDist(at, t.dest) < kLegNear) startLeg(t, at);
    t.on = true;
    g_speed = speed;
    g_trip = t;
    g_own.newTrip();
    hold(kHeldTask, true);
    blockGameAutoDrive(true);
    if (!giveTask(g_trip)) return stopTrip("Auto-drive couldn't start (see AutoDriveUnlocked.log)");
    g_nextPromptLook = 0;  // the list of speeds shows it
}

// `step` 1 is R2, -1 is L2. R2 goes round: 1, 2, 3, 4, 1.
void changeSpeed(int step) {
    const int speed = step > 0 ? g_speed % kFastest + 1 : g_speed > 1 ? g_speed - 1 : 1;
    if (speed == g_speed || g_trip.phase == Phase::Stopping) return;
    const bool sameDriver = g_trip.kind == kCar && !fastest() && speed < kFastest && !g_trip.leg && !g_trip.rejoining;
    if (fastest()) g_racer.stretchOver(), g_own.letGo("another speed");
    g_speed = speed;
    if (fastest()) g_trip.rejoining = false, g_own.newSpeed();
    g_nextPromptLook = 0;
    log("Speed %d", speed);
    if (g_trip.phase != Phase::Driving) return;
    g_trip.stillSince = -1;
    if (sameDriver) g_manner.calm(g_trip.ped, speed - 1), g_trip.nextCheck = g_clock;  // he goes on as he is, only faster or slower
    else giveTask(g_trip);
}

void arrive(Trip& t) {
    if (t.kind == kPlane) return stopTrip("You're there: take the controls");
    if (t.kind == kHeli) {
        const Entity none;
        const Vector3 zero;
        t.phase = Phase::Landing;
        t.phaseUntil = g_clock + kLandTimeout;
        call(TASK_HELI_MISSION, t.ped, t.vehicle, none, none, vec(t.dest.x, t.dest.y, t.dest.z), kMissionLand, 10.0f, 10.0f, -1.0f, 0, 0.0f, 0,
             zero, zero);
        return say("Landing");
    }
    const bool own = races(t) && g_own.on;  // it stops by itself
    if (!own) g_own.letGo("the trip is over");
    if (!own && !call(TASK_VEHICLE_TEMP_ACTION, t.ped, t.vehicle, kBrakeToStop, int(kStopWithin * 1000))) return stopTrip(t.ending);
    t.phase = Phase::Stopping;
    t.phaseUntil = g_clock + kStopWithin;
}

// Which of the game's moves backs a car up. It is only certain once one of them has.
int g_reverse = 0;
bool g_reverseWorks = false;

void backUp(Trip& t, const Pos& at) {
    t.retries++;
    t.backedFrom = at;
    if (!call(TASK_VEHICLE_TEMP_ACTION, t.ped, t.vehicle, kReverse[g_reverse], int(kReverseFor * 1000))) return void(giveTask(t));
    t.phase = Phase::Reversing;
    t.phaseUntil = g_clock + kReverseFor;
}

// The next task leads around what is in the way, wherever a car can drive: to a point of the road further on, past the last car of a queue.
void goAround(Trip& t, const Pos& at) {
    gps::Path path;
    if (t.leg || !there(TASK_VEHICLE_GOTO_NAVMESH) || !gps::along(g_route, {at.x, at.y}, &path, facing(t.vehicle))) return;
    lookAround(t, at);
    std::vector<gps::Seen> seen = gps::see(path, g_others);
    std::sort(seen.begin(), seen.end(), [](const gps::Seen& a, const gps::Seen& b) { return a.gap < b.gap; });
    double end = 0;  // of the queue, m ahead
    for (const gps::Seen& o : seen)
        if (o.gap > -1 && o.gap < end + kInQueue && std::fabs(o.speed) < 2 && std::fabs(o.side - path.side) < traffic::kLane / 2) end = o.gap + o.length;
    const double ahead = std::clamp(end + kAroundPast, kAroundLeast, kAroundMost);
    const size_t i = size_t((gps::kBehind + ahead) / gps::kStep);
    if (i >= path.p.size()) return;
    const double z = roadHeight(path.p[i].x, path.p[i].y);
    t.rejoining = true, t.rejoinAt = {path.p[i].x, path.p[i].y, std::isfinite(z) ? z : at.z};
    t.rejoinUntil = g_clock + 2 + 1.5 * ahead / (kAroundKmh / 3.6);
}

void backedUp(Trip& t, const Pos& at) {
    const double metres = gps::dot(Vec{t.backedFrom.x - at.x, t.backedFrom.y - at.y}, facing(t.vehicle));
    log("backed up %.1f m with the game's move %d", metres, kReverse[g_reverse]);
    if (metres >= 1) g_reverseWorks = true;
    else if (!g_reverseWorks) g_reverse = (g_reverse + 1) % int(std::size(kReverse));
    t.phase = Phase::Driving;
    // The same way again leads to the back of the same car, and didn't help the first time either.
    if (t.retries >= 2 || inFront(t, at) != Front::Nobody) goAround(t, at);
    giveTask(t);
}

// Whether nobody could drive it any more. Then the trip is over.
bool helplessNow(Trip& t, const Pos& at, double speed, double dt) {
    const bool helpless = (speed < 3 && (is(IS_ENTITY_UPSIDEDOWN, t.vehicle) || (t.kind != kBoat && is(IS_ENTITY_IN_WATER, t.vehicle)))) ||
                          (there(IS_VEHICLE_DRIVEABLE) && !is(IS_VEHICLE_DRIVEABLE, t.vehicle, FALSE, FALSE));
    t.helpless = helpless ? t.helpless + dt : 0;
    if (t.helpless > kHelpless) return giveUp(at, "it lies on its roof, in the water or is broken down"), true;
    return false;
}

// Whether it gets anywhere, and if not, what its driver tries next. True when he was given something else to do, or has had his time.
bool stuckNow(Trip& t, const Pos& at, double speed, double left, double dt) {
    const bool car = t.kind == kCar, calm = !fastest();
    if (helplessNow(t, at, speed, dt)) return true;
    if (speed > 7 && !t.stuck.trying()) t.roadside = false, t.retries = 0;

    stuck::Driver doing = stuck::Driver::Tries;
    if (car && speed < 1) {
        if (readInput(t.vehicle, kThrottle, 0) > 0.05) t.triedAt = g_clock;
        const Front front = inFront(t, at);
        if (front == Front::Somebody || (calm && is(IS_VEHICLE_STOPPED_AT_TRAFFIC_LIGHTS, t.vehicle))) doing = stuck::Driver::Waits;
        else if (calm && front == Front::Nobody && g_clock - t.triedAt > 1.5) doing = readInput(t.vehicle, kBrakes, 0) > 0.05 ? stuck::Driver::Waits : stuck::Driver::Idles;
    }
    const Vec nose = facing(t.vehicle);
    const stuck::Next next = t.stuck.look(g_clock, at.x, at.y, std::atan2(nose.y, nose.x), speed, doing, calm, !car ? stuck::kSlow : calm ? stuck::kCalm : stuck::kFastest);
    if (next == stuck::Next::Nothing) return false;
    if (next == stuck::Next::GiveUp) return giveUp(at, "it got nowhere"), true;
    log("getting nowhere for %.1f s at %.0f, %.0f, %.0f: %s", t.stuck.nowhere, at.x, at.y, at.z,
        next == stuck::Next::Again ? "the task once more" : "backing up");
    if (car && left < kLegNear && t.roadLeft < kLegNear) {
        t.offRoad = true, t.dest = {t.wp.x, t.wp.y, at.z};
        startLeg(t, at);
    } else if (car) {
        t.rejoining = false;
        t.roadside = besideTheRoad(t, at) != Beside::Drop;
        if (next == stuck::Next::BackUp) {
            if (roomBehind(t, at) > kReverseFrom) return backUp(t, at), true;
            goAround(t, at);
        }
    }
    giveTask(t);
    return true;
}

// On the GPS line, and going its way.
bool alongRoute(const Pos& at, const Vehicle& vehicle) {
    gps::Path path;
    const Vec f = facing(vehicle);
    if (!gps::along(g_route, {at.x, at.y}, &path, f) || std::fabs(path.side) > 15) return false;
    const Vec way = path.tangent(std::min(size_t(gps::kBehind / gps::kStep), path.p.size() - 1));
    return way.x * f.x + way.y * f.y > 0.7;
}

// A car that keeps moving without getting closer has no GPS route to follow, or drove past its end.
bool lostRoute(Trip& t, double left, double speed, double dt) {
    t.closest = std::fmin(t.closest, left);
    if (left < t.progressRef - kProgressStep) {
        t.progressRef = left;
        t.noProgress = 0;
    } else if (speed >= 3) {
        t.noProgress += dt;
    }
    return t.noProgress >= kNoProgressFor || (t.closest < 80 && left > t.closest + kPastEnd);
}

// The last leg. First the driver's own way around walls and fences; if that gets nowhere, straight there when the ground
// allows it; else this is where the trip ends.
void checkLeg(Trip& t, const Pos& at, double left, double speed) {
    if (left < t.legClosest - 2) t.legClosest = left, t.legSince = g_clock;
    if (speed >= 0.5) t.stillSince = -1;
    else if (t.stillSince < 0) t.stillSince = g_clock;
    const bool still = t.stillSince >= 0 && g_clock - t.stillSince > kStillLeg, lost = g_clock - t.legSince > kLegStuck;
    if (!still && !lost) return;
    if (left < 10) return arrive(t);  // the driver has stopped a little short
    t.stillSince = -1;
    if (still && !lost && t.retries == 0 && roomBehind(t, at) > kReverseFrom) return backUp(t, at);
    if (t.leg == Trip::kAround && straightIsClear(at, t.dest)) {
        t.leg = Trip::kStraight;
        t.legSince = g_clock;
        t.legClosest = left;
        t.retries = 0;
        giveTask(t);
        return;
    }
    log("the last leg ends %.0f m from the pin", left);
    t.ending = "This is as close as auto-drive can get";
    arrive(t);
}

// Near the pin, but the road still has a long way to go to it: on a bridge over it, or on the road next to it.
bool passingBy(const Trip& t, const Pos& at, double left) {
    if (t.kind != kCar || t.leg || t.gpsLost || g_route.empty() || int(g_route.size()) >= kRoutePoints) return false;
    if (std::hypot(g_route.back().x - t.wp.x, g_route.back().y - t.wp.y) > 60) return false;
    return gps::remaining(g_route, {at.x, at.y}, facing(t.vehicle)) > left * 3 + 150;
}

void checkTrip(Trip& t, double dt) {
    Ped ped;
    Vehicle vehicle;
    if (driver(&ped, &vehicle) || ped != t.ped || vehicle != t.vehicle) return stopTrip("Auto Drive off");
    const double speed = speedOf(vehicle);
    Pos at, wp;
    if (!coords(vehicle, &at)) return;

    if (t.phase == Phase::Stopping) {
        if (speed >= 0.7 && g_clock < t.phaseUntil) {
            // Its brakes don't do it, or it doesn't drive any more: then the game's own move.
            if (g_own.on ? g_own.stopsBadly(speed) : g_own.owes) g_own.letGo("it doesn't stop"), g_own.owes = false, call(TASK_VEHICLE_TEMP_ACTION, t.ped, t.vehicle, kBrakeToStop, int(kStopWithin * 1000));
            return;
        }
        log("stopping took %.1f s%s", g_clock - t.phaseUntil + kStopWithin, speed >= 0.7 ? ", and it still rolls" : "");
        return stopTrip(t.ending);
    }
    if (t.phase == Phase::Landing) {
        const double height = heightOf(vehicle);
        if ((height >= 0 && height < 2.5 && speed < 1) || g_clock > t.phaseUntil) stopTrip("You've arrived");
        return;
    }
    if (t.phase == Phase::Reversing) {
        if (g_clock >= t.phaseUntil || roomBehind(t, at) < 1) backedUp(t, at);
        return;
    }

    if (t.kind == kCar && !t.haveRoad && !t.leg && flatDist(at, t.wp) < 400) findRoad(t, at.z);  // too far to know before
    double left = flatDist(at, t.dest), toRoadEnd = 1e9;
    if (t.kind != kBoat) left = std::fmin(left, flatDist(at, t.wp));
    if (!waypoint(&wp)) {
        // The game clears a waypoint once you get close: carry on to where it was.
        if (t.offRoad && (t.noPin || left < kLegNear)) {
            t.noPin = true;
            wp = t.wp;
            if (!t.leg) {
                startLeg(t, at);
                giveTask(t);
            }
        } else if (left < std::fmax(80, kArrive[t.kind] * 1.5)) {
            return arrive(t);
        } else {
            return stopTrip("Auto Drive off: the waypoint was removed");
        }
    }
    if (flatDist(wp, t.wp) > kRetarget) {
        setTarget(t, wp, at);
        giveTask(t);
        return say("New waypoint");
    }
    if (left < arriveAt(t) + (t.leg ? speed * 0.3 : 0) && !passingBy(t, at, left)) return arrive(t);
    if (t.leg) return checkLeg(t, at, left, speed);
    if (t.kind == kCar || t.offRoad) readRoute(t, at);
    // The game hands out only the first part of a long GPS line: that one's end is not the road's.
    const bool whole = !g_route.empty() && int(g_route.size()) < kRoutePoints;
    const double along = g_route.empty() ? -1 : gps::remaining(g_route, {at.x, at.y}, facing(vehicle));
    if (t.offRoad) {
        // The GPS line ends where the road does for this pin; the nearest road point is the next best guess.
        if (whole || g_route.empty()) toRoadEnd = flatDist(at, whole ? Pos{g_route.back().x, g_route.back().y, t.road.z} : t.road);
        if (whole && along > 60) toRoadEnd = std::fmax(toRoadEnd, along);  // it may pass close by its own end first
        if (toRoadEnd < 12 + speed || (left < 25 && !passingBy(t, at, left))) {
            startLeg(t, at);
            giveTask(t);
            return;
        }
    }
    // The road goes no closer, and the pin is still further off. The game doesn't always say that no road is near it.
    if (t.kind == kCar && !t.offRoad && left < kLegFar && (whole ? along >= 0 && along < kRoadEnds && left > along + 12 : g_route.empty() && left < kLegNear)) {
        if (t.endsSince < 0) t.endsSince = g_clock;
        if (g_clock - t.endsSince > (whole ? kRoadEndsFor : 2)) {
            log("the road ends %.0f m from the pin: the rest is off the road", left);
            t.offRoad = true, t.dest = {t.wp.x, t.wp.y, at.z};
            startLeg(t, at);
            giveTask(t);
            return;
        }
    } else {
        t.endsSince = -1;
    }
    t.roadLeft = along < 0 ? std::fmin(left, toRoadEnd) : whole ? along : std::fmax(along + flatDist({g_route.back().x, g_route.back().y, 0}, t.dest), 0);
    if (t.findWater && left < kFindWater) {
        t.findWater = false;
        if (waterNear(t.wp, &t.dest)) {
            t.closest = t.progressRef = flatDist(at, t.dest);
            giveTask(t);
            return;
        }
    }

    if (races(t) && g_own.astray) {
        t.onLine = -1, t.noProgress = 0, t.closest = t.progressRef = left;  // it knows, and waits for a new way
    } else if (t.kind == kCar || t.kind == kBoat) {
        if (!t.lastStretch && (t.kind == kCar && along >= 0 && whole ? t.roadLeft : std::fmin(left, toRoadEnd)) < 40 + speed * speed / (2 * (fastest() ? kBrakeFastest : kBrake))) {
            t.lastStretch = true;
            if (t.kind == kBoat) giveTask(t);
        }
        // By the GPS line it is getting there, whatever the straight distance does: a road may lead away from the pin, or
        // pass right by it on a bridge, before it gets there.
        const bool byLine = t.kind == kCar && !t.gpsLost && along >= 0;
        if (byLine && along > 60) {
            if (t.onLine < 0) t.onLine = along, t.noProgress = 0;
            if (along < t.onLine - kProgressStep || along > t.onLine + 200) t.onLine = along, t.noProgress = 0;  // or a new way
            else if (speed >= 3 && (whole || !alongRoute(at, vehicle))) t.noProgress += dt;  // a line that is cut off keeps its length
            t.closest = t.progressRef = left;
        } else if (t.onLine >= 0) {
            t.onLine = -1, t.noProgress = 0;
        }
        // The line is back: follow it again.
        if (t.gpsLost && t.kind == kCar && along > 60 && !t.leg) {
            t.lineBack += dt;
            if (t.lineBack > 2) {
                t.gpsLost = false, t.lineBack = 0, t.onLine = -1, t.noProgress = 0;
                log("back on the GPS route");
                giveTask(t);
                return;
            }
        } else {
            t.lineBack = 0;
        }
        if (byLine && along > 60 ? t.noProgress >= kNoProgressFor : lostRoute(t, left, speed, dt)) {
            if (t.offRoad && (t.gpsLost || left < 300)) {
                startLeg(t, at);
                giveTask(t);
                return;
            }
            if (t.kind == kBoat || t.gpsLost) return stopTrip("This is as close as auto-drive can get");
            t.gpsLost = true;
            t.lastStretch = false;
            t.closest = t.progressRef = left;
            t.noProgress = 0;
            log("the GPS route isn't getting closer: driving to the nearest road instead");
            giveTask(t);
            return;
        }
    }

    if (races(t)) {
        g_own.think(t, at, speed);
        if (g_own.quits) return;  // tick() goes on at Speed 3
        if (g_own.takes()) {
            if (helplessNow(t, at, speed, dt)) return;
            if (g_own.lost) return giveUp(at, g_own.lost);
            if (g_engine.dead(vehicle, speed)) log("full gas, but the car only rolls at %.0f km/h: the engine is started again", speed * 3.6), call(SET_VEHICLE_ENGINE_ON, vehicle, TRUE, TRUE, FALSE);
            t.told = g_own.hands.wantsSpeed;
            return;
        }
        if (g_own.owes) return void(giveTask(t));
    }
    if (t.rejoining) {
        if (flatDist(at, t.rejoinAt) < 6 || g_clock > t.rejoinUntil) {
            t.rejoining = false;
            giveTask(t);
        }
    } else if (t.kind == kCar) {
        if (g_engine.dead(vehicle, speed)) {
            log("full gas, but the car only rolls at %.0f km/h: the engine is started again", speed * 3.6);
            return void(giveTask(t));
        }
        if (fastest()) {
            g_racer.look(t, at, speed), g_manner.bold(ped, vehicle, true, !g_racer.ahead.follows);
            if (guideOn(t, at, speed, g_racer.clear, g_racer.style & kRoadside)) return void(giveTask(t));
        }
        const double target = targetSpeed(t), asked = fastest() ? target : eased(target, t.told, speed, dt);
        if (std::fabs(asked - t.told) > (fastest() ? 0.5 : 0.1)) call(SET_DRIVE_TASK_CRUISE_SPEED, ped, float(t.told = asked));
        const Hash style = fastest() ? g_racer.style : calmStyle(t);
        if (style != t.style) call(SET_DRIVE_TASK_DRIVING_STYLE, ped, (t.style = style) | (onGps(t) ? kGpsRoute : 0));
    }
    stuckNow(t, at, speed, left, dt);
}

// ---- Skip the trip -------------------------------------------------------------------------------------------------

enum class SkipPhase { Fading, Streaming, Settling };

struct Skip {
    bool on = false;
    Ped ped;
    Vehicle vehicle;
    Kind kind = kCar;
    SkipPhase phase = SkipPhase::Fading;
    double since = 0, nextLook = 0, tripSeconds = 0;
    Pos target, from;
    float fromHeading = 0;
    double travelHeading = 0;
    bool faded = false, focused = false, scene = false, moved = false;
    bool haveRoad = false, haveWater = false;
    Pos road, water;
    double roadHeading = 0;
};

Skip g_skip;

void place(const Vehicle& vehicle, const Pos& at, double heading) {
    call(SET_ENTITY_COORDS_NO_OFFSET, vehicle, vec(at.x, at.y, at.z), FALSE, FALSE, FALSE, 0.0f);
    call(SET_ENTITY_HEADING, vehicle, float(heading));
}

// Puts back everything a skip holds: the vehicle, the streaming focus and the screen.
void finishSkip(const char* message) {
    Skip& s = g_skip;
    s.on = false;
    if (exists(s.vehicle)) call(FREEZE_ENTITY_POSITION, s.vehicle, FALSE);
    if (s.focused) {
        call(LOAD_SCENE_STOP);
        call(CLEAR_FOCUS);
    }
    if (s.faded) call(REVOKE_SCREEN_FADE_OUT, kFadeId, kFadeMs, 21);
    hold(kHeldSkip, false);
    if (message) say("%s", message);
}

void abortSkip(const char* message) {
    if (g_skip.moved && exists(g_skip.vehicle)) place(g_skip.vehicle, g_skip.from, g_skip.fromHeading);
    finishSkip(message);
}

// The story's runner is held for as long as a mission is in progress.
bool onMission() {
    VhFlow f = {};
    return g_hook.getFlowState && g_hook.getFlowState(&f) && f.running && !f.ticking;
}

void startSkip() {
    Skip s;
    if (const char* why = driver(&s.ped, &s.vehicle)) return say("%s", why);
    Pos wp;
    if (!waypoint(&wp)) return say("Set a waypoint on the map first");
    if (onMission()) return say("You can't skip a trip during a mission");
    if (is(IS_PLAYER_SWITCH_IN_PROGRESS)) return;
    s.kind = kindOf(s.vehicle);
    if (s.kind == kNone) return say("You can't skip a trip in a train");
    if (!coords(s.vehicle, &s.from)) return;
    const double distance = flatDist(s.from, wp);
    if (distance < kSkipMin) return say("You're already there");

    stopTrip(nullptr);
    blockGameAutoDrive(true);
    s.target = wp;
    mapHeight(wp.x, wp.y, &s.target.z);
    s.fromHeading = get<float>(GET_ENTITY_HEADING, 0.f, s.vehicle);
    s.travelHeading = std::atan2(s.from.x - wp.x, wp.y - s.from.y);
    s.tripSeconds = distance * (s.kind == kCar ? 1.3 : 1) / (s.kind == kCar || s.kind == kBoat ? g_theirs[s.kind].speed(0, kDefaultSpeed - 1) : g_set.kmh[s.kind][kDefaultSpeed - 1] / 3.6);
    s.since = g_clock;
    s.on = true;
    log("skip: %s to %.0f, %.0f, %.0f", kKindLog[s.kind], s.target.x, s.target.y, s.target.z);
    hold(kHeldSkip, true);
    s.faded = call(INITIATE_SCREEN_FADE_OUT, kFadeId, kFadeMs, 0, 0, 0, FALSE, 0, 21);
    g_skip = s;
}

void beginStreaming(Skip& s) {
    const Vector3 p = vec(s.target.x, s.target.y, s.target.z);
    call(FREEZE_ENTITY_POSITION, s.vehicle, TRUE);
    s.focused = true;
    call(SET_FOCUS_POS_AND_VEL, p, Vector3());
    if (is(IS_LOAD_SCENE_ACTIVE)) call(LOAD_SCENE_STOP);
    s.scene = is(LOAD_SCENE_START_SPHERE, p, 55.0f, 0);
    s.phase = SkipPhase::Streaming;
    s.since = g_clock;
}

// Where to put the vehicle, once the game has loaded the place; false until then.
bool arrivalSpot(Skip& s, Pos* spot, double* heading) {
    *heading = s.travelHeading;
    if (s.kind == kHeli || s.kind == kPlane) {
        *spot = {s.target.x, s.target.y, std::fmax(s.target.z, 0) + kSkipHeight[s.kind]};
        return true;
    }
    if (s.kind == kBoat) {
        if (!s.haveWater) s.haveWater = waterNear(s.target, &s.water);
        *spot = {s.water.x, s.water.y, s.water.z + 0.5};
        return s.haveWater;
    }
    Pos road = s.road, open;
    double roadHeading = s.roadHeading, ground = 0;
    if (!s.haveRoad && roadNear(s.target, 3000, s.target.z, &road, &roadHeading) && g_clock - s.since > kStreamMin)
        s.haveRoad = true, s.road = road, s.roadHeading = roadHeading;  // the roads there have had time to load
    const double away = s.haveRoad ? flatDist(s.road, s.target) : 1e9;
    if (away < 30) *heading = s.roadHeading;
    // On the pin itself, or the nearest open ground to it. A pin on the road goes in its lane.
    if (away > kOnRoad && g_clock - s.since > kStreamMin && parkingNear(s.target, s.haveRoad, s.road, &open)) {
        *spot = {open.x, open.y, open.z + 0.8};
        return true;
    }
    if (!s.haveRoad || away > 300 || (away > kOnRoad && g_clock - s.since < kSkipToRoad)) return false;
    if (!loadedGround(s.road.x, s.road.y, s.road.z + 3, &ground)) return false;
    *spot = {s.road.x, s.road.y, ground + 0.8};
    *heading = s.roadHeading;
    return true;
}

void tickSkip() {
    Skip& s = g_skip;
    if (!exists(s.vehicle) || !exists(s.ped)) return finishSkip("Trip skip cancelled");
    const double waited = g_clock - s.since;

    if (s.phase == SkipPhase::Fading) {
        if (!s.faded || is(IS_SCREEN_FADED_OUT) || waited > kFadeWait) beginStreaming(s);
    } else if (s.phase == SkipPhase::Streaming) {
        if (g_clock < s.nextLook) return;
        s.nextLook = g_clock + kCheckEvery;
        const Pos& p = s.haveRoad && flatDist(s.road, s.target) <= kOnRoad ? s.road : s.target;
        call(REQUEST_COLLISION_AT_COORD, vec(p.x, p.y, p.z));
        Pos spot;
        double heading = 0;
        const bool found = arrivalSpot(s, &spot, &heading);
        const bool loaded = !s.scene || is(IS_LOAD_SCENE_LOADED);
        if (found && ((loaded && waited > kStreamMin) || waited > kStreamMax)) {
            s.moved = true;
            if (s.kind == kCar) log("skip: put down %.0f m from the pin", flatDist(spot, s.target));
            place(s.vehicle, spot, heading);
            if (s.kind == kCar) call(SET_VEHICLE_ON_GROUND_PROPERLY, s.vehicle, TRUE, 0, TRUE);
            if (s.kind == kHeli) call(SET_HELI_BLADES_FULL_SPEED, s.vehicle);
            call(FREEZE_ENTITY_POSITION, s.vehicle, FALSE);
            if (s.kind == kPlane) call(SET_VEHICLE_FORWARD_SPEED, s.vehicle, float(g_set.kmh[kPlane][kDefaultSpeed - 1] / 3.6), FALSE);
            s.phase = SkipPhase::Settling;
            s.since = g_clock;
        } else if (waited > kStreamMax) {
            abortSkip(s.kind == kBoat ? "No water near that waypoint, so you're still where you were"
                                      : "No open ground near that waypoint, so you're still where you were");
        }
    } else if (waited > kSettle) {
        if (s.kind == kBoat && !is(IS_ENTITY_IN_WATER, s.vehicle))
            return abortSkip("No open water near that waypoint, so you're still where you were");
        const int clock = int(std::fmin(s.tripSeconds * kClockRate, kMaxSkipClock));
        call(ADD_TO_CLOCK_TIME, clock / 3600, clock / 60 % 60, clock % 60);
        finishSkip(s.kind == kHeli || s.kind == kPlane ? "You're there: take the controls" : "You've arrived");
    }
}

// ---- Controls ------------------------------------------------------------------------------------------------------

bool g_key[256];
VhPad g_pad;

void onKey(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL, BOOL isUpNow) {
    if (key < 256) g_key[key] = !isUpNow;
}

// Held since a press the game's window got. A release it missed (Alt+Tab) shows in the second check.
bool keyDown(int vk) {
    if (vk == 0) return false;
    if (g_key[vk] && !(GetAsyncKeyState(vk) & 0x8000)) g_key[vk] = false;
    return g_key[vk];
}

bool padDown(WORD button) { return (g_pad.buttons & button) != 0; }

bool controlDown(Hash input) { return is(IS_CONTROL_PRESSED, 0, input); }

bool g_layerPad = false, g_ownPad = false, g_gameCircle = false;
pspad::Pad g_psPad;

template <typename T>
void strongest(T& stick, double v) {
    if (sane(v) && std::fabs(v) > std::abs(int(stick))) stick = T(std::fmax(-32767, std::fmin(v, 32767)));
}

// The controller: from the layer, from Windows for a PlayStation pad, and from the game.
void readPad() {
    g_layerPad = g_hook.getPadState && g_hook.getPadState(&g_pad);
    if (!g_layerPad) g_pad = VhPad();
    pspad::State own;
    g_ownPad = g_psPad.read(&own);
    if (g_ownPad) {
        g_pad.buttons |= own.buttons;
        g_pad.leftTrigger = std::max(g_pad.leftTrigger, own.lt);
        g_pad.rightTrigger = std::max(g_pad.rightTrigger, own.rt);
        strongest(g_pad.thumbLX, own.lx);
        strongest(g_pad.thumbLY, own.ly);
    }
    g_gameCircle = std::any_of(kCircle, kCircle + kCircleUsed, [](const Named& c) { return controlDown(c.input); });
    if (g_gameCircle) g_pad.buttons |= kPadDuck;
    if (std::any_of(std::begin(kInputTriangle), std::end(kInputTriangle), controlDown)) g_pad.buttons |= kPadSkip;
    if (controlDown(kInputR2)) g_pad.rightTrigger = 255;
    if (controlDown(kInputL2)) g_pad.leftTrigger = 255;
    strongest(g_pad.thumbLX, get<float>(GET_CONTROL_NORMAL, 0.f, 0, kInputStickX) * 32767.0);
    strongest(g_pad.thumbLY, get<float>(GET_CONTROL_NORMAL, 0.f, 0, kInputStickY) * 32767.0);
}

// The player is steering. R2 and L2 change the speed instead, as in the game.
bool steering(Kind kind) {
    for (int vk : {int('A'), int('D'), VK_SPACE, VK_LEFT, VK_RIGHT})
        if (keyDown(vk)) return true;
    return std::abs(int(g_pad.thumbLX)) > 16384 || ((kind == kHeli || kind == kPlane) && std::abs(int(g_pad.thumbLY)) > 19660);
}

// One of the two speed controls, told apart from being held since before the drive began.
struct Pedal {
    bool down = true;
    bool pressed(BYTE trigger, const Hash (&inputs)[4], int key, int otherKey) {
        const bool now = trigger > (down ? kTriggerUp : kTriggerDown) || keyDown(key) || keyDown(otherKey) ||
                         (!(g_own.state() && g_controls.way == Controls::kPad) && std::any_of(std::begin(inputs), std::end(inputs), controlDown));  // else that is this plugin
        const bool fresh = now && !down;
        down = now;
        return fresh;
    }
};
Pedal g_faster, g_slower;

// 1 for a press of R2, -1 for L2, or 0.
int speedStep() {
    const bool faster = g_faster.pressed(g_pad.rightTrigger, kInputFaster, 'W', VK_UP);
    const bool slower = g_slower.pressed(g_pad.leftTrigger, kInputSlower, 'S', VK_DOWN);
    return int(faster) - int(slower);
}

enum class Action { None, Drive, SkipTrip };

struct Hold {
    Action action = Action::None;
    double since = 0;
    bool byDuck = false, done = false;
    bool cinematic = false, gameWasOn = false;
};

bool g_measured = false;
double g_holdSeconds = kFirstHold;
Hold g_hold;

// What is being held now, and whether it is the duck control.
Action heldAction(bool* byDuck) {
    *byDuck = false;
    if (keyDown(g_set.keyDrive)) return Action::Drive;
    if (keyDown(g_set.keySkip)) return Action::SkipTrip;
    if (!padDown(kPadDuck)) return Action::None;
    *byDuck = true;
    return Action::Drive;
}

void rememberHold(double seconds) {
    if (seconds < kHoldMin || seconds > kHoldMax) return;
    if (!g_measured || std::fabs(seconds - g_holdSeconds) > 0.03) {
        char text[16];
        snprintf(text, sizeof text, "%.3f", seconds);
        WritePrivateProfileStringA("AutoDriveUnlocked", "measured_hold_s", text, g_ini);
        log("the game's auto-drive hold is %.2f s: using the same", seconds);
    }
    g_holdSeconds = seconds;
    g_measured = true;
}

// The action whose hold has just completed, or None.
Action completedHold() {
    bool byDuck = false;
    const Action action = heldAction(&byDuck);
    if (action == Action::None) {
        g_hold = Hold();
        return Action::None;
    }
    if (g_hold.action == Action::None || (g_hold.action != action && !g_hold.done)) {
        g_hold = Hold();
        g_hold.action = action;
        g_hold.byDuck = byDuck;
        g_hold.since = g_clock;
        g_hold.cinematic = byDuck && is(IS_CINEMATIC_CAM_RENDERING);
        g_hold.gameWasOn = g_hold.cinematic && gameAutoDrive();
        return Action::None;
    }
    if (g_hold.done) return Action::None;

    const double held = g_clock - g_hold.since;
    double wait = g_holdSeconds;
    if (action == Action::Drive && g_hold.cinematic && !g_trip.on) {
        // This is the game's own control here: leave it to the game, and step in only if it refuses.
        if (g_hold.gameWasOn) {
            g_hold.done = true;
            return Action::None;
        }
        if (gameAutoDrive()) {
            g_hold.done = true;
            rememberHold(held);
            return Action::None;
        }
        wait = g_measured ? g_holdSeconds + kGameFirst : kGameFirstUnmeasured;
    }
    if (held < wait) return Action::None;
    g_hold.done = true;
    // Crouching on foot, or ducking as a passenger, is not a request to drive.
    Ped ped;
    Vehicle vehicle;
    if (byDuck && driver(&ped, &vehicle)) return Action::None;
    return action;
}

// ---- The game's own list of speeds ---------------------------------------------------------------------------------

// In the cinematic camera the game shows "Speed 1 [2] 3" in a prompt of its own. The words of that stand behind a text label of the game, one for
// each speed, and ViceHook can give a label other words. Which labels those are isn't published, so they are found the first time
// the list is on the screen: a prompt on the screen has the number of its label in it, and only few labels have such a line behind them. They
// are kept in the .ini, so that the 4 is there from the start the next time.
class GameList {
public:
    // The labels that were found before.
    void read() {
        char key[24], text[24];
        for (int i = 0; i <= 3; i++) {
            snprintf(key, sizeof key, "list_label%d", i);
            GetPrivateProfileStringA("AutoDriveUnlocked", key, "", text, sizeof text, g_ini);
            labels[i] = uint32_t(strtoul(text, nullptr, 0));
        }
    }

    // The game may load its words after this plugin has started, and load them anew later. So the known labels get their 4 as soon as there are
    // words behind them, and once more every second.
    void keep() {
        if (g_clock < nextKeep) return;
        nextKeep = g_clock + 1;
        for (int i = 0; i <= 3; i++) {
            if (lines[i].is) {
                g_hook.textLabelSet(labels[i], lines[i].withFour().c_str());
            } else if (labels[i] && !extend(labels[i]) && !wordsOf(labels[i]).empty()) {
                log("the game's list of speeds: the label for %d is something else now", i);
                labels[i] = 0;
            }
        }
    }

    // Whether the list for one of the game's speeds has the 4 in it.
    bool has(int speed) const { return lines[speed].is || lines[0].is; }

    // The list with the brackets around one of the four speeds, in the game's own words once those are known.
    std::string line(int speed) const {
        for (int i = 1; i <= 3; i++)
            if (!lines[i].is) return speed_list::usual(speed);
        return speed == kFastest ? lines[3].atFour() : lines[speed].withFour();
    }

    // Looks for the label while the game's list is on the screen.
    void look(int speed) {
        if (!g_set.extendList || has(speed) || !g_hook.textLabelGet || !g_hook.textLabelSet) return;
        if (speed != lookingFor) lookingFor = speed, waiting.clear(), next = g_clock + 0.2, looks = 0;
        if (waiting.empty() && g_clock >= next && looks < 40) {
            looks++, next = g_clock + kCheckEvery;
            for (const GamePrompt& p : promptsOnScreen()) {
                collect(p.row, 0x200);
                if (p.linked) collect(p.linked, 0xC00);
            }
        }
        for (int i = 0; i < 60 && !waiting.empty(); i++) {
            const uint32_t label = waiting.back();
            waiting.pop_back();
            if (extend(label)) return waiting.clear();
        }
        if (looks == 40 && waiting.empty()) looks++, note();
    }

private:
    speed_list::List lines[4];  // by the speed in brackets; 0 is a list that has none in it
    uint32_t labels[4] = {};    // and the label that each stands behind
    int lookingFor = 0, looks = 0;
    double next = 0, nextKeep = 0;
    std::vector<uint32_t> waiting, seen;  // what may be a label and wasn't tried yet, and all there were, in order

    void collect(uint64_t from, size_t size) {
        std::vector<uint32_t> values(size / 4);
        if (!copyMemory(from, values.data(), size)) return;
        for (const uint32_t v : values) {
            const auto at = std::lower_bound(seen.begin(), seen.end(), v);
            if (v < 0x10000 || (at != seen.end() && *at == v) || seen.size() > 200000) continue;
            seen.insert(at, v);
            waiting.push_back(v);
        }
    }

    // The words behind a label; empty when it has none, or when the game hasn't loaded them.
    static std::string wordsOf(uint32_t label) {
        char words[512] = "";
        return g_hook.textLabelGet(label, words, sizeof words) > 0 ? words : "";
    }

    // Puts a 4 into the words behind a label, if those are the list of speeds.
    bool extend(uint32_t label) {
        const speed_list::List list = speed_list::read(wordsOf(label));
        if (!list.is || !g_hook.textLabelSet(label, list.withFour().c_str())) return false;
        lines[list.speed] = list, labels[list.speed] = label;
        log("the game's list of speeds is label %08X: \"%s\" is now \"%s\"", label, list.text.c_str(), list.withFour().c_str());
        char key[24], text[24];
        snprintf(key, sizeof key, "list_label%d", list.speed);
        snprintf(text, sizeof text, "0x%08X", label);
        WritePrivateProfileStringA("AutoDriveUnlocked", key, text, g_ini);
        return true;
    }

    // It isn't where it was looked for. What there is instead goes into the log.
    void note() {
        log("the game's list of speeds wasn't found (%d numbers tried). The prompts on the screen:", int(seen.size()));
        for (const GamePrompt& p : promptsOnScreen()) {
            char words[100] = "";
            for (size_t i = 0; p.linked && i + 1 < sizeof words; i++) {
                const char c = peek<char>(p.linked + kPromptWords + i);
                if (c < ' ' || c > '~') break;
                words[i] = c;
            }
            log("  %08X at %llx, linked %llx, buttons %d: %08X %08X, words \"%s\"", peek<uint32_t>(p.row + 0x24), static_cast<unsigned long long>(p.row),
                static_cast<unsigned long long>(p.linked), p.linked ? peek<int>(p.linked + kPromptButtons) : -1, p.linked ? peek<uint32_t>(p.linked + kPromptInputs) : 0,
                p.linked ? peek<uint32_t>(p.linked + kPromptInputs + 4) : 0, words);
        }
    }
} g_gameList;

// ---- The prompts ---------------------------------------------------------------------------------------------------

// One of the game's own prompts, drawn by the game with the player's buttons or keys.
class Prompt {
public:
    Prompt(const char* envName, Hash input, Hash second = 0) : envName(envName), input(input), second(second) {}

    void remove() {
        if (handle && g_hook.hudPromptDelete) g_hook.hudPromptDelete(handle);
        if (!text.empty()) SetEnvironmentVariableA(envName, nullptr);
        handle = 0;
        text.clear();
    }

    // Shows some words, or nothing for none. False when the game wouldn't show new ones.
    bool show(const std::string& wanted) {
        if (wanted.empty()) return remove(), true;
        const bool same = text == wanted;
        // The game drops prompts when a save loads. They come back, but not over and over.
        if (same && ((handle && (!g_hook.hudPromptShown || g_hook.hudPromptShown(handle))) || g_clock < shownAt + 2)) return true;
        remove();
        text = wanted;
        shownAt = g_clock;
        handle = g_hook.hudPromptFor ? g_hook.hudPromptFor(text.c_str(), input) : 0;
        if (!handle) return same;
        if (second) call(UI_PROMPT_SET_CONTROL_ACTION, handle, second);
        log("prompt: %s", text.c_str());
        char number[16];
        snprintf(number, sizeof number, "%d", handle);
        SetEnvironmentVariableA(envName, number);
        return true;
    }

private:
    const char* envName;  // remembers it across a reload
    Hash input, second;   // its buttons
    int handle = 0;
    std::string text;     // what it says now; empty when there is none
    double shownAt = 0;
};
Prompt g_prompt(kHeldPrompt, kInputPromptCircle), g_speedPrompt(kHeldSpeedPrompt, kInputPromptL2, kInputPromptR2);
Prompt g_skipPrompt(kHeldSkipPrompt, kInputPromptTriangle), g_takeOverPrompt(kHeldTakeOverPrompt, kInputPromptR2);

void removePrompts() {
    for (Prompt* p : {&g_prompt, &g_speedPrompt, &g_skipPrompt, &g_takeOverPrompt}) p->remove();
}

// What the hold would do now, or nothing when it would do nothing or the game shows its own prompt.
const char* promptText() {
    if (g_trip.on) return "Hold: Disable Auto Drive";
    Ped ped;
    Vehicle vehicle;
    Pos wp, at;
    if (!waypoint(&wp) || driver(&ped, &vehicle) || !coords(vehicle, &at)) return "";
    const Kind kind = kindOf(vehicle);
    if (kind == kNone || flatDist(at, wp) < kArrive[kind]) return "";
    if (kind == kPlane) {
        const double height = heightOf(vehicle);
        if (height >= 0 && height < kAirborne) return "";
    }
    if (is(IS_CINEMATIC_CAM_RENDERING) && (gameAutoDrive() || is(IS_PLAYER_VEHICLE_AUTO_DRIVE_ALLOWED))) return "";
    return "Hold: Enable Auto Drive";
}

// The game's own auto-drive has Speeds 1 to 3. This follows the presses it gets, and one more above 3 is Speed 4.
struct GameDrive {
    bool on = false;
    int speed = kDefaultSpeed;
} g_game;

bool eitherDrives() { return g_trip.on || (is(IS_CINEMATIC_CAM_RENDERING) && gameAutoDrive()); }

// The prompts go away when none of their buttons was used for a while, and come back with the next press of one, or when there is something new to say.
struct PromptsRest {
    // On every frame.
    void look() {
        // L2 and R2 are the car's pedals as long as the player drives. Triangle gets him out then.
        const bool drives = eitherDrives(), pedals = g_trip.on ? g_faster.down || g_slower.down : g_pad.leftTrigger > kTriggerDown || g_pad.rightTrigger > kTriggerDown;
        if (padDown(kPadDuck) || keyDown(g_set.keyDrive) || keyDown(g_set.keySkip) || (drives && (pedals || padDown(kPadSkip) || keyDown('F')))) use();
        if (away() && !told) told = true, log("the prompts go away after %.0f s, until one of their buttons is pressed", g_set.promptsFor);
    }
    void says(const char* text) {
        Pos wp;
        const bool there = waypoint(&wp), moved = there && flatDist(wp, pin) > 5;
        if (there) pin = wp;
        const std::string now = std::string(text) + char('0' + (g_trip.on ? g_speed : 0));  // the speed can change by itself as well
        if (last != now || moved) last = now, use();
    }
    bool away() const { return g_set.promptsFor > 0 && g_clock - used > g_set.promptsFor; }

private:
    double used = 0;
    bool told = false;
    std::string last;
    Pos pin;  // where the waypoint was

    void use() {
        if (away()) g_nextPromptLook = 0;  // back at once
        used = g_clock;
    }
} g_promptsRest;

// Triangle skips the trip while an auto-drive is on, as it skips a ride. It is also the button that leaves the vehicle,
// so that is off for as long as the prompt is there, and until the button is up again.
struct SkipButton {
    bool offered = false, down = true, blocking = false;

    void look() {
        Ped ped;
        Vehicle vehicle;
        Pos wp, at;
        offered = eitherDrives() && !driver(&ped, &vehicle) && waypoint(&wp) && coords(vehicle, &at) && flatDist(at, wp) >= kSkipMin && !onMission();
        g_skipPrompt.show(offered && !g_promptsRest.away() ? "Skip Trip" : "");
    }

    bool pressed() {
        const bool now = padDown(kPadSkip) || keyDown('F');
        const bool fresh = now && !down && !g_promptsRest.away();  // a press that nobody was asked for only brings the prompts back
        down = now;
        blocking = offered || g_skip.on || (blocking && now);
        if (blocking)
            for (Hash input : kInputExit) call(DISABLE_CONTROL_ACTION, 0, input, FALSE);
        return fresh && offered && !g_skip.on;
    }
} g_skipButton;

void tickPrompt() {
    if (g_clock < g_nextPromptLook) return;
    g_nextPromptLook = g_clock + kCheckEvery;
    const bool takeOver = g_takeOver.look();
    const char* text = takeOver ? "" : promptText();
    g_promptsRest.says(text);
    if (g_promptsRest.away()) text = "";
    if (!g_prompt.show(text)) {
        log("no prompt from the game%s, so the words are shown instead", g_hook.hudPromptFor ? "" : " (this ViceHook is too old for it)");
        say("Circle / B: %s", text);
    }
    g_takeOverPrompt.show(takeOver ? "Take Over" : "");
    // The same list as the game's own, which has its place while the game's own auto-drive is on.
    const std::string speeds = g_trip.on && !g_promptsRest.away() ? g_gameList.line(g_speed) : "";
    if (!g_speedPrompt.show(speeds)) say("%s", speeds.c_str());
    g_skipButton.look();
}

// ---- Speeds 1 to 3: watching them ----------------------------------------------------------------------------------

// m from a vehicle to the next one in its lane, along the bend it is in (1/m, to the left).
double roomAhead(const Pos& at, const Vec& nose, double bend, double length) {
    double room = 1e9;
    for (const gps::Other& o : g_others) {
        const Vec to = o.at - Vec{at.x, at.y};
        const double ahead = gps::dot(to, nose), side = gps::dot(to, gps::leftOf(nose)) - bend * ahead * ahead / 2;
        if (ahead > 0 && std::fabs(side) < 1 + o.width / 2) room = std::fmin(room, ahead - (o.length + length) / 2);
    }
    return room;
}

// Watches both auto-drives at Speeds 1 to 3: how fast they go on which road, and how much gas their driver gives. What the game's own does
// is what this plugin's then does too. That is kept in the .ini; it gets better each time the game's own auto-drive is used.
struct CalmWatch {
    // `speed`: 1 to 3, or 0 when neither drives like that right now. `games`: it is the game's own.
    void look(int speed, bool games) {
        if (g_clock < next) return;
        next = g_clock + kCheckEvery;
        pace::Watch::Look l;
        l.now = g_clock;
        Trip t;
        Pos at;
        if (speed < 1 || speed > 3 || driver(&t.ped, &t.vehicle) || !coords(t.vehicle, &at)) return done(l);
        const Kind kind = kindOf(t.vehicle);
        if (kind != kCar && kind != kBoat) return done(l);
        if (g_clock - g_lookedAround > 0.2) lookAround(t, at);
        l.drive = games ? speed : speed + 10;
        l.limit = kind == kCar ? g_limit.look(t.vehicle) : 0;
        l.v = speedOf(t.vehicle);
        const double top = get<float>(GET_VEHICLE_ESTIMATED_MAX_SPEED, 0.f, t.vehicle);
        if (sane(top) && top > 5) l.top = top;
        const Vector3 turns = get<Vector3>(GET_ENTITY_ROTATION_VELOCITY, Vector3(), t.vehicle);
        l.turning = sane(turns.z) ? turns.z : 0;
        const Vec nose = facing(t.vehicle);
        l.room = roomAhead(at, nose, l.v > 3 ? l.turning / l.v : 0, sizeOf(t.vehicle).length);
        l.gas = readInput(t.vehicle, kThrottle, 0), l.brake = readInput(t.vehicle, kBrakes, 0), l.steer = readInput(t.vehicle, kSteering, 0);
        watch.look(l);

        if (watch.steady > 0) {
            pace::Table& table = (games ? g_theirs : g_mine)[kind];
            const bool news = table.add(l.limit, speed - 1, l.v, watch.steady);
            seen |= games ? 1 << kind : 4;
            if (news && notes < 400) {
                notes++;
                char road[40] = "no limit";
                if (l.limit > 0) snprintf(road, sizeof road, "a limit of %.0f", l.limit * 3.6);
                log("%s Speed %d holds %.1f km/h where there is %s", games ? "the game's" : "this plugin's", speed, table.seen(l.limit, speed - 1) * 3.6, road);
            }
        }
        if (watch.speedingUp > 0 && kind == kCar) g_manner.watch(t.ped, speed - 1, games, l.gas, watch.speedingUp);
        if ((seen & 3) && g_clock > nextSave) save();
    }

private:
    pace::Watch watch;
    double next = 0, nextSave = 0;
    int seen = 0;  // not written down yet: 1 the game's cars, 2 its boats, 4 this plugin's drives
    int notes = 0;

    void done(const pace::Watch::Look& nothing) {
        watch.look(nothing);
        if (!seen) return;
        save();
        for (int kind : {kCar, kBoat})
            for (int i = 0; i < 3; i++) {
                std::string all;
                for (const double limit : g_mine[kind].limits(i)) {
                    char one[80];
                    const double theirs = g_theirs[kind].seen(limit, i);
                    snprintf(one, sizeof one, "%s%.0f: %.1f/", all.empty() ? "" : ", ", limit * 3.6, g_mine[kind].seen(limit, i) * 3.6);
                    all += one;
                    snprintf(one, sizeof one, theirs > 0 ? "%.1f" : "?", theirs * 3.6);
                    all += one;
                }
                if (!all.empty()) log("Speed %d by the road's limit, this plugin/the game's own: %s", i + 1, all.c_str());
            }
        seen = 0;
    }

    void save() {
        nextSave = g_clock + 20;
        for (int kind : {kCar, kBoat})
            for (int i = 0; i < 3 && (seen & 1 << kind); i++) {
                char key[32];
                snprintf(key, sizeof key, "game_speed%d_%s", i + 1, kKindLog[kind]);
                const std::string text = g_theirs[kind].text(i);
                if (!text.empty()) WritePrivateProfileStringA("AutoDriveUnlocked", key, text.c_str(), g_ini);
            }
        seen &= ~3;
    }
} g_calmWatch;

// ---- Recording drives ----------------------------------------------------------------------------------------------

// Writes down how a car is driven to a waypoint, ten times a second and whoever drives, so that Speed 4 can be compared with
// the player. It only looks: nothing here changes how a car drives. source/tools/compare_drives.py reads the file.
struct Recorder {
    static constexpr double kEvery = 0.1, kWriteEvery = 2, kPause = 5, kStartAt = 2;  // seconds; m/s
    static constexpr double kCarGrip = 17;  // m/s2: the bends are written down as a car could take them, not as the driver does
    static constexpr DWORD kMostBytes = 20 * 1024 * 1024;  // then the file is set aside as .old and a new one begins

    bool wanted = true, on = false, mine = false;
    FILE* file = nullptr;
    double next = 0, nextWrite = 0, nextRoute = 0, since = 0, still = 0, metres = 0;
    int count = 0;
    Vehicle vehicle;
    Pos wp, last;
    std::vector<Vec> route;
    std::string text;

    // The file stays open for a whole drive: opening one takes long enough to be felt.
    void write() {
        nextWrite = g_clock + kWriteEvery;
        if (!file) return text.clear();
        fwrite(text.data(), 1, text.size(), file);
        fflush(file);
        text.clear();
    }

    void line(const char* format, ...) {
        char part[700];
        va_list args;
        va_start(args, format);
        vsnprintf(part, sizeof part, format, args);
        va_end(args);
        text += part;
    }

    void stop() {
        if (!on) return;
        on = false;
        line("#end,%.1f,%.0f\n", g_clock - since, metres);
        write();
        if (file) fclose(file);
        file = nullptr;
        if (metres >= 50) log("recording: drive %d done, %.0f s and %.1f km", count, g_clock - since, metres / 1000);
    }

    void begin(const Vehicle& v, const Pos& to, const Pos& at, bool byPlayer) {
        WIN32_FILE_ATTRIBUTE_DATA info;
        if (GetFileAttributesExA(g_drivesPath, GetFileExInfoStandard, &info) && (info.nFileSizeHigh || info.nFileSizeLow > kMostBytes))
            MoveFileExA(g_drivesPath, g_oldDrivesPath, MOVEFILE_REPLACE_EXISTING);
        file = fopen(g_drivesPath, "ab");
        if (!file) wanted = false, log("recording: %s can't be written, so nothing is recorded", g_drivesPath);
        on = true, mine = byPlayer, vehicle = v, wp = to, last = at;
        since = g_clock, still = metres = 0, nextRoute = 0;
        route.clear();
        count++;
        SYSTEMTIME t;
        GetLocalTime(&t);
        line("#drive,%04d-%02d-%02d %02d:%02d:%02d,%s,car %016llx,top %.0f,pin %.0f %.0f\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
             mine ? "you" : "auto", static_cast<unsigned long long>(get<uint64_t>(GET_ENTITY_MODEL, 0, v)),
             get<float>(GET_VEHICLE_ESTIMATED_MAX_SPEED, 0.f, v) * 3.6, to.x, to.y);
        line("time,who,x,y,z,kmh,heading,slip,gas,brake,steer,handbrake,nitrous,bends_allow,bend_radius,side,road_left,asked_kmh,state,cars,why,clear,roadside,limit_kmh,past_kmh,free_l,free_r,lanes_l,lanes_r,engine,runs,loose,own_way,solid,off_road,own_driver,plan_to,plan_kmh,plan_off,told_steer,told_gas,told_brake,nitrous_full,oncoming_from,hurry,road_here,road_ahead\n");
        log("recording: drive %d, %s", count, mine ? "you" : "auto-drive");
        if (mine && file) say("Recording your drive");
    }

    static const char* stateNow() {
        if (!g_trip.on) return "drive";
        return g_trip.leg ? "offroad" : g_trip.phase == Phase::Reversing ? "back" : g_trip.phase != Phase::Driving ? "other" : g_trip.rejoining ? "rejoin" : "drive";
    }

    void look() {
        if (!wanted || g_clock < next) return;
        next = std::fmax(next + kEvery, g_clock);
        Ped ped;
        Vehicle v;
        Pos at, to;
        if (g_skip.on || driver(&ped, &v) || kindOf(v) != kCar || !coords(v, &at)) return stop();
        const bool game = g_game.on, byPlayer = !g_trip.on && !game;
        if (g_trip.on)
            to = g_trip.wp;
        else if (!waypoint(&to))
            return stop();
        const double speed = speedOf(v);
        if (on && (v != vehicle || flatDist(to, wp) > kRetarget || byPlayer != mine)) stop();
        if (!on) {
            if (speed < kStartAt) return;
            begin(v, to, at, byPlayer);
        }
        metres += flatDist(at, last);
        last = at;
        // Waiting at the wheel isn't driving: one look a second is enough.
        still = speed < 0.5 ? still + kEvery : 0;
        if (still > kPause) next = g_clock + 1;

        if (g_clock >= nextRoute) {
            int used = 0;
            double end = 0;
            nextRoute = g_clock + kRouteEvery;
            route = findRoute(to, at, &used, &end);
        }
        const Vector3 f = get<Vector3>(GET_ENTITY_FORWARD_VECTOR, Vector3(), v), m = get<Vector3>(GET_ENTITY_VELOCITY, Vector3(), v, 0);
        const Vec me = {at.x, at.y}, forward = {f.x, f.y};
        const double heading = std::atan2(f.y, f.x), slip = speed > 2 ? std::remainder(heading - std::atan2(m.y, m.x), 2 * kPi) : 0;
        gps::Path path;
        const bool known = gps::along(route, me, &path, forward);
        if (!known) path = gps::straight(me, forward);
        double radius = 0, way = 0;
        const bool bend = known && gps::bendAt(path, speed * 0.3, &radius, &way);
        if (g_clock - g_lookedAround > kEvery / 2) {
            Trip t;
            t.ped = ped, t.vehicle = v;
            lookAround(t, at);
        }
        std::vector<gps::Seen> seen = gps::see(path, g_others);
        std::sort(seen.begin(), seen.end(), [](const gps::Seen& a, const gps::Seen& b) { return std::fabs(a.gap) < std::fabs(b.gap); });

        const double throttle = readInput(v, kThrottle, (g_pad.rightTrigger - g_pad.leftTrigger) / 255.0);  // the brake trigger pulls it below 0
        line("%.2f,%s%d,%.1f,%.1f,%.1f,%.1f,%.3f,%.3f,%.2f,%.2f,%.2f,%d,%d,", g_clock - since, byPlayer ? "you" : game ? "game" : "speed",
             byPlayer ? 0 : game ? g_game.speed : g_speed, at.x, at.y, at.z, speed * 3.6, heading, slip, throttle, readInput(v, kBrakes, g_pad.leftTrigger / 255.0),
             readInput(v, kSteering, g_pad.thumbLX / -32768.0), readInput(v, kHandbrakes, 0) > 0.5, is(IS_NITROUS_ACTIVE, v));
        line("%.0f,%.0f,%.1f,%.0f,%.0f,%s,", known ? std::fmin(gps::forBends(path, kCarGrip) * 3.6, 999) : -1, bend ? radius * way : 0, path.side,
             known ? gps::remaining(route, me, forward) : -1, g_trip.on ? std::fmin(g_trip.told * 3.6, 999) : -1, stateNow());
        int cars = 0;
        for (const gps::Seen& o : seen)
            if (o.gap > -15 && o.gap < 300 && std::fabs(o.side - path.side) < 12 && cars++ < 10)
                line("%s%.0f/%.1f/%.0f", cars > 1 ? ";" : "", o.gap, o.side - path.side, o.speed * 3.6);
        const bool raced = g_trip.on && races(g_trip);
        line(",%s,%d,%d,%.0f,", g_own.on ? g_own.plan.why : raced ? g_racer.why : "", raced && g_racer.clear, g_trip.on && (g_trip.style & kRoadside) != 0, g_limit.look(v) * 3.6);
        // How much faster than whoever is in front he can pass him, with a minus on the right; and the room on both sides, and how much of that is road.
        const traffic::Room room = raced ? g_racer.room : traffic::Room();
        const traffic::Opening past = raced ? g_racer.ahead.way : traffic::Opening();
        line("%s%.0f,%.1f,%.1f,%.1f,%.1f,%.2f,%d,%d,%d,%.0f,%d\n", past.closing > 0 && !past.left ? "-" : "", past.closing * 3.6, room.free[0], room.free[1], room.road[0], room.road[1],
             get<float>(GET_VEHICLE_ENGINE_HEALTH, 0.f, v), get<bool>(GET_IS_VEHICLE_ENGINE_RUNNING, true, v), g_tires.loose, g_trip.guided,
             raced ? g_racer.solid : -1, raced && g_racer.offRoad);
        text.pop_back();
        line(",%d,%.1f,%.0f,%.1f,%.2f,%.2f,%.2f", g_own.state(), g_own.on ? g_own.plan.to : 0, g_own.on ? g_own.hands.wantsSpeed * 3.6 : 0, g_own.on ? g_own.hands.off : 0, g_own.told.steer,
             g_own.told.gas, g_own.told.brake);
        line(",%.2f,%.1f,%.1f,%s,%s\n", g_controls.nitrous(v), g_own.on && g_own.comesFrom() < 99 ? g_own.comesFrom() : 99., g_own.hurries(), g_own.on ? g_own.across(1).c_str() : "", g_own.on ? g_own.across(int(speed * 2.5 / pilot::kSlice) + 1).c_str() : "");
        if (g_clock >= nextWrite) write();
    }
} g_recorder;

// ---- The script ----------------------------------------------------------------------------------------------------

// While the game's own list still ends at 3, the one with the 4 is shown as well.
void showFour() {
    if (!g_gameList.has(g_game.speed)) say("%s", g_gameList.line(g_game.speed).c_str());
}

void watchGameDrive() {
    const bool cinematic = is(IS_CINEMATIC_CAM_RENDERING), on = cinematic && gameAutoDrive();
    // The game lets go of the wheel when its cinematic camera is left. This plugin then drives on at the same speed; holding duck, as
    // for stopping it, is no such case.
    static double wentOff = -9, ducked = -9;
    static int speed = kDefaultSpeed;
    if (padDown(kPadDuck)) ducked = g_clock;
    if (g_game.on) wentOff = g_clock, speed = g_game.speed;
    if (!on && !cinematic && g_clock - wentOff < 0.6 && g_clock - ducked > 1.5) {
        wentOff = -9;
        Ped ped;
        Vehicle vehicle;
        if (is(IS_WAYPOINT_ACTIVE) && !driver(&ped, &vehicle)) {
            g_game = GameDrive();
            log("the cinematic camera was left: driving on at Speed %d", speed);
            startTrip(speed);
            g_faster = g_slower = Pedal();
            return;
        }
    }
    if (on != g_game.on) {
        g_game.on = on;
        g_game.speed = kDefaultSpeed;
        g_faster = g_slower = Pedal();
        if (on) showFour();
    }
    g_calmWatch.look(on ? g_game.speed : 0, true);
    if (!on) return;
    g_gameList.look(g_game.speed);
    const int step = speedStep();
    if (step > 0 && g_game.speed == kFastest - 1) {
        startTrip(kFastest);
        g_game = GameDrive();
        wentOff = -9;  // this one has taken over already
    } else if (step && g_game.speed + step >= 1) {
        g_game.speed += step;
        showFour();
    }
}

// What the log needs to tell a control that isn't read from one that isn't pressed, each noted once.
void reportOnce() {
    static bool hello, pad, own, duck, wp;
    if (!hello && exists(get<Entity>(PLAYER_PED_ID, Entity()))) {
        hello = true;
        say("Auto Drive Unlocked 2.0.0 is on");
    }
    if (!pad && g_layerPad) pad = true, log("controller read through ViceHook (kind %d)", g_hook.getPadKind ? g_hook.getPadKind() : 0);
    if (!own && g_ownPad) own = true, log("%s read from Windows", g_psPad.dualSense() ? "DualSense" : "DualShock 4");
    static double duckSince;
    if (!padDown(kPadDuck)) duckSince = g_clock;
    if (!duck && g_clock - duckSince > 0.2) {  // the game has had time to see it too
        duck = true;
        log("Circle / B is down; the game calls it:");
        for (const Named& c : kCircle)
            if (controlDown(c.input)) log("  %s", c.name);
    }
    if (!wp && is(IS_WAYPOINT_ACTIVE)) wp = true, log("waypoint seen");
}

void tick(double dt) {
    g_clock += dt;
    g_tires.look(g_trip, !g_skip.on && !g_own.on);
    if (!g_skip.on) g_own.watch(dt);
    readPad();  // during a skip too, so nothing old is waiting afterwards
    const bool skip = g_skipButton.pressed();
    g_promptsRest.look();
    if (g_skip.on) {
        bool byDuck;
        if (heldAction(&byDuck) != g_hold.action) g_hold = Hold();  // what is pressed during the skip counts from its end on
        removePrompts();
        return tickSkip();
    }
    reportOnce();
    g_gameList.keep();

    const Action action = completedHold();
    if (skip || action == Action::SkipTrip) {
        g_skipButton.offered = false;
        return startSkip();
    }
    if (action == Action::Drive) {
        if (g_trip.on) {
            stopTrip("Auto Drive off");
        } else {
            startTrip(kDefaultSpeed);
            g_faster = g_slower = Pedal();
        }
    }
    tickPrompt();

    if (!g_trip.on) {
        // Hand the control back to the game once the button is up.
        if (g_gameBlocked && g_hold.action == Action::None) blockGameAutoDrive(false);
        if (!g_gameBlocked) watchGameDrive();
        return;
    }
    if (const int step = speedStep()) changeSpeed(step);
    // Steering held from before the start doesn't count until it is let go once. The cinematic camera is for watching:
    // there only the hold stops the drive, as in the game.
    if (!steering(g_trip.kind))
        g_trip.handsOff = true;
    else if (g_trip.handsOff && !is(IS_CINEMATIC_CAM_RENDERING))
        return stopTrip("You're driving");
    if (g_clock >= g_trip.nextCheck) {
        const bool often = g_trip.phase == Phase::Stopping || g_trip.phase == Phase::Reversing || (fastest() && g_trip.kind == kCar && !g_trip.leg);
        const double step = often ? kFastestEvery : kCheckEvery;
        g_trip.nextCheck = g_clock + step;
        checkTrip(g_trip, step);
    }
    const bool stops = g_trip.phase == Phase::Stopping;
    if (g_trip.on && races(g_trip) && (stops || g_trip.phase == Phase::Driving)) g_own.drive(g_trip, dt, is(IS_NITROUS_ACTIVE, g_trip.vehicle), stops);
    else g_own.letGo("the game's driver has something else to do");
    if (const char* why = g_trip.on && races(g_trip) ? g_own.quits : nullptr) g_own.quits = nullptr, say("%s", why), changeSpeed(-1);
    if (g_trip.on && races(g_trip)) g_nitrous.press(g_trip.vehicle, !stops && (g_own.takes() ? g_own.boosts() : g_racer.boosts && !g_own.tests()));
    const bool calm = g_trip.on && !fastest() && g_trip.phase == Phase::Driving && !g_trip.leg && !g_trip.rejoining && !g_trip.lastStretch;
    g_calmWatch.look(calm ? g_speed : 0, false);
}

void findFiles() {
    GetModuleFileNameA(g_module, g_ini, sizeof g_ini);
    char* name = strrchr(g_ini, '\\');
    name = name ? name + 1 : g_ini;
    *name = 0;
    snprintf(g_logPath, sizeof g_logPath, "%s%s", g_ini, "AutoDriveUnlocked.log");
    snprintf(g_drivesPath, sizeof g_drivesPath, "%s%s", g_ini, "AutoDriveDrives.csv");
    snprintf(g_oldDrivesPath, sizeof g_oldDrivesPath, "%s%s", g_ini, "AutoDriveDrives.old.csv");
    strncat(g_ini, "AutoDriveUnlocked.ini", sizeof g_ini - strlen(g_ini) - 1);
}

// What was seen of the game's own Speeds 1 to 3 up to now.
void readSeen() {
    char key[40];
    for (int i = 0; i < 3; i++) {
        for (int kind : {kCar, kBoat}) {
            g_theirs[kind].without[i] = g_set.kmh[kind][i] / 3.6;
            char text[1500];
            snprintf(key, sizeof key, "game_speed%d_%s", i + 1, kKindLog[kind]);
            GetPrivateProfileStringA("AutoDriveUnlocked", key, "", text, sizeof text, g_ini);
            g_theirs[kind].read(i, text);
        }
        snprintf(key, sizeof key, "game_gas%d", i + 1);
        g_manner.game[i] = iniNumber(key, 0, 0.05, 1);
        // Up to 3.0 it kept one speed or one share of the limit for all roads: a better guess than none.
        pace::Table& cars = g_theirs[kCar];
        snprintf(key, sizeof key, "measured_speed%d_pace_car", i + 1);
        cars.guess[i] = iniNumber(key, cars.guess[i], 0.5, 1.3);
        snprintf(key, sizeof key, "measured_speed%d_kmh_car", i + 1);
        if (!g_set.set[kCar][i]) cars.without[i] = iniNumber(key, cars.without[i] * 3.6, 10, 300) / 3.6;
    }
    g_manner.usual = iniNumber("usual_gas", 0, 0.05, 1);
}

void readSettings() {
    g_set.keyDrive = iniKey("key_drive", g_set.keyDrive);
    g_set.keySkip = iniKey("key_skip", g_set.keySkip);
    static const char* const speeds[4] = {"speed1", "speed2", "speed3", "speed4"};
    for (int kind = 0; kind < 4; kind++)
        for (int i = 0; i < 4; i++) {
            char key[40];
            snprintf(key, sizeof key, "%s_kmh_%s", speeds[i], kKindLog[kind]);
            g_set.set[kind][i] = iniNumber(key, 0, 10, 1000) > 0;
            g_set.kmh[kind][i] = iniNumber(key, g_set.kmh[kind][i], 10, 1000);
        }
    readSeen();
    g_set.racer = iniNumber("racer_setup", 1, 0, 1) > 0;
    g_set.ownWay = iniNumber("own_way", 1, 0, 1) > 0;
    g_set.ownDriver = iniNumber("own_driver", 1, 0, 1) > 0;
    g_set.learn = iniNumber("learn_cars", 1, 0, 1) > 0;
    g_controls.way = int(iniNumber("hands", 0, 0, Controls::kWays - 1)), g_controls.flip = iniNumber("hands_flipped", 0, 0, 1) > 0 ? -1 : 1;
    g_ownWay.works = iniNumber("own_way_works", 0, 0, 1) > 0;
    g_set.drift = iniNumber("drift_degrees", g_set.drift, 0, 30);
    g_set.extendList = iniNumber("extend_list", 1, 0, 1) > 0;
    g_set.promptsFor = iniNumber("prompts_stay_s", g_set.promptsFor, 0, 3600);
    g_recorder.wanted = iniNumber("record_drives", 1, 0, 1) > 0;
    const double stored = iniNumber("measured_hold_s", 0, kHoldMin, kHoldMax);
    g_measured = stored > 0;
    if (g_measured) g_holdSeconds = stored;
}

// One copy at a time, also when the file was put in two folders.
bool onlyCopy() {
    char name[64];
    snprintf(name, sizeof name, "AutoDriveUnlocked-%lu", GetCurrentProcessId());
    g_instance = CreateMutexA(nullptr, FALSE, name);
    if (g_instance && GetLastError() != ERROR_ALREADY_EXISTS) return true;
    if (g_instance) CloseHandle(g_instance);
    g_instance = nullptr;
    return false;
}

volatile bool g_running = false;

// Tells the log now and then how much of each frame the plugin takes at Speed 4.
void noteCost(double spent, double frame) {
    static double sum = 0, most = 0, time = 0;
    static int frames = 0;
    if (!g_trip.on || !fastest()) return;
    sum += spent, most = std::fmax(most, spent), time += frame, frames++;
    if (time < 20) return;
    log("Speed 4: %.0f frames a second; the plugin takes %.1f ms of each, %.1f at most", frames / time, sum / frames * 1000, most * 1000);
    sum = most = time = 0, frames = 0;
}

void scriptMain() {
    g_running = true;
    for (int tries = 0; !onlyCopy(); tries++) {
        g_hook.scriptWait(1000);
        if (tries == 10) say("Auto Drive Unlocked: an older copy is running too. Delete it and restart the game");
    }
    readSettings();
    log("AutoDriveUnlocked 2.0.0 ready: hold duck for %.2f s%s", g_holdSeconds, g_measured ? "" : " (not measured yet)");
    char path[MAX_PATH] = "?";
    GetModuleFileNameA(g_hook.module, path, sizeof path);
    log("running on %s (prompts: %s, subtitles: %s)", path, g_hook.hudPromptFor ? "yes" : "no", g_hook.hudSubtitle ? "yes" : "no");
    for (int i = 0; i < 3; i++) {
        const std::string seen = g_theirs[kCar].text(i);
        log("the game's own Speed %d in a car, limit:km/h/s seen: %s", i + 1, seen.empty() ? "not seen yet" : seen.c_str());
    }
    if (g_set.extendList && g_hook.textLabelGet && g_hook.textLabelSet) g_gameList.read();
    if (releaseLeftovers() & kHeldManner) g_manner.changedBefore(get<Entity>(PLAYER_PED_ID, Entity()));
    LARGE_INTEGER rate, last, now, done;
    QueryPerformanceFrequency(&rate);
    QueryPerformanceCounter(&last);
    for (;;) {
        g_hook.scriptWait(0);
        QueryPerformanceCounter(&now);
        // A pause or a loading screen is not time spent driving.
        const double frame = double(now.QuadPart - last.QuadPart) / double(rate.QuadPart);
        tick(std::fmin(frame, 0.25));
        g_recorder.look();
        QueryPerformanceCounter(&done);
        noteCost(double(done.QuadPart - now.QuadPart) / double(rate.QuadPart), frame);
        last = now;
    }
}

void start() {
    g_hook.scriptRegister(g_module, scriptMain);
    g_hook.keyboardHandlerRegister(onKey);
}

// For a layer that loads this file before ViceHook, or without it.
DWORD WINAPI waitForHook(void*) {
    constexpr int kStep = 250;
    for (int waited = 0; waited < 60000; waited += kStep) {
        if (findHook()) {
            log("ViceHook.dll appeared after %d s", waited / 1000);
            // VISE's stand-in takes scripts only once VISE has set it up, shortly after it loads.
            for (int attempt = 1; attempt <= 6 && !g_running; attempt++) {
                Sleep(3000);
                start();
                for (int i = 0; i < 80 && !g_running; i++) Sleep(kStep);
                if (g_running) return 0;
                log("ViceHook hasn't run the script yet (try %d)", attempt);
                g_hook.keyboardHandlerUnregister(onKey);
                g_hook.scriptUnregister(g_module);
            }
            return 0;
        }
        Sleep(kStep);
    }
    const char* const problem = g_hook.module ? "The ViceHook.dll in the game is too old for Auto Drive Unlocked."
                                              : "Auto Drive Unlocked was loaded, but ViceHook.dll is missing, so it can't run.";
    log("FAILED %s", problem);
    char text[600];
    snprintf(text, sizeof text,
             "%s\n\nPut AutoDriveUnlocked.asi in Larp More Better's bin\\plugins folder. ViceHook.dll comes with VISE and belongs in the bin folder, beside "
             "vise_core.dll.\n\nThen restart the game.",
             problem);
    MessageBoxA(nullptr, text, "Auto Drive Unlocked", MB_OK | MB_ICONWARNING | MB_SETFOREGROUND | MB_TOPMOST);
    return 0;
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID exiting) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = module;
        DisableThreadLibraryCalls(module);
        findFiles();
        if (FILE* f = fopen(g_logPath, "w")) fclose(f);  // one session per log
        log("AutoDriveUnlocked.asi loaded");
        if (findHook()) {
            start();
        } else {
            // The thread needs this file to stay loaded.
            HMODULE pinned;
            GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, reinterpret_cast<LPCWSTR>(&waitForHook),
                               &pinned);
            if (const HANDLE thread = CreateThread(nullptr, 0, waitForHook, nullptr, 0, nullptr)) CloseHandle(thread);
        }
    } else if (reason == DLL_PROCESS_DETACH) {
        if (g_hook.keyboardHandlerUnregister) g_hook.keyboardHandlerUnregister(onKey);
        if (g_hook.scriptUnregister) g_hook.scriptUnregister(module);
        if (!exiting) g_recorder.stop();
        if (g_instance) CloseHandle(g_instance);
    }
    return TRUE;
}
