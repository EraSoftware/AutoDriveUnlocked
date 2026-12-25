// Runs the finished .asi on VISE's own ViceHook.dll (the bridge in its release), with the simulated game behind it.
// usage: vise_bridge.exe   beside ViceHook.dll (VISE's), Sim.dll (fake_vicehook.cpp) and AutoDriveUnlocked.asi
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include "asi.h"
#include "sim.h"
#include "vise.h"
#include "vise/compat/vicehook_bridge.h"
#include "vise/game_ui.hpp"
static World* W;
static void (*simInit)(uint64_t); static void (*simPush)(uint64_t); static uint64_t* (*simCall)(); static void (*simSetup)();
static int (*simPrompt)(const char*, uint32_t); static BOOL (*simShown)(int); static void (*simDelete)(int);
static const char* (*simLabel)(uint32_t); static BOOL (*simSetLabel)(uint32_t, const char*);
static vise_tick_fn g_tick; static void* g_tickUser;
static vise_script_fn g_script; static void* g_scriptUser; static void* g_main; static void* g_fiber; static int g_natives, g_subtitles;
static void VISE_CALL hostLog(void*, vise_log_level_t, vise_str_view_t m) { if (m.len) printf("  vise: %.*s\n", int(m.len), m.data); }
static vise_status_t VISE_CALL regTick(void*, vise_tick_fn f, void* u, vise_handle_t* h) { g_tick = f, g_tickUser = u; memset(h, 1, sizeof *h); return VISE_OK; }
static vise_status_t VISE_CALL regScript(void*, vise_script_fn f, void* u, vise_handle_t* h) { g_script = f, g_scriptUser = u; memset(h, 1, sizeof *h);
    g_fiber = CreateFiber(0x10000, [](void*) { g_script(g_scriptUser); for (;;) SwitchToFiber(g_main); }, nullptr); return VISE_OK; }
static vise_status_t VISE_CALL waitScript(void*, double) { SwitchToFiber(g_main); return VISE_OK; }
static vise_status_t VISE_CALL native(void*, uint64_t id, vise_native_ctx_v1* c) {
    if (id == 0x5649534553554231ull) { g_subtitles++; c->returns[0] = 1, c->return_count = 1; return VISE_OK; }  // "VISESUB1": VISE's own subtitle, not the game's
    if (id == 0x5649534554584C47ull || id == 0x5649534554584C31ull) {  // "VISETXLG" and "VISETXL1": VISE's own ways to the words behind a label
        const uint32_t label = uint32_t(c->args[0]);
        if (id == 0x5649534554584C31ull) c->returns[0] = uint64_t(simSetLabel(label, reinterpret_cast<const char*>(c->args[1])));
        else c->returns[0] = uint64_t(snprintf(reinterpret_cast<char*>(c->args[1]), size_t(c->args[2]), "%s", simLabel(label)));
        c->return_count = 1; return VISE_OK; }
    g_natives++; simInit(id); for (uint32_t i = 0; i < c->arg_count; i++) simPush(c->args[i]);
    const uint64_t* r = simCall(); memcpy(c->returns, r, sizeof c->returns); c->return_count = VISE_NATIVE_MAX_RETURNS; return VISE_OK; }
