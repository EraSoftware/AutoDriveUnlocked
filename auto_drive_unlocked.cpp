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
#include "drift.h"
#include "gps_line.h"
#include "main.h"
#include "pace.h"
#include "ps_pad.h"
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
    double drift = 20;         // degrees that the tail comes out in Speed 4's drifts; 0 for none
    bool extendList = true;    // the 4 is added to the game's own list of speeds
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
constexpr double kBendGrip = 15;            // m/s2 across: a little more than he takes a bend with by himself. The cars hold 20 to 30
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
constexpr double kBesideMost = 35;          // m/s: any faster, and he stays off the roadside
constexpr double kWaits = 10;               // m/s: when he is slower than that, he may stand behind somebody and wait
constexpr double kBesideRoad = 4.5, kBesideFor = 38;  // m to the side and ahead that are looked at before he may use it
constexpr double kBumper = 0.6, kHalfCar = 1.2;  // m: what is lower than that is no obstacle; and half a car's width, with some room
constexpr double kBoostFrom = 11, kBoostGains = 15;  // m/s: from which speed on nitrous is worth it, and how much faster the car may still go
constexpr double kLights = 1.2, kRefills = 6;  // s: nitrous that hasn't lit by then is used up, and is tried again after that
constexpr double kStands = 0.1;             // m/s: to stand still he is asked for that, as 0 may mean something else to the game
constexpr double kGetsAway = 5;             // m/s: he is asked for that much at least when he got stuck
constexpr double kDeadFor = 0.7, kDeadLoses = 0.5, kDeadWait = 3;  // s and m/s2: the engine is dead when full gas makes the car slower; s to the next try
constexpr double kHit = 40, kHitLoss = 3;   // m/s2 and m/s: only a crash slows a car this fast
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
enum Held { kHeldTask = 1, kHeldBlock = 2, kHeldSkip = 4, kHeldRacer = 8, kHeldManner = 16, kHeldTires = 32 };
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
};

// How big a vehicle is, by its model.
Size sizeOf(uint64_t model) {
    static std::vector<std::pair<uint64_t, Size>> known;
    for (const auto& k : known)
        if (k.first == model) return k.second;
    Size size;
    if (model && call(GET_MODEL_DIMENSIONS, model, g_out1.cell(), g_out2.cell())) {
        const double x = g_out2.v[0] - g_out1.v[0], y = g_out2.v[1] - g_out1.v[1], z = g_out2.v[2] - g_out1.v[2];
        if (sane(x) && sane(y) && sane(z) && x > 0.3 && y > 0.8 && z > 0.4 && x < 8 && y < 30 && z < 10) size = {std::fmax(x, y), std::fmin(x, y), z};
    }
    if (known.size() < 1024) known.push_back({model, size});
    return size;
}

Size sizeOf(const Vehicle& vehicle) { return sizeOf(get<uint64_t>(GET_ENTITY_MODEL, 0, vehicle)); }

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

