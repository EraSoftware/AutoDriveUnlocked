// The wheel and the pedals of a car, told straight to the part of the game that every driver of a car tells them to, whoever sits in it. The native for it
// takes such an input too, but with a time to last the car then gets zeros. Where the functions are and what they take comes from Kerosene
// (src/drivetrain_car.cpp, src/vehmods.cpp), ViceHook (src/pedal.cpp, src/patterns.cpp) and VISE (docs/architecture); all for
// version 1.0.2.1. Gas and brakes were seen to work like this in the game. The wheel was not, up to now.
//
// This compiler can't catch a fault, so none may happen:
// - Every address is only read through `copy`, which says so when nothing is there, and never directly.
// - Two of the game's functions are called, and only after their code was found to be what it should be, byte by byte. The first looks up a vehicle, as
//   each of the game's own natives does with the same two numbers, and answers 0 for one that is gone. The second only writes into what the first led to.
// - What leads from the vehicle to its controls is a third function of the game. It is not called: its few steps are done here, with `copy`.
// So all of it has to happen on the script thread, where no vehicle can go away in between, and nothing found may be kept for the next frame.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace car_inputs {

using Copy = bool (*)(uint64_t from, void* to, size_t size);

constexpr uint64_t kFindVehicle = 0xD35050, kFindControls = 0x4EC2D10, kTell = 0x5299A50;  // from the start of the game's program
constexpr uint64_t kFindEngine = 0x50572A0;  // only read, to see that the engine is found the same way
constexpr int kMostMs = 200;  // for so long an input may last at most, as in ViceHook

class Direct {
public:
    // Checks by their code that the functions are where this version of the game has them. `base`: where the game's program is, 0 when unknown.
    bool ready(uint64_t base, Copy copy) {
        if (base && base == base_) return good_;  // looked at before
        base_ = controls_ = 0, good_ = false, copy_ = copy;
        if (!base || !copy) return fail("where the game's program is isn't known");
        base_ = base;
        // push rsi; sub rsp, 32; call the lookup; test rax, rax   ...   mov edx, the kind "vehicle"; mov rcx, rsi; call [rax + 8]
        static constexpr int find[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x76, 0x22, 0x70, 0xFF, 0x48, 0x85, 0xC0, -1, -1, -1, -1, -1, -1, -1, -1,
                                       0xBA, 0xA9, 0xAA, 0x20, 0xF8, 0x48, 0x89, 0xF1, 0xFF, 0x50, 0x08};
        // Is it a vehicle's number? places[number * a + 12] is which of all controls are its own, or 0xFFFF.
        static constexpr int controls[] = {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x04, 0x00, 0x75, 0x3A, 0x81, 0xE1, 0xFF, 0xFF, 0x01,
                                           0x00, 0x0F, 0xAF, 0x0D, -1, -1, -1, -1, 0x48, 0x8B, 0x05, -1, -1, -1, -1, 0x83, 0xC1, 0x0C, 0x0F, 0xB7, 0x04, 0x48,
                                           0x48, 0x3D, 0xFF, 0xFF, 0x00, 0x00, 0x74, 0x17, 0x48, 0x8B, 0x0D, -1, -1, -1, -1, 0x48, 0x0F, 0xAF, 0x81, 0xC8,
                                           0x00, 0x00, 0x00, 0x48, 0x03, 0x81, 0xC0, 0x00, 0x00, 0x00, 0xC3, 0x31, 0xC0, 0xC3};
        // Copies the two numbers of the value, puts the last two arguments the other way round, and calls what does the work.
        static constexpr int tell[] = {0x48, 0x83, 0xEC, 0x38, 0x8B, 0x44, 0x24, 0x60, 0x4D, 0x8B, 0x10, 0x4C, 0x8D, 0x44, 0x24, 0x30, 0x44, 0x89, 0x4C, 0x24,
                                       0x20, 0x41, 0x89, 0xC1, 0x4D, 0x89, 0x10, 0xE8, -1, -1, -1, -1, 0x90, 0x48, 0x83, 0xC4, 0x38, 0xC3};
        if (!is(kFindVehicle, find)) return fail("the game's way to look up a vehicle isn't the known one");
        if (!is(kFindControls, controls)) return fail("the game's way to a car's controls isn't the known one");
        if (!is(kTell, tell)) return fail("the game's way to tell a car's controls isn't the known one");
        uint64_t works = 0;
        if (!points(kFindControls + 20 + 3, &each_) || !points(kFindControls + 27 + 3, &places_) || !points(kFindControls + 49 + 3, &all_) ||
            !points(kTell + 27 + 1, &works))
            return fail("the game's code leads out of its program");
        // The part with the engine has the nitrous in it. It is found just as the controls are, with 18 for 12: when the game's own code for that says so.
        static constexpr int engine[] = {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x04, 0x00, 0x75, 0x3A, 0x81, 0xE1, 0xFF, 0xFF, 0x01,
                                         0x00, 0x0F, 0xAF, 0x0D, -1, -1, -1, -1, 0x48, 0x8B, 0x05, -1, -1, -1, -1, 0x83, 0xC1, 0x12, 0x0F, 0xB7, 0x04, 0x48,
                                         0x48, 0x3D, 0xFF, 0xFF, 0x00, 0x00, 0x74, 0x17, 0x48, 0x8B, 0x0D, -1, -1, -1, -1, 0x48, 0x0F, 0xAF, 0x81, 0x28,
                                         0x01, 0x00, 0x00, 0x48, 0x03, 0x81, 0x20, 0x01, 0x00, 0x00, 0xC3, 0x31, 0xC0, 0xC3};
        uint64_t same[3] = {};
        engine_ = is(kFindEngine, engine) && points(kFindEngine + 20 + 3, &same[0]) && points(kFindEngine + 27 + 3, &same[1]) && points(kFindEngine + 49 + 3, &same[2]) &&
                  same[0] == each_ && same[1] == places_ && same[2] == all_;
        why_ = "";
        return good_ = true;
    }

