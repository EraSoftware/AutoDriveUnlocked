// PlayStation controllers, read straight from Windows' HID (USB or Bluetooth), because ViceHook's own pad functions don't show such a
// pad to a plugin. Read only: the pad is opened shared and nothing is sent to it.
//
// The report layouts and the way of finding the pads come from Kerosene's pads.cpp (MIT, Copyright (c) 2026 ACDevkit and
// the Kerosene contributors, github.com/ACDevkit/Kerosene).
#pragma once
#include <windows.h>
extern "C" {
#include <hidsdi.h>
}
#include <setupapi.h>

#include <atomic>
#include <cstdint>
#include <vector>

namespace pspad {

// In XInput's layout.
struct State {
    WORD buttons = 0;
    BYTE lt = 0, rt = 0;
    SHORT lx = 0, ly = 0;
};

inline bool known(USHORT vendor, USHORT product, bool* dualSense) {
    *dualSense = product == 0x0CE6 || product == 0x0DF2;  // DualSense, DualSense Edge
    return vendor == 0x054C && (*dualSense || product == 0x05C4 || product == 0x09CC || product == 0x0BA0);  // DualShock 4
}

// `size` is the device's report size: a DualSense on USB has 64-byte reports.
inline bool parse(bool dualSense, size_t size, const BYTE* b, DWORD n, State* out) {
    if (n < 12) return false;
    const BYTE* p;
    bool full = dualSense;
    if (b[0] == 0x01) {
        p = b + 1;
        full = dualSense && size == 64;  // over Bluetooth, report 1 is the short one
    } else if (b[0] == 0x31 && dualSense) {
        p = b + 2;
    } else if (b[0] == 0x11 && !dualSense) {
        p = b + 3;
    } else {
        return false;
    }
    static const WORD kHat[8] = {0x1, 0x1 | 0x8, 0x8, 0x2 | 0x8, 0x2, 0x2 | 0x4, 0x4, 0x1 | 0x4};
    const BYTE b0 = full ? p[7] : p[4], b1 = full ? p[8] : p[5];
    State s;
    s.lx = SHORT(int(p[0]) * 257 - 32768);
    s.ly = SHORT(32767 - int(p[1]) * 257);
    s.lt = full ? p[4] : p[7];
    s.rt = full ? p[5] : p[8];
    s.buttons = (b0 & 15) < 8 ? kHat[b0 & 15] : 0;
    const struct { BYTE byte, bit; WORD button; } map[] = {{b0, 0x10, 0x4000}, {b0, 0x20, 0x1000}, {b0, 0x40, 0x2000}, {b0, 0x80, 0x8000},
                                                         {b1, 0x01, 0x0100}, {b1, 0x02, 0x0200}, {b1, 0x10, 0x0020}, {b1, 0x20, 0x0010},
                                                         {b1, 0x40, 0x0040}, {b1, 0x80, 0x0080}};
    for (const auto& m : map)
        if (m.byte & m.bit) s.buttons |= m.button;
    *out = s;
    return true;
}

struct Found {
    HANDLE file;
    bool dualSense;
    USHORT size;
};

// The first PlayStation pad that is connected. Takes a while, so it has a thread of its own (below).
inline Found* find() {
    GUID hid;
    HidD_GetHidGuid(&hid);
    const HDEVINFO set = SetupDiGetClassDevsW(&hid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return nullptr;
    Found* found = nullptr;
    SP_DEVICE_INTERFACE_DATA item = {};
    item.cbSize = sizeof item;
    for (DWORD i = 0; !found && SetupDiEnumDeviceInterfaces(set, nullptr, &hid, i, &item); i++) {
        DWORD need = 0;
        SetupDiGetDeviceInterfaceDetailW(set, &item, nullptr, 0, &need, nullptr);
        if (!need) continue;
        std::vector<uint64_t> room(need / 8 + 1);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(room.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (!SetupDiGetDeviceInterfaceDetailW(set, &item, detail, need, nullptr, nullptr)) continue;
        constexpr DWORD kShare = FILE_SHARE_READ | FILE_SHARE_WRITE;
        const HANDLE probe = CreateFileW(detail->DevicePath, 0, kShare, nullptr, OPEN_EXISTING, 0, nullptr);
        if (probe == INVALID_HANDLE_VALUE) continue;
        HIDD_ATTRIBUTES at = {};
        at.Size = sizeof at;
        bool dualSense = false, pad = false;
        HIDP_CAPS caps = {};
        PHIDP_PREPARSED_DATA parsed = nullptr;
        if (HidD_GetAttributes(probe, &at) && known(at.VendorID, at.ProductID, &dualSense) && HidD_GetPreparsedData(probe, &parsed)) {
            // Its main collection only: a pad can have others.
            pad = HidP_GetCaps(parsed, &caps) == HIDP_STATUS_SUCCESS && caps.UsagePage == 1 && (caps.Usage == 5 || caps.Usage == 4);
            HidD_FreePreparsedData(parsed);
        }
        CloseHandle(probe);
        if (!pad) continue;
        const HANDLE file = CreateFileW(detail->DevicePath, GENERIC_READ, kShare, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        if (file == INVALID_HANDLE_VALUE) continue;
        HidD_SetNumInputBuffers(file, 8);  // this handle's own queue: only the newest reports matter
        found = new Found{file, dualSense, caps.InputReportByteLength};
    }
    SetupDiDestroyDeviceInfoList(set);
    return found;
}

class Pad {
public:
    ~Pad() {
        close();
        if (Found* late = found_.exchange(nullptr)) CloseHandle(late->file), delete late;
    }

    bool open() const { return file_ != INVALID_HANDLE_VALUE; }
    bool dualSense() const { return dualSense_; }

    void attach(HANDLE file, bool dualSense, size_t size) {
        close();
        file_ = file;
        dualSense_ = dualSense;
        size_ = size;
        buffer_.assign(size ? size : 128, 0);
        event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        state_ = State();
        seen_ = false;
    }

    // Call once a frame. True while a pad is there and has sent something.
    bool read(State* out) {
        if (Found* f = found_.exchange(nullptr)) {
            attach(f->file, f->dualSense, f->size);
            delete f;
        }
        if (!open()) {
            look();
            return false;
        }
        for (int i = 0; i < 64; i++) {  // everything that came since the last frame
            if (!pending_) {
                ResetEvent(event_);
                wait_ = OVERLAPPED();
                wait_.hEvent = event_;
                if (!ReadFile(file_, buffer_.data(), DWORD(buffer_.size()), nullptr, &wait_) && GetLastError() != ERROR_IO_PENDING) {
                    close();
                    return false;
                }
                pending_ = true;
            }
            DWORD got = 0;
            if (!GetOverlappedResult(file_, &wait_, &got, FALSE)) {
                if (GetLastError() == ERROR_IO_INCOMPLETE) break;
                pending_ = false;
                close();
                return false;
            }
            pending_ = false;
            if (parse(dualSense_, size_, buffer_.data(), got, &state_)) seen_ = true;
        }
        *out = state_;
        return seen_;
    }

private:
    HANDLE file_ = INVALID_HANDLE_VALUE, event_ = nullptr;
    OVERLAPPED wait_ = {};
    std::vector<BYTE> buffer_;
    size_t size_ = 0;
    bool dualSense_ = false, pending_ = false, seen_ = false;
    State state_;
    ULONGLONG nextLook_ = 0;
    std::atomic<Found*> found_{nullptr};
    std::atomic<bool> looking_{false};
    HMODULE self_ = nullptr;

    void close() {
        if (!open()) return;
        if (pending_) {
            DWORD got;
            CancelIoEx(file_, &wait_);
            GetOverlappedResult(file_, &wait_, &got, TRUE);  // the buffer is in use until then
        }
        CloseHandle(file_);
        CloseHandle(event_);
        file_ = INVALID_HANDLE_VALUE;
        event_ = nullptr;
        pending_ = seen_ = false;
    }

    static DWORD WINAPI lookThread(void* self) {
        Pad& pad = *static_cast<Pad*>(self);
        const HMODULE module = pad.self_;
        delete pad.found_.exchange(find());
        pad.looking_ = false;
        FreeLibraryAndExitThread(module, 0);
    }

    void look() {
        const ULONGLONG now = GetTickCount64();
        if (looking_ || now < nextLook_) return;
        nextLook_ = now + 5000;
        // The thread holds this file in memory until it is done.
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&lookThread), &self_)) return;
        looking_ = true;
        if (const HANDLE thread = CreateThread(nullptr, 0, lookThread, this, 0, nullptr)) {
            CloseHandle(thread);
        } else {
            looking_ = false;
            FreeLibrary(self_);
        }
    }
};

}  // namespace pspad
