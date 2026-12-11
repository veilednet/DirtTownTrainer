// Vehicle: engine power, top speed and brakes for every machine, plus unflip.
//
// Each machine class keeps its drive settings in a controller struct hanging off the machine
// (pointer somewhere in machine+0xC80..0x1300; the offset differs per class). Two shapes:
//   geared (truck, hooklift, tractor, dirt bike): +0x60 engine_torque, max_rpm, min_rpm, and
//            elsewhere steer_max_deg, steer_rate, brake_torque, max_speed in a row
//   rimpull (dozer, excavator, loaders, hauler, feeder): rpm, rpm, rpm, rimpull, power, top_speed
// They are found by shape at run time, so every class (and new ones) is covered.
#include "teleport.h"
#include "../feature.h"
#include "../lang.h"
#include "../paths.h"
#include "../input.h"
#include "../keys.h"
#include "../settings.h"
#include "../ui.h"
#include "imgui.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

namespace {
    enum Kind { Power, Speed, Brake, KindCount };

    struct Field { uintptr_t addr; float orig; float written; Kind kind; };
    struct Drive { uintptr_t machine = 0; std::vector<Field> fields; float power = 0, speed = 0; bool geared = false; char cls[32] = ""; };

    // a machine that left the slot (sold, stowed, replaced): its fields go back to stock only while they still
    // hold what we wrote (so they are still the settings and not memory the game has reused); then they are dropped
    void GiveBack(Drive& d) { for (auto& f : d.fields) { float v; if (game::ReadAt(f.addr, v) && v == f.written) game::WriteAt(f.addr, f.orig); } }

    bool Plaus(uintptr_t p) { return p > 0x10000 && p < 0x7FFFFFFFFFFF && p % 8 == 0; }
    bool Whole(float v) { return v == std::floor(v); }

    // reads up to n bytes, stopping at the first unreadable page
    size_t ReadSome(uintptr_t a, void* out, size_t n) {
        size_t got = 0;
        while (got < n) {
            size_t k = n - got < 0x100 ? n - got : 0x100;
            if (!game::CopyIn(a + got, static_cast<char*>(out) + got, k)) break;
            got += k;
        }
        return got;
    }

    // taken: every address any machine already owns, so nothing is scaled twice
    void Find(uintptr_t m, Drive& d, std::vector<uintptr_t>& taken) {
        d = Drive{}; d.machine = m;
        std::vector<uintptr_t> seen;
        auto add = [&](uintptr_t a, Kind k) {
            for (auto t : taken) if (t == a) return;
            taken.push_back(a);
            float v; if (!game::ReadAt(a, v)) return;
            d.fields.push_back({ a, v, v, k });
            if (k == Power && v > d.power) d.power = v;
            if (k == Speed) d.speed = v;
        };
        for (uintptr_t o = 0xC80; o < 0x1300; o += 8) {   // 0.2.0 48a7 moved machine fields +0x200
            uintptr_t p;
            if (!game::ReadAt(m + o, p) || !Plaus(p)) continue;
            bool dup = false; for (auto s : seen) if (s == p) dup = true;
            if (dup) continue;
            seen.push_back(p);
            float f[0x300];
            size_t n = ReadSome(p, f, sizeof f) / 4;
            for (size_t k = 0; k + 6 <= n; ++k) {
                float a = f[k], b = f[k + 1], c = f[k + 2], r = f[k + 3], pw = f[k + 4], s = f[k + 5];
                if (a >= 300 && a <= 10000 && b >= 300 && b <= 10000 && c >= 300 && c <= 10000 && r >= 1e4f && r < 1e8f &&
                    pw >= 1e4f && pw < 1e8f && s > 0.3f && s < 80) {
                    add(p + 4 * (k + 3), Power); add(p + 4 * (k + 4), Power); add(p + 4 * (k + 5), Speed);
                }
            }
            for (size_t k = 0; k + 4 <= n; ++k) {
                float deg = f[k], rate = f[k + 1], brake = f[k + 2], top = f[k + 3];
                if (deg >= 10 && deg <= 90 && Whole(deg) && rate >= 0.05f && rate <= 10 && brake >= 1000 && brake <= 1e5f &&
                    Whole(brake) && top >= 3 && top <= 100) {
                    add(p + 4 * (k + 2), Brake); add(p + 4 * (k + 3), Speed);
                }
            }
            // geared engine: torque, max rpm, min rpm at +0x60 of a struct starting on this pointer's 16-byte line
            // bike (dirt bike, snowmobile): from B().bike_row (+0x300 on public) mass, wheelbase, thrust, brake ...
            // +0x64 power
            const size_t r = game::B().bike_row / 4;
            bool bike = n > r + 0x19 && f[r] >= 50 && f[r] <= 2000 && f[r + 1] >= 0.5f && f[r + 1] <= 3 && f[r + 2] >= 100 &&
                        f[r + 2] <= 1e5f && f[r + 3] >= 100 && f[r + 3] <= 1e5f && f[r + 0x19] >= 1e3f && f[r + 0x19] <= 1e7f;
            if (bike) { add(p + 4 * r + 8, Power); add(p + 4 * r + 0x64, Power); add(p + 4 * r + 0xC, Brake); d.geared = true; }
            // geared engine at +0x60: torque, max rpm, min rpm, and no rimpull right after (that is the rimpull shape)
            else if (n > 0x1B && f[0x18] >= 50 && f[0x18] <= 30000 && Whole(f[0x18]) && f[0x19] >= 1000 && f[0x19] <= 12000 &&
                     f[0x1A] >= 300 && f[0x1A] <= 3000 && f[0x1A] < f[0x19] && f[0x1B] < 1000) {
                add(p + 0x60, Power); d.geared = true;
            }
        }
    }
}

