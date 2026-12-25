// Every vehicle the game has right now, hundreds of metres around the player. Its natives only name the ones within some 60 m, and at 250 km/h that is
// less than a second. This reads the game's own list of them. How that is laid out comes from VISE's notes (docs/re-deep/world-time-density-1.0.2.1.md),
// and which of its places are taken from ViceHook (src/spawn.cpp), where the count was checked in the game. It is only read, by a function that is
// passed in, so it can be tested without the game. Metres, seconds.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace all_vehicles {

constexpr uint64_t kList = 0xABBE8C8;  // where version 1.0.2.1 has the address of its list, from the start of its program

struct Vehicle {
    double x = 0, y = 0, z = 0, vx = 0, vy = 0;
    uint64_t model = 0;  // the address of what the game knows about its model
};
constexpr uint64_t kModelKey = 0x60;  // and there, the number that the game's natives call that model by

class List {
public:
    std::vector<Vehicle> vehicles;  // the ones that have been there for long enough to know their speed

    // `game`: where the game's program is. `copy(from, to, size)`: copies some of its memory, or returns false when that isn't there. False when the
    // list isn't what it should be.
    template <typename Copy>
    bool look(double now, uint64_t game, Copy copy) {
        vehicles.clear();
        uint64_t at = 0;
        Header list;
        if (!copy(game + kList, &at, sizeof at) || !copy(at, &list, sizeof list)) return false;
        if (list.size != kSize || list.places == 0 || list.places > kMostPlaces || list.taken != kTaken) return false;
        state_.resize(list.places), bytes_.resize(size_t(list.places) * kSize), tracks_.resize(list.places);
        if (!copy(list.states, state_.data(), state_.size() * sizeof state_[0])) return false;
        for (size_t from = 0; from < bytes_.size(); from += kPiece) {  // some of it may not be there
            const size_t size = std::min(kPiece, bytes_.size() - from);
            if (!copy(list.first + from, &bytes_[from], size)) std::fill_n(&bytes_[from], size, uint8_t(0));
        }
        for (size_t i = 0; i < tracks_.size(); i++) {
            const uint8_t* const place = &bytes_[i * kSize];
            float p[3];
            int16_t sector[2];
            Vehicle v;
            memcpy(&v.model, place + 0x20, sizeof v.model), memcpy(p, place + 0x70, sizeof p), memcpy(sector, place + 0x7C, sizeof sector);
            v.x = p[0] + 32. * sector[0], v.y = p[1] + 32. * sector[1], v.z = p[2];
            if ((state_[i] & kTaken) != kTaken || !std::isfinite(v.x + v.y + v.z)) tracks_[i] = Track();
            else if (tracks_[i].moves(now, &v)) vehicles.push_back(v);
        }
        return true;
    }

private:
    static constexpr uint32_t kSize = 0x100, kMostPlaces = 16384, kTaken = 0x1FFFF;
    static constexpr size_t kPiece = 0x1000;

    struct Header {
        uint64_t first = 0;
        uint32_t size = 0, places = 0, used = 0, unknown[5] = {};
        uint64_t states = 0;
        uint32_t taken = 0, padding = 0;
    };
    static_assert(sizeof(Header) == 0x38);

    // Where a vehicle was. The game may move those far away in steps, so their speed is measured over a quarter of a second or more.
    struct Track {
        static constexpr double kOver = 0.25, kFastest = 120;  // s, m/s
        struct Was {
            double at = -1e9, x = 0, y = 0;
        } older, newer;

        bool moves(double now, Vehicle* v) {
            const double since = now - newer.at;
            if (since > 1 || since < 0 || std::hypot(v->x - newer.x, v->y - newer.y) > kFastest * since + 3) older = newer = {now, v->x, v->y};  // another one
            if (now - newer.at >= kOver) older = newer, newer = {now, v->x, v->y};
            const double dt = now - older.at;
            if (dt < kOver) return false;
            v->vx = (v->x - older.x) / dt, v->vy = (v->y - older.y) / dt;
            return true;
        }
    };

    std::vector<uint32_t> state_;
    std::vector<uint8_t> bytes_;
    std::vector<Track> tracks_;
};

}  // namespace all_vehicles