    // How full the nitrous of the vehicle is that on() was asked for in this frame, from 0 to 1, or -1 when that can't be told. `lit`: whether it burns.
    double nitrous(bool* lit) const {
        if (!good_ || !engine_ || !places_at_) return -1;
        uint16_t place = 0xFFFF;
        uint64_t them[2] = {};
        if (!copy_(places_at_ + 2 * uint64_t(first_ + 0x12), &place, sizeof place) || place == 0xFFFF) return -1;
        if (!copy_(all_at_ + 0x120, them, sizeof them) || !likely(them[0]) || them[1] < 0xB0 || them[1] > 0x100000) return -1;
        const uint64_t at = them[0] + place * them[1];
        struct { float level, capacity; uint8_t burns; } part = {};
        if (!likely(at) || !copy_(at + 0xA4, &part, 9)) return -1;
        if (!std::isfinite(part.level) || !std::isfinite(part.capacity) || part.capacity <= 0 || part.capacity > 10000 || part.level < 0 || part.level > part.capacity * 1.01f || part.burns > 1) return -1;
        *lit = part.burns;
        return std::fmin(part.level / part.capacity, 1.);
    }

    // Finds the controls of this vehicle, for this frame only. False when it has none.
    bool on(const uint64_t vehicle[2]) {
        controls_ = places_at_ = 0;
        if (!good_) return false;
        if (!vehicle[0] && !vehicle[1]) return fail("there is no vehicle");
        alignas(16) uint64_t handle[2] = {vehicle[0], vehicle[1]};
        const uint64_t object = reinterpret_cast<uint64_t (*)(const uint64_t*)>(base_ + kFindVehicle)(handle);
        uint32_t number = 0, each = 0;
        if (!object) return fail("the game knows no such vehicle");
        if (!likely(object) || !copy_(object + 0x9C, &number, sizeof number) || (number & 0x3E0000) != 0x40000)
            return fail("the vehicle has no number of its own");
        uint64_t places = 0, all = 0, them[2] = {};  // the first of all controls, and how big each is
        uint16_t place = 0xFFFF;
        if (!copy_(each_, &each, sizeof each) || !copy_(places_, &places, sizeof places) || !copy_(all_, &all, sizeof all) || !likely(places) ||
            !likely(all))
            return fail("the game's list of controls isn't there");
        const uint32_t which = (number & 0x1FFFF) * each + 12;  // in 32 bits, as the game does it
        places_at_ = places, all_at_ = all, first_ = (number & 0x1FFFF) * each;
        if (!copy_(places + 2 * uint64_t(which), &place, sizeof place)) return fail("the vehicle isn't in the game's list of controls");
        if (place == 0xFFFF) return fail("the vehicle has no controls");
        if (!copy_(all + 0xC0, them, sizeof them) || !likely(them[0]) || them[1] < kPart || them[1] > 0x100000)
            return fail("the game's list of controls isn't what it should be");
        const uint64_t at = them[0] + place * them[1];
        uint8_t part[kPart];
        if (!likely(at) || !copy_(at, part, sizeof part)) return fail("the vehicle's controls can't be read");
        controls_ = at, why_ = "";
        return true;
    }

    // Tells one of them, after on() in the same frame. `action`: such as 0x74D5E091 for the wheel. It lasts for `ms`, so it is told anew on every frame.
    bool send(uint32_t action, float value, int ms) {
        if (!controls_ || !action || !std::isfinite(value) || std::fabs(value) > 1 || ms < 1 || ms > kMostMs) return false;
        alignas(16) const float pair[4] = {value, 0, 0, 0};
        reinterpret_cast<int64_t (*)(uint64_t, uint64_t, const float*, int, int)>(base_ + kTell)(controls_, uint64_t(action) << 32, pair, 1, ms);
        return true;
    }

    const char* why() const { return why_; }