// Whether something stands between two points: a pole, a wall, a tree, a vehicle or a person. The ground itself, which faces up, doesn't count.
bool inBetween(const Vehicle& mine, const Pos& from, const Pos& to) {
    if (!there(START_SHAPE_TEST_LOS_PROBE) || !there(GET_SHAPE_TEST_RESULT)) return false;
    const int test = invoke<int>(START_SHAPE_TEST_LOS_PROBE.id, vec(from.x, from.y, from.z), vec(to.x, to.y, to.z), -1, mine, 7);
    if (test <= 0) return false;
    alignas(16) uint64_t hit[2] = {}, what[2] = {};
    alignas(16) float end[4] = {}, normal[4] = {};
    const int status = invoke<int>(GET_SHAPE_TEST_RESULT.id, test, reinterpret_cast<uint64_t>(hit), reinterpret_cast<uint64_t>(end),
                                   reinterpret_cast<uint64_t>(normal), reinterpret_cast<uint64_t>(what), FALSE);
    return status == 2 && (hit[0] & 0xFF) && std::fabs(normal[2]) < 0.7;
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

Front inFront(const Trip& t, const Pos& at) {
    if (g_clock - g_lookedAround > 0.3) lookAround(t, at);
    const Vec way = facing(t.vehicle);
    for (const Nearby& n : g_nearby) {
        if (n.vehicle == t.vehicle || std::fabs(n.at.z - at.z) > 3) continue;
        const Vec to = {n.at.x - at.x, n.at.y - at.y};
        const double ahead = gps::dot(to, way);
        if (ahead < 1 || ahead > 14 || std::fabs(gps::dot(to, gps::leftOf(way))) > 2.2 || speedOf(n.vehicle) > 3) continue;
        return exists(get<Entity>(GET_PED_IN_VEHICLE_SEAT, Entity(), n.vehicle, -1)) ? Front::Somebody : Front::Parked;
    }
    return Front::Nobody;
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
        return inBetween(vehicle, lane, {lane.x + (bumper->x - lane.x) * edge, lane.y + (bumper->y - lane.y) * edge, bumper->z}) ? Beside::Solid : is;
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

// How far the car could move over to each side about a second from now, up to two lanes, and how much of that is road.
traffic::Room roomBeside(const Lane& lane, double speed) {
    const double ahead = std::clamp(speed, 15., 60.);
    const auto isRoad = [&](const Pos& bumper) { return is(IS_POINT_ON_ROAD, vec(bumper.x, bumper.y, bumper.z - kBumper), lane.vehicle); };
    Pos own, there;
    // Where the game doesn't know its own ground there, or that this is a road, neither says anything about what is beside it.
    const bool known = lane.ground(ahead, 0, &own) == Beside::Room, road = known && isRoad(own);
    traffic::Room room;
    for (const int side : {0, 1})
        for (const double over : {traffic::kLane, 2 * traffic::kLane}) {
            if (known && lane.beside(ahead, side ? -over : over, &there) != Beside::Room) break;
            if (room.road[side] == room.free[side] && (!road || isRoad(there))) room.road[side] = over;
            room.free[side] = over;
        }
    return room;
}

// Whether the car can run wide in a bend, by a lane to the left (`over` above 0) or to the right, for the next second and a half.
bool roomToRunWide(const Lane& lane, double over) {
    Pos last, here;
    for (double ahead = 5; ahead < 25; ahead += 7, last = here)
        if (lane.beside(ahead, over, &here) != Beside::Room || (ahead > 5 && inBetween(lane.vehicle, last, here))) return false;
    return true;
}

// ---- Speed 4 in a car ----

// What the driver is asked for at Speed 4. The wheel, the pedals, the way through a bend and the way past others are all his. This only says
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
    traffic::Room room;
    traffic::Ahead ahead;

    void look(const Trip& t, const Pos& at, double speed) {
        const double dt = g_clock - looked;
        if (dt <= 0) return;
        if (dt > 1) stretchOver(), bends = traffic::Lately(kBendsFor), sides = traffic::Widest(), ahead = traffic::Ahead(), roadside = false;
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
        room = sides.add(g_clock, roomBeside({t.vehicle, at, path}, speed));
        const bool wasHeld = ahead.heldUp;
        ahead.look(g_clock, seen, mine, room, alone, roadside);
        atMost(ahead.most, "car");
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
        if (ahead.oncoming || t.stuck.trying()) style |= kIntoOncoming;
        const double gives = std::fmax(0, readInput(t.vehicle, kThrottle, 0)), steers = std::fabs(readInput(t.vehicle, kSteering, 0));
        boosts = clear && speed > kBoostFrom && asks > speed + kBoostGains && gives > 0.9 && steers < 0.15;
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
    static constexpr double kBendsFor = 1;  // s
    traffic::Lately bends{kBendsFor};
    traffic::Widest sides;
    double looked = -9, dt_ = 0, nextBeside = 0, lastSpeed = 0;
    bool roadside = false;
    int notes = 0;
    double time = 0, metres = 0, fastestSeen = 0, byBends = 0, byCars = 0;  // s, m, m/s, s, s
    double due = 0, gas = 0, full = 0;  // s with a clear road and more speed to gain, of that the share of full gas, and s of full gas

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

// Lights the nitrous of a car that has it, by the car's own control for it. Called on every frame.
struct Nitrous {
    void press(const Vehicle& v, bool wanted) {
        if (!wanted || g_clock < next || !is(HAS_NITROUS, v)) return void(since = g_clock);
        call(SET_VEHICLE_CONTROL_INPUT_INT, v, kBoost, 2, 0);
        if (is(IS_NITROUS_ACTIVE, v)) {
            since = g_clock;
            if (!told) told = true, log("nitrous lit at %.0f km/h", speedOf(v) * 3.6);
        } else if (g_clock - since > kLights) {
            next = g_clock + kRefills;
        }
    }

private:
    double since = 0, next = 0;
    bool told = false;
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
    if (races(t)) return g_racer.asks;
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

bool gameAutoDrive() { return is(IS_PLAYER_IN_VEHICLE_USING_AUTO_DRIVE); }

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
    hold(kHeldTask, true);
    blockGameAutoDrive(true);
    if (!giveTask(g_trip)) return stopTrip("Auto-drive couldn't start (see AutoDriveUnlocked.log)");
    g_nextPromptLook = 0;  // the list of speeds shows it
}

// `step` 1 is R2, -1 is L2. R2 goes round: 1, 2, 3, 4, 1.
void changeSpeed(int step) {
    const int speed = step > 0 ? g_speed % kFastest + 1 : g_speed > 1 ? g_speed - 1 : 1;
    if (speed == g_speed) return;
    const bool sameDriver = g_trip.kind == kCar && !fastest() && speed < kFastest && !g_trip.leg && !g_trip.rejoining;
    if (fastest()) g_racer.stretchOver();
    g_speed = speed;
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
    if (!call(TASK_VEHICLE_TEMP_ACTION, t.ped, t.vehicle, kBrakeToStop, int(kStopWithin * 1000))) return stopTrip(t.ending);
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

// Whether it gets anywhere, and if not, what its driver tries next. True when he was given something else to do, or has had his time.
bool stuckNow(Trip& t, const Pos& at, double speed, double left, double dt) {
    const bool car = t.kind == kCar, calm = !fastest();
    const bool helpless = (speed < 3 && (is(IS_ENTITY_UPSIDEDOWN, t.vehicle) || (t.kind != kBoat && is(IS_ENTITY_IN_WATER, t.vehicle)))) ||
                          (there(IS_VEHICLE_DRIVEABLE) && !is(IS_VEHICLE_DRIVEABLE, t.vehicle, FALSE, FALSE));
    t.helpless = helpless ? t.helpless + dt : 0;
    if (t.helpless > kHelpless) return giveUp(at, "it lies on its roof, in the water or is broken down"), true;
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
        if (speed >= 0.7 && g_clock < t.phaseUntil) return;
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

    if (t.kind == kCar || t.kind == kBoat) {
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
                         std::any_of(std::begin(inputs), std::end(inputs), controlDown);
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

// Triangle skips the trip while an auto-drive is on, as it skips a ride. It is also the button that leaves the vehicle,
// so that is off for as long as the prompt is there, and until the button is up again.
struct SkipButton {
    bool offered = false, down = true, blocking = false;

    void look() {
        Ped ped;
        Vehicle vehicle;
        Pos wp, at;
        offered = eitherDrives() && !driver(&ped, &vehicle) && waypoint(&wp) && coords(vehicle, &at) && flatDist(at, wp) >= kSkipMin && !onMission();
        g_skipPrompt.show(offered ? "Skip Trip" : "");
    }

    bool pressed() {
        const bool now = padDown(kPadSkip) || keyDown('F');
        const bool fresh = now && !down;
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
    if (!g_prompt.show(text)) {
        log("no prompt from the game%s, so the words are shown instead", g_hook.hudPromptFor ? "" : " (this ViceHook is too old for it)");
        say("Circle / B: %s", text);
    }
    g_takeOverPrompt.show(takeOver ? "Take Over" : "");
    // The same list as the game's own, which has its place while the game's own auto-drive is on.
    const std::string speeds = g_trip.on ? g_gameList.line(g_speed) : "";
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
        line("time,who,x,y,z,kmh,heading,slip,gas,brake,steer,handbrake,nitrous,bends_allow,bend_radius,side,road_left,asked_kmh,state,cars,why,clear,roadside,limit_kmh,past_kmh,free_l,free_r,lanes_l,lanes_r,engine,runs,loose,own_way\n");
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
        line(",%s,%d,%d,%.0f,", raced ? g_racer.why : "", raced && g_racer.clear, g_trip.on && (g_trip.style & kRoadside) != 0, g_limit.look(v) * 3.6);
        // How much faster than whoever is in front he can pass him, with a minus on the right; and the room on both sides, and how much of that is road.
        const traffic::Room room = raced ? g_racer.room : traffic::Room();
        const traffic::Opening past = raced ? g_racer.ahead.way : traffic::Opening();
        line("%s%.0f,%.1f,%.1f,%.1f,%.1f,%.2f,%d,%d,%d\n", past.closing > 0 && !past.left ? "-" : "", past.closing * 3.6, room.free[0], room.free[1], room.road[0], room.road[1],
             get<float>(GET_VEHICLE_ENGINE_HEALTH, 0.f, v), get<bool>(GET_IS_VEHICLE_ENGINE_RUNNING, true, v), g_tires.loose, g_trip.guided);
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
        say("Auto Drive Unlocked 1.0.0 is on");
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
    g_tires.look(g_trip, !g_skip.on);
    readPad();  // during a skip too, so nothing old is waiting afterwards
    const bool skip = g_skipButton.pressed();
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
    if (g_trip.on && races(g_trip)) g_nitrous.press(g_trip.vehicle, g_trip.phase == Phase::Driving && g_racer.boosts);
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
    g_ownWay.works = iniNumber("own_way_works", 0, 0, 1) > 0;
    g_set.drift = iniNumber("drift_degrees", g_set.drift, 0, 30);
    g_set.extendList = iniNumber("extend_list", 1, 0, 1) > 0;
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
    log("AutoDriveUnlocked 1.0.0 ready: hold duck for %.2f s%s", g_holdSeconds, g_measured ? "" : " (not measured yet)");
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