static int VISE_CALL ui(void*, void* out, uint32_t size) {
    if (size < sizeof(vise_gameui_api_v1)) return 0;
    vise_gameui_api_v1 a{}; a.size = sizeof a, a.available = 1, a.version = VISE_GAMEUI_API_VERSION;
    a.prompt_show_for = [](void*, const char* t, uint32_t action, uint32_t* id) -> vise_status_t { *id = uint32_t(simPrompt(t, action)); return *id ? VISE_OK : VISE_ERR_UNAVAILABLE; };
    a.prompt_shown = [](void*, uint32_t id, int32_t* s) -> vise_status_t { *s = simShown(int(id)); return VISE_OK; };
    a.prompt_hide = [](void*, uint32_t id) -> vise_status_t { simDelete(int(id)); return VISE_OK; };
    memcpy(out, &a, sizeof a); return 1;
}
static void run(double s) { for (int i = 0; i < int(s * 60); i++) { g_time += 100000, g_tick(g_tickUser, 1 / 60.); if (g_fiber) SwitchToFiber(g_fiber); Sleep(0); } }
static int g_fail;
static void check(bool ok, const char* what) { printf("%s VISE's bridge: %s\n", ok ? "PASS" : "FAIL", what); fflush(stdout); g_fail += !ok; }
template <class F> static void sym(HMODULE m, const char* n, F& f) { f = reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(m, n))); if (!f) printf("no %s\n", n); }
int main() {
    g_main = ConvertThreadToFiber(nullptr);
    const HMODULE sim = LoadLibraryA("Sim.dll"), vh = LoadLibraryA("ViceHook.dll");
    if (!sim || !vh) { printf("FAIL load %lu\n", GetLastError()); return 1; }
    World* (*world)(); sym(sim, "simWorld", world); sym(sim, "simSetup", simSetup); W = world(); simSetup();
    sym(sim, "nativeInit", simInit); sym(sim, "nativePush64", simPush); sym(sim, "nativeCall", simCall);
    sym(sim, "simLabel", simLabel); sym(sim, "textLabelSet", simSetLabel);
    sym(sim, "hudPromptFor", simPrompt); sym(sim, "hudPromptShown", simShown); sym(sim, "hudPromptDelete", simDelete);
    vise_compat_vicehook_init_fn init; vise_compat_vicehook_configure_fn configure; vise_compat_vicehook_set_native_exists_fn setExists;
    sym(vh, "vise_compat_vicehook_init", init); sym(vh, "vise_compat_vicehook_configure", configure); sym(vh, "vise_compat_vicehook_set_native_exists", setExists);
    static vise_host_api_v1 host{}; host.size = sizeof host, host.abi_major = VISE_ABI_MAJOR, host.abi_minor = VISE_ABI_MINOR;
    host.log = hostLog, host.register_tick = regTick, host.register_script = regScript, host.script_wait = waitScript, host.invoke_native = native;
    vise_plugin_info_v1 info{}; const auto status = init(&host, &info);
    check(status == VISE_OK, "starts"); if (status != VISE_OK) return 1;
    setExists([](void*, uint64_t) { return 1; }, nullptr);
    vise_vh_compat_services_v1 services{}; services.size = sizeof services, services.get_gameui_api = ui; vise_vh_compat_control_v1 control{}; control.size = sizeof control;
    check(configure(&services, &control) == 1, "takes its services");
    W->kind = "car", W->seat = W->gps = W->roads = W->waterFar = W->allowed = W->noPad = true, W->z = 10;
    load(), check(g_asi != nullptr, "the .asi loads");
    const auto hold = [](double seconds) { W->pad.buttons = 0x2000, run(seconds), W->pad.buttons = 0, run(.5); };
    const auto says = [](const World::Shown& p, const char* words) { return p.handle && !strcmp(p.text, words); };
    run(1);
    check(g_fiber && g_natives > 0, "the script runs and calls the game");
    check(!strcmp(simLabel(0x7B20F4D2), "Speed 1 ~h~[2]~s~ 3 4"), "the 4 is in the game's own list of speeds, whose label is in the .ini");
    check(!W->start.handle, "no prompt without a waypoint");
    W->hasWp = true, W->wx = 60000, run(1);
    check(says(W->start, "Hold: Enable Auto Drive"), "the prompt appears after a waypoint");
    hold(.25);
    check(!W->task, "a tap only ducks");
    hold(1.2);
    check(W->task && says(W->start, "Hold: Disable Auto Drive") && says(W->speeds, "Speed 1 [2] 3 4"), "holding Circle starts the drive, and the speeds are listed");
    for (int i = 0; i < 2; i++) W->pad.rightTrigger = 255, run(.2), W->pad.rightTrigger = 0, run(.2);
    check(W->tv > 59 && says(W->speeds, "Speed 1 2 3 [4]"), "R2 twice is Speed 4");
    W->blocked = W->wreck = true, run(6);
    check(!W->task && says(W->takeOver, "Take Over"), "a car that broke down: the player is told to take over");
    W->blocked = W->wreck = false, W->x += 20, run(.5), hold(1.2);
    check(W->task && !W->takeOver.handle, "and can start it again");
    W->cine = true, run(.5), hold(1.2), W->native = true, W->list = 2, run(2), W->native = false, W->cine = false, run(.3);
    check(W->errors == 0, "the cinematic camera with the game's own list of speeds");
    hold(1.2);
    check(g_subtitles >= 3, "messages go to the subtitles");
    check(W->errors == 0, "every call to the game was well formed");
    fflush(stdout); TerminateProcess(GetCurrentProcess(), UINT(g_fail)); return g_fail;
}