struct Vehicle : Feature {
    float mult[KindCount] = { 1, 1, 1 };
    float boost = 3.0f;                   // extra power and top speed while Left Alt is held
    bool boosting = false;
    std::map<size_t, Drive> drives;       // by machine number
    ULONGLONG lastScan = 0;
    uintptr_t scannedFor = 0;
    char note[256] = "";

    bool Badge(char* b, size_t n) override {
        if (boosting) { snprintf(b, n, T("BOOST x%g"), boost); return true; }
        float hi = mult[0]; for (float m : mult) if (m > hi) hi = m;
        if (mult[0] == 1 && mult[1] == 1 && mult[2] == 1) return false;
        snprintf(b, n, T("ENGINE x%g"), hi);
        return true;
    }
    void Reset() override { mult[Power] = mult[Speed] = mult[Brake] = 1; }
    void LoadSettings() override {
        mult[Power] = settings::F("veh.power", 1, 0.5f, 20.0f); mult[Speed] = settings::F("veh.speed", 1, 0.5f, 10.0f); mult[Brake] = settings::F("veh.brake", 1, 0.5f, 10.0f); boost = settings::F("veh.boost", 3, 1.0f, 10.0f);
    }
    void SaveSettings() override {
        settings::Set("veh.power", mult[Power]); settings::Set("veh.speed", mult[Speed]); settings::Set("veh.brake", mult[Brake]); settings::Set("veh.boost", boost);
    }

    const char* Name() override { return "Engine & speed"; }
    const char* Page() override { return "Engine"; }
    const char* Tab() override { return "Vehicle"; }
    int Order() override { return 10; }

    void Rescan() {
        lastScan = GetTickCount64();
        scannedFor = game::Session();
        DropGone();
        lastScan = GetTickCount64();
        std::vector<uintptr_t> taken;
        for (auto& [i, d] : drives) for (auto& f : d.fields) taken.push_back(f.addr);
        for (size_t i = 0, n = game::MachineCount(); i < n; ++i) {
            uintptr_t m = game::Machine(i);
            char name[64];
            if (!m || !game::MachineName(i, name, sizeof name) || !strncmp(name, "walker", 6)) continue;
            auto it = drives.find(i);
            if (it != drives.end() && it->second.machine == m) continue;
            Drive d; Find(m, d, taken);
            if (!game::MachineClass(i, d.cls, sizeof d.cls)) d.cls[0] = 0;
            if (d.fields.empty()) drives.erase(i); else drives[i] = d;
        }
    }

    // drop machines that are gone or whose slot now holds another one (before anything is written to them)
    void DropGone() {
        bool any = false;
        for (auto it = drives.begin(); it != drives.end();) {
            if (game::Machine(it->first) == it->second.machine) { ++it; continue; }
            GiveBack(it->second); it = drives.erase(it); any = true;
        }
        if (any) lastScan = 0;                           // look again soon: a field another machine shares is free now
    }

    void Report() {                                       // %TEMP%\dt_vehicles.txt: what was found, for checking
        FILE* fp = nullptr;
        if (_wfopen_s(&fp, paths::Temp(L"dt_vehicles.txt").c_str(), L"w") || !fp) return;
        const char* kn[] = { "power", "speed", "brake" };
        for (auto& [i, d] : drives) {
            char name[64] = "?"; game::MachineName(i, name, sizeof name);
            fprintf(fp, "%zu %s%s:", i, name, d.geared ? " (geared)" : "");
            for (auto& f : d.fields) fprintf(fp, " %s=%g@+%llx", kn[f.kind], f.orig, (unsigned long long)(f.addr - d.machine));
            fputc('\n', fp);
        }
        fclose(fp);
    }

    void Apply(bool restore) {
        char seatCls[32] = "";
        int seat = game::Seat();
        if (boosting && (seat < 0 || !game::MachineClass(size_t(seat), seatCls, sizeof seatCls))) seatCls[0] = 0;
        for (auto& [i, d] : drives) {
            // boost is for what you drive (and the machines of its kind, which may share its settings)
            bool boosted = boosting && (int(i) == seat || (seatCls[0] && !strcmp(d.cls, seatCls)));
            for (auto& f : d.fields) {
                float cur;
                if (!game::ReadAt(f.addr, cur)) continue;
                if (cur != f.written) f.orig = cur;          // the game changed it (new config): that is the new stock value
                float m = mult[f.kind] * (boosted && f.kind != Brake ? boost : 1.0f);
                float want = restore ? f.orig : f.orig * m;
                if (cur != want) game::WriteAt(f.addr, want);
                f.written = want;
            }
        }
    }

