// Dirt bike: the rider stays on. The bike throws its rider when a hard landing or a hit is over its tuning's
// limits (the game logs "dirtbike: rider thrown by ..."). The bike object points at its tuning (B().bike_tuning,
// +0xF20 on public); in there B().bike_crash is crash_land and B().bike_hold is hold_dv (+0x570 / +0x584 on
// public), and from c0b48cb517ec on B().bike_stop is stop_most_ms (the most speed it may lose at once), the limits the throw is checked against (the checks were matched instruction for instruction).
// The bike still falls over when it is upside down; then you get off as usual.
#include "../feature.h"
#include "../lang.h"
#include "../game.h"
#include "../settings.h"
#include "../ui.h"
#include "imgui.h"
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>

namespace {
    constexpr float kNever = 1.0e6f;
}

struct Bike : Feature {
    bool stayOn = false;
    struct Kept { float crash, hold, stop; };         // stop: only where the build has it, 0 otherwise
    std::map<uintptr_t, Kept> kept;     // tuning address -> its stock limits
    uintptr_t session = 0;
    ULONGLONG lastScan = 0;
    int bikes = 0;

    const char* Name() override { return "Dirt bike"; }
    const char* Page() override { return "Bike"; }
    const char* Tab() override { return "Vehicle"; }
    int Order() override { return 30; }

    bool Badge(char* b, size_t n) override {
        if (!stayOn) return false;
        snprintf(b, n, T("STAY ON"));
        return true;
    }
    void Reset() override { stayOn = false; }
    void LoadSettings() override { stayOn = settings::B("bike.stayon", false); }
    void SaveSettings() override { settings::Set("bike.stayon", stayOn); }

    static bool IsBike(size_t i) {
        char cls[64];
        if (game::MachineClass(i, cls, sizeof cls)) return !strncmp(cls, "dirtbike", 8);
        char name[64];
        return game::MachineName(i, name, sizeof name) && strstr(name, "dirtbike");
    }
    static bool Sane(float v) { return std::isfinite(v) && v > 0 && v < 10000; }

    // put every tuning we changed back, where it still holds what we wrote
    void PutBack() {
        for (auto& [t, k] : kept) {
            float c, h;
            if (game::ReadAt(t + game::B().bike_crash, c) && c == kNever) game::WriteAt(t + game::B().bike_crash, k.crash);
            if (game::ReadAt(t + game::B().bike_hold, h) && h == kNever) game::WriteAt(t + game::B().bike_hold, k.hold);
            float s;
            if (const uintptr_t at = game::B().bike_stop; at && game::ReadAt(t + at, s) && s == kNever) game::WriteAt(t + at, k.stop);
        }
        kept.clear();
    }

    void Apply() {
        int n = 0;
        for (size_t i = 0, count = game::MachineCount(); i < count; ++i) {
            uintptr_t m = game::Machine(i), t = 0;
            if (!m || !IsBike(i) || !game::ReadAt(m + game::B().bike_tuning, t) || t < 0x10000 || t % 4) continue;
            float c, h, stop = 0;
            const uintptr_t stopAt = game::B().bike_stop;
            if (stopAt && !game::ReadAt(t + stopAt, stop)) continue;
            if (!game::ReadAt(t + game::B().bike_crash, c) || !game::ReadAt(t + game::B().bike_hold, h)) continue;
            auto it = kept.find(t);
            if (it == kept.end()) {
                if (!Sane(c) || !Sane(h) || (stop != 0 && !Sane(stop))) continue;                // not the layout we know: leave it alone
                it = kept.emplace(t, Kept{ c, h, stop }).first;
            }
            if (c != kNever) game::WriteAt(t + game::B().bike_crash, kNever);
            if (h != kNever) game::WriteAt(t + game::B().bike_hold, kNever);
            if (stop > 0 && stop != kNever) game::WriteAt(t + stopAt, kNever);        // 0: the game does not check it
            ++n;
        }
        bikes = n;
    }

    void Tick() override {
        uintptr_t s = game::Session();
        if (s != session) { kept.clear(); session = s; bikes = 0; }     // another site: its tunings are new memory
        if (!s || !game::Ready()) return;
        if (!stayOn) { if (!kept.empty()) PutBack(); return; }
        ULONGLONG now = GetTickCount64();
        if (now - lastScan < 1000) return;                              // bikes come and go: look once a second
        lastScan = now;
        Apply();
    }
    void Shutdown() override { if (game::Session()) PutBack(); }

    void Draw() override {
        if (!game::Session()) { ui::Hint("Load into a site to use this."); return; }
        ui::Toggle("Stay on the bike", &stayOn, "Hard landings and hits no longer throw you off the dirt bike.");
        if (stayOn) {
            if (bikes == 1) ui::Dim("1 dirt bike on the site"); else if (bikes) ui::Dim("%d dirt bikes on the site", bikes);
            else ui::Dim("no dirt bike on the site yet");
        }
    }
};

REGISTER_FEATURE(Bike);
