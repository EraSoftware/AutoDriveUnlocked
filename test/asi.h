// Loads the finished .asi under a clock and keys of the test's own, and reads the files it writes.
#pragma once
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static HMODULE g_asi; static const char* kAsi = "AutoDriveUnlocked.asi";
static LONGLONG g_time = 1000; static bool g_down[256];
static BOOL WINAPI fakeQpc(LARGE_INTEGER* t) { t->QuadPart = g_time; return TRUE; }
static BOOL WINAPI fakeQpf(LARGE_INTEGER* t) { t->QuadPart = 6000000; return TRUE; }
static SHORT WINAPI fakeKey(int vk) { return g_down[vk] ? SHORT(0x8000) : 0; }
static void patch(HMODULE m, const char* name, void* to) {
    auto b = (BYTE*)m; auto nt = (IMAGE_NT_HEADERS*)(b + ((IMAGE_DOS_HEADER*)b)->e_lfanew);
    auto d = (IMAGE_IMPORT_DESCRIPTOR*)(b + nt->OptionalHeader.DataDirectory[1].VirtualAddress);
    for (; d->Name; d++) { auto n = (IMAGE_THUNK_DATA*)(b + d->OriginalFirstThunk), f = (IMAGE_THUNK_DATA*)(b + d->FirstThunk);
        for (; n->u1.AddressOfData; n++, f++) if (!(n->u1.Ordinal >> 63) && !strcmp((char*)((IMAGE_IMPORT_BY_NAME*)(b + n->u1.AddressOfData))->Name, name)) {
            DWORD o; VirtualProtect(&f->u1.Function, 8, PAGE_READWRITE, &o); f->u1.Function = (ULONGLONG)to; return; } }
    printf("  no import %s\n", name);
}
static void load() { g_asi = LoadLibraryA(kAsi); if (!g_asi) { printf("load failed %lu\n", GetLastError()); exit(1); }
    patch(g_asi, "QueryPerformanceCounter", (void*)fakeQpc); patch(g_asi, "QueryPerformanceFrequency", (void*)fakeQpf); patch(g_asi, "GetAsyncKeyState", (void*)fakeKey); }
[[maybe_unused]] static void reload() { FreeLibrary(g_asi); for (int i = 0; i < 500 && GetModuleHandleA(kAsi); i++) Sleep(10); load(); }
static std::string logText() { std::string s; if (FILE* f = fopen("AutoDriveUnlocked.log", "rb")) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f))) s.append(b, n); fclose(f); } return s; }
[[maybe_unused]] static std::string recorded() { std::string s; if (FILE* f = fopen("AutoDriveDrives.csv", "rb")) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f))) s.append(b, n); fclose(f); } return s; }