    void Tick() override {
        if (!game::Session()) { drives.clear(); scannedFor = 0; return; }
        if (scannedFor != game::Session()) drives.clear();
        DropGone();
        if (scannedFor != game::Session() || GetTickCount64() - lastScan > 3000) {
            size_t before = drives.size();
            Rescan();
            if (drives.size() != before) Report();
        }
        boosting = boost > 1.0f && game::Seat() >= 0 && keys::Down(keys::Boost);
        Apply(false);
        if (keys::Pressed(keys::Unflip)) Unflip();
    }

    void Shutdown() override { if (game::Session()) { DropGone(); Apply(true); } }

    void Unflip() {
        int seat = game::Seat();
        if (seat < 0) { snprintf(note, sizeof note, T("get in a machine first")); ui::Toast("Get in a machine first"); return; }
        game::Vec3 p, c; float yaw = 0, pitch = 0;
        if (!game::MachinePos(seat, p)) return;
        game::Camera(c, yaw, pitch);
        float g; if (game::GroundHeight(p.x, p.z, g) && p.y < g + 1.5) p.y = g + 1.5;
        else p.y += 1.0;
        bool ok = game::Place(seat, p, yaw);
        snprintf(note, sizeof note, ok ? T("set back on its wheels") : T("could not move it"));
        ui::Toast(ok ? "Unflipped" : "Could not move it");
    }

    void Draw() override {
        if (!game::Session()) { ui::Hint("Load into a site to use this."); return; }
        int seat = game::Seat();
        char seatName[64] = "";
        if (seat >= 0) { char raw[64]; if (game::MachineName(seat, raw, sizeof raw)) tp::Pretty(raw, seatName, sizeof seatName); }
        auto it = seat >= 0 ? drives.find(size_t(seat)) : drives.end();
        if (seat < 0) ui::Hint("Applies to every machine. Get in one to see its numbers.");
        else if (it == drives.end()) ui::Hint("%s: no engine settings found for this one.", seatName);
        else {
            const Drive& d = it->second;
            float pw = 0, sp = 0;
            for (auto& f : d.fields) { if (f.kind == Power && f.orig > pw) pw = f.orig; if (f.kind == Speed) sp = f.orig; }
            ui::Strong("Driving: %s", seatName);
            char line[192];
            snprintf(line, sizeof line, "%.0f -> %.0f", pw, pw * mult[Power]); ui::Stat(d.geared ? "engine" : "rimpull", line);
            if (sp > 0) {
                snprintf(line, sizeof line, "%.0f -> %.0f %s", ui::Speed(sp), ui::Speed(sp * mult[Speed]), ui::SpeedUnit());
                ui::Stat("top speed", line);
            }
        }
        ui::Mult("Engine power", &mult[Power], 0.5f, 20.0f);
        ui::Mult("Top speed", &mult[Speed], 0.5f, 10.0f);
        ui::Mult("Brakes", &mult[Brake], 0.5f, 10.0f);
        char bl[192]; snprintf(bl, sizeof bl, T("Boost, hold %s###boost"), keys::Name(keys::Boost));
        ui::Slider(bl, &boost, 1, 10, boost > 1 ? "%.1f\xC3\x97" : "off");
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("Hold %s while driving for this much extra power and top speed."), keys::Name(keys::Boost));
        static const char* presets[] = { "Stock", "Fast \xC3\x97" "2", "Monster \xC3\x97" "5" };
        bool stock = mult[Power] == 1 && mult[Speed] == 1 && mult[Brake] == 1;
        bool fast = mult[Power] == 2 && mult[Speed] == 2 && mult[Brake] == 2;
        bool monster = mult[Power] == 5 && mult[Speed] == 4 && mult[Brake] == 4;
        int p = ui::Pick("Preset", presets, 3, stock ? 0 : fast ? 1 : monster ? 2 : -1);
        if (p == 0) { mult[Power] = mult[Speed] = mult[Brake] = 1; }
        if (p == 1) { mult[Power] = 2; mult[Speed] = 2; mult[Brake] = 2; }
        if (p == 2) { mult[Power] = 5; mult[Speed] = 4; mult[Brake] = 4; }
        ui::Hint("Power helps climbing, pushing and digging. Top speed raises the speed limit; on geared trucks the engine still needs the power to get there. %zu machines found.", drives.size());

        ui::Sub("Recovery");
        ImGui::BeginDisabled(seat < 0);
        char uf[192]; snprintf(uf, sizeof uf, T("Unflip this machine (%s)###unflip"), keys::Name(keys::Unflip));
        if (ui::Button(uf, ImVec2(-1, 0))) Unflip();
        ImGui::EndDisabled();
        if (note[0]) ui::Note("%s", note);
    }
};

REGISTER_FEATURE(Vehicle);
