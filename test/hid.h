// A DualSense over Bluetooth that only Windows shows: the .asi's HID calls are answered here, and its reports come through a pipe.
#pragma once
#include "harness.h"
extern "C" {
#include <hidsdi.h>
}
#include <setupapi.h>

namespace hid {

static HANDLE g_out, g_in;
static bool g_unplugged;
static DWORD g_item;  // counts the devices that were looked at: every other one is the pad

static HDEVINFO WINAPI list(const GUID*, PCWSTR, HWND, DWORD) { return HDEVINFO(1); }
static BOOL WINAPI item(HDEVINFO, void*, const GUID*, DWORD i, void*) { return i < 2 && !g_unplugged; }
static BOOL WINAPI detail(HDEVINFO, void*, SP_DEVICE_INTERFACE_DETAIL_DATA_W* d, DWORD, DWORD* need, void*) {
    if (!d) return *need = 64, FALSE;
    wcscpy(d->DevicePath, g_item++ % 2 ? L"pad" : L"mouse");
    return TRUE;
}
static BOOL WINAPI done(HDEVINFO) { return TRUE; }
static HANDLE WINAPI open(LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES, DWORD, DWORD flags, HANDLE) {
    if (access & GENERIC_WRITE) printf("  the pad was opened for writing\n"), g_fail++;
    if (share != (FILE_SHARE_READ | FILE_SHARE_WRITE)) printf("  the pad wasn't shared\n"), g_fail++;
    if (!access) return CreateEventA(nullptr, 0, 0, wcscmp(path, L"pad") ? "isMouse" : "isPad");
    char pipe[40];
    snprintf(pipe, sizeof pipe, "\\\\.\\pipe\\fakepad%lu", GetCurrentProcessId());
    g_out = CreateNamedPipeA(pipe, PIPE_ACCESS_OUTBOUND, PIPE_TYPE_MESSAGE, 1, 65536, 65536, 0, nullptr);
    g_in = CreateFileA(pipe, GENERIC_READ | FILE_WRITE_ATTRIBUTES, 0, nullptr, OPEN_EXISTING, flags, nullptr);
    DWORD messages = PIPE_READMODE_MESSAGE;
    SetNamedPipeHandleState(g_in, &messages, nullptr, nullptr);
    return g_in;
}
static BOOLEAN WINAPI attributes(HANDLE, HIDD_ATTRIBUTES* a) {
    const bool pad = g_item % 2 == 0;
    a->VendorID = pad ? 0x054C : 0x046D, a->ProductID = pad ? 0x0CE6 : 1;
    return TRUE;
}
static BOOLEAN WINAPI parsed(HANDLE, PHIDP_PREPARSED_DATA* p) { return *p = nullptr, TRUE; }
static BOOLEAN WINAPI freed(PHIDP_PREPARSED_DATA) { return TRUE; }
static BOOLEAN WINAPI buffers(HANDLE, ULONG) { return TRUE; }
static NTSTATUS WINAPI caps(PHIDP_PREPARSED_DATA, HIDP_CAPS* c) {
    *c = {};
    c->UsagePage = 1, c->Usage = 5, c->InputReportByteLength = 78;
    return HIDP_STATUS_SUCCESS;
}

// The DualSense's full report over Bluetooth, 0x31.
static void report() {
    BYTE r[78] = {0x31, 0x10, BYTE((W->pad.thumbLX + 32768) / 257), 128, 128, 128, W->pad.leftTrigger, W->pad.rightTrigger, 0, 0, 0};
    r[9] = BYTE(8 | (W->pad.buttons & Y ? 0x80 : 0) | (W->pad.buttons & B ? 0x40 : 0));
    DWORD written;
    for (int i = 0; i < 20; i++) WriteFile(g_out, r, 78, &written, nullptr);
}

// Lets time pass with the pad sending.
static void go(double seconds) {
    for (int i = 0; i < int(seconds * g_fps + .5); i++) {
        if (g_out) report();
        step(1 / g_fps);
    }
}
static void hold(WORD button, double seconds) { W->pad.buttons = button, go(seconds), W->pad.buttons = 0, go(.3); }
static void pull(BYTE& trigger) { trigger = 255, go(.2), trigger = 0, go(.2); }

static void waitForPad() {
    for (int i = 0; i < 800 && !g_out; i++) step(.02), Sleep(10);
}

static void cases() {
    world("car", true, 60000, 0);
    W->noPad = W->deaf = true;
    load();
    const struct {
        const char* name;
        void* by;
    } calls[] = {{"SetupDiGetClassDevsW", (void*)list}, {"SetupDiEnumDeviceInterfaces", (void*)item}, {"SetupDiGetDeviceInterfaceDetailW", (void*)detail},
                 {"SetupDiDestroyDeviceInfoList", (void*)done}, {"CreateFileW", (void*)open}, {"HidD_GetAttributes", (void*)attributes},
                 {"HidD_GetPreparsedData", (void*)parsed}, {"HidD_FreePreparsedData", (void*)freed}, {"HidD_SetNumInputBuffers", (void*)buffers},
                 {"HidP_GetCaps", (void*)caps}};
    for (const auto& c : calls) patch(g_asi, c.name, c.by);
    waitForPad();
    run("Windows shows the pad", [] {
        CHECK(g_out);
        go(.5);
        CHECK(logText().find("DualSense read from Windows") != std::string::npos);
    });
    run("hold Circle: a tap ducks, a hold starts, the game reports nothing", [] {
        world("car", true, 60000, 0);
        W->noPad = W->deaf = true;
        hold(B, .3), go(.7);
        CHECK(!W->task);
        hold(B, .7);
        CHECK(W->task);
        go(.5), hold(B, .7);
        CHECK(!W->task);
    });
    run("R2, L2, steering and the skip from the same pad", [] {
        world("car", true, 60000, 0);
        W->noPad = W->deaf = true;
        hold(B, .8);
        CHECK(W->task);
        pull(W->pad.rightTrigger), pull(W->pad.rightTrigger);
        CHECK(lists("Speed 1 2 3 [4]") && W->tv > 59);
        pull(W->pad.leftTrigger);
        CHECK(lists("Speed 1 2 [3] 4"));
        W->pad.thumbLX = 30000, go(.3);
        CHECK(!W->task && has("You're driving"));
        W->pad.thumbLX = 0, go(.5), hold(B, .8);
        CHECK(W->task);
        hold(Y, .2);
        CHECK(has("skip:"));
        go(15);
        CHECK(clean());
    });
    run("unplugged: no button sticks, and it comes back", [] {
        world("car", true, 60000, 0);
        W->noPad = W->deaf = true, W->pad.buttons = B, go(.2);
        g_unplugged = true, CloseHandle(g_out), g_out = nullptr, step(2);
        CHECK(!W->task);
        g_unplugged = false, W->pad.buttons = 0, waitForPad();
        CHECK(g_out);
        hold(B, .8);
        CHECK(W->task);
    });
}

}  // namespace hid