    // For the log: what the two lists in the controls hold for the wheel and the pedals. The first is what the natives read a control from ("has"), the second
    // is where SET_VEHICLE_BRAKE looks ("told"). How their entries are laid out isn't known, so these are plain numbers: each control's place, and what follows
    // it. Without any of the controls' names in a list, its first twelve numbers.
    int dump(char* text, int size) const {
        if (!text || size < 1) return 0;
        *text = 0;
        uint32_t part[0x70 / 4];
        if (!controls_ || !copy_(controls_, part, sizeof part)) return 0;
        Line line{text, size};
        line.add("ways");
        for (int i = 0x10 / 4; i < 0x2C / 4; i++) line.add(" %X", part[i]);
        list(line, " | has", part, 0x1C);
        list(line, " | told", part, 0x5C);
        return line.used;
    }

private:
    static constexpr size_t kPart = 0x150;  // of the controls, that natives are known to use
    uint64_t base_ = 0, controls_ = 0;
    uint64_t each_ = 0, places_ = 0, all_ = 0;
    uint64_t places_at_ = 0, all_at_ = 0;  // for this frame only
    uint32_t first_ = 0;
    bool engine_ = false;
    Copy copy_ = nullptr;
    bool good_ = false;
    const char* why_ = "nobody has looked yet";

    bool fail(const char* why) { return why_ = why, false; }

    static bool likely(uint64_t at) { return at >= 0x10000 && at < 0x800000000000 && !(at & 7); }

    // Whether the game has this code there; -1 stands for any byte. Another mod may have put a jump of its own over the first 14 bytes. The game itself goes
    // through that, so this does too, when all the rest is as it should be.
    template <int N>
    bool is(uint64_t at, const int (&code)[N]) const {
        constexpr int kJump = 16;  // where the first whole instruction after such a jump begins, or a little later
        uint8_t there[N];
        if (!copy_(base_ + at, there, N)) return false;
        const auto same = [&](int from) {
            for (int i = from; i < N; i++) if (code[i] >= 0 && there[i] != code[i]) return false;
            return true;
        };
        if (same(0)) return true;
        const bool jumps = there[0] == 0xE9 || (there[0] == 0xFF && there[1] == 0x25);
        int32_t ahead = 0;
        uint64_t to = 0;
        uint8_t first = 0;
        memcpy(&ahead, there + (there[0] == 0xE9 ? 1 : 2), sizeof ahead);
        if (!jumps || !same(kJump)) return false;
        if (there[0] == 0xE9) to = base_ + at + 5 + int64_t(ahead);
        else if (!copy_(base_ + at + 6 + int64_t(ahead), &to, sizeof to)) return false;
        return to > 0xFFFF && copy_(to, &first, 1);
    }

    // Where one of the code's references leads, which has to be inside the game's program.
    bool points(uint64_t at, uint64_t* to) const {
        int32_t ahead = 0;
        uint8_t first = 0;
        if (!copy_(base_ + at, &ahead, sizeof ahead)) return false;
        const int64_t place = int64_t(at) + 4 + ahead;
        *to = base_ + uint64_t(place);
        return place >= 0x1000 && place < 0x20000000 && copy_(*to, &first, 1);
    }

    struct Line {
        char* text;
        int size, used = 0;
        template <typename... A>
        void add(const char* format, A... args) {
            if (used >= size - 1) return;
            const int n = snprintf(text + used, size_t(size - used), format, args...);
            used = n < 0 ? used : used + n < size ? used + n : size - 1;
        }
        void number(uint32_t bits) {  // as a plain value where it looks like one
            float f;
            memcpy(&f, &bits, sizeof f);
            if (std::fabs(f) >= 1e-4 && std::fabs(f) < 1e4) add(" %.3f", double(f));
            else add(" %X", bits);
        }
    };

    void list(Line& line, const char* name, const uint32_t* part, int at) const {
        static constexpr struct {
            uint32_t action;
            const char* name;
        } kKnown[] = {{0x74D5E091, "wheel"}, {0xEA0151DC, "gas"}, {0x0E83633C, "brakes"}, {0x281E61A5, "handbrake"}};
        uint64_t to = 0;
        uint32_t words[0x800 / 4] = {};
        int bytes = sizeof words;
        memcpy(&to, part + at / 4 + 1, sizeof to);
        line.add("%s %X:", name, part[at / 4]);
        if (!likely(to)) return line.add(" none");
        while (bytes >= 0x40 && !copy_(to, words, size_t(bytes))) bytes /= 2;  // it may end where the memory does
        if (bytes < 0x40) return line.add(" unreadable");
        const int many = bytes / 4;
        bool any = false;
        for (const auto& known : kKnown) {
            for (int i = 0, seen = 0; i < many && seen < 2; i++) {
                if (words[i] != known.action) continue;
                any = true, seen++;
                line.add(" %s +%X", known.name, i * 4);
                for (int j = i + 1; j < many && j < i + 7; j++) line.number(words[j]);
            }
        }
        if (!any) for (int i = 0; i < 12; i++) line.number(words[i]);
    }
};

}  // namespace car_inputs
