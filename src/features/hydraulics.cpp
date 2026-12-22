// Hydraulics: arm, bucket, blade, bed and hook speed and strength for every machine that has them.
// The machine tomls give each class's stock rates (rad/s or m/s) and forces (N, Nm). The live
// copies sit in structs hanging off the machine object; they are found by those exact stock
// values: a struct counts when it holds at least two of them, one a force, and a rate only counts
// within 0x100 bytes of a force. Verified on excavator, large loader, dozer, hooklift and hauler.
#include "teleport.h"
#include "held.h"
#include "../feature.h"
#include "../lang.h"
#include "../paths.h"
#include "../settings.h"
#include "../ui.h"
#include "imgui.h"
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <map>
#include <set>
#include <vector>

namespace {
    struct Spec { const char* type; std::vector<float> rates, forces; };
    // rates (and pump power, which caps how fast the rams move) scale with Speed; forces and torques with Strength
    const Spec kSpecs[] = {
        { "excavator", { 0.269f, 0.448f, 1.005f, 161000.0f, 0.67625f, 0.9f, 0.375f, 0.6f, 1.5f },
                       { 373957.5f, 131440, 97648, 191700, 61000, 43290, 86580, 23080, 17320 } },
        { "large_loader", { 0.395f, 0.94f, 0.6f }, { 278600, 23600, 343700 } },
        { "medium_loader", { 0.2925f, 0.94f, 0.6f, 0.8f, 0.15f }, { 130000, 17000, 160400, 150000, 20000 } },
        { "dozer", { 0.5f, 0.4f }, { 180000, 5000, 140000, 120000 } },
        { "hauler", { 0.25f }, { 300000 } },
        { "hooklift", { 0.25f, 0.15f, 0.4f }, { 900000, 200000 } },
        { "tractor", { 0.12f }, { 35000, 15000, 300000, 150000, 20000, 55000, 10000 } },
        { "bandvagn", { 0.8f }, { 35000 } },
        { "truck", { 0.24f, 1.35f }, { 73000 } },                       // the pickup's winch: rated pull, haul-in and pay-out speed
    };

    const Spec* SpecFor(const char* name) {
        if (!strncmp(name, "delivered_", 10)) name += 10;
        const Spec* best = nullptr;
        for (auto& s : kSpecs)
            if (!strncmp(name, s.type, strlen(s.type)) && (!best || strlen(s.type) > strlen(best->type))) best = &s;
        return best;
    }

    bool Plaus(uintptr_t p) { return p > 0x10000 && p < 0x7FFFFFFFFFFF && p % 8 == 0; }

    size_t ReadSome(uintptr_t at, void* out, size_t n) {
        MEMORY_BASIC_INFORMATION mbi;
        size_t done = 0;
        while (done < n) {
            if (!VirtualQuery(reinterpret_cast<void*>(at + done), &mbi, sizeof mbi) || mbi.State != MEM_COMMIT ||
                (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mbi.Protect & (PAGE_READWRITE | PAGE_READONLY | PAGE_EXECUTE_READWRITE)))
                break;
            uintptr_t end = reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize;
            size_t chunk = end - (at + done);
            if (chunk > n - done) chunk = n - done;
            if (!game::CopyIn(at + done, static_cast<char*>(out) + done, chunk)) break;
            done += chunk;
        }
        return done;
    }

    enum Kind { Rate, Force };
    struct Field { uintptr_t addr; float orig, written; Kind kind; uintptr_t base; };   // base: the struct it is in
    // one machine's settings, and where the machine points at the structs they are in (vt: its vtable when found)
    struct Found { uintptr_t machine = 0, vt = 0; std::vector<held::Slot> slots; std::vector<Field> fields; };
    struct Tried { uintptr_t machine, vt; };

    bool ReadPtr(uintptr_t a, uintptr_t& v) { return game::ReadAt(a, v); }
    uintptr_t Vt(uintptr_t m) { uintptr_t v = 0; game::ReadAt(m, v); return v; }
}

struct Hydraulics : Feature {
    float mult[2] = { 1, 1 };
    std::map<size_t, Found> found;                   // by machine number
    std::set<uintptr_t> claimed;                     // every address we write, across machines
    std::map<size_t, Tried> tried;                   // machines scanned (found or not), and which machine was in the slot
    ULONGLONG lastScan = 0;
    uintptr_t scannedFor = 0;

    const char* Name() override { return "Arms & hydraulics"; }
    const char* Page() override { return "Arms"; }
    const char* Tab() override { return "Vehicle"; }
    int Order() override { return 20; }

    bool Badge(char* b, size_t n) override {
        if (mult[Rate] == 1 && mult[Force] == 1) return false;
        snprintf(b, n, T("HYDRAULICS x%g"), mult[Rate] > mult[Force] ? mult[Rate] : mult[Force]);
        return true;
    }
    void Reset() override { mult[Rate] = mult[Force] = 1; }
    void LoadSettings() override { mult[Rate] = settings::F("hyd.speed", 1, 0.5f, 8.0f); mult[Force] = settings::F("hyd.force", 1, 0.5f, 10.0f); }
    void SaveSettings() override { settings::Set("hyd.speed", mult[Rate]); settings::Set("hyd.force", mult[Force]); }

    void ScanMachine(size_t i, const Spec& sp) {
        uintptr_t m = game::Machine(i);
        if (!m) return;
        static thread_local std::vector<unsigned char> obj(game::B().machine_end + 0xE0), win(0x2000);
        size_t got = ReadSome(m, obj.data(), obj.size());
        std::map<uintptr_t, std::vector<held::Slot>> ptrs;   // struct start -> where in the machine it is pointed at
        for (size_t o = 0; o + 8 <= got; o += 8) {
            uintptr_t p; memcpy(&p, &obj[o], 8);
            if (Plaus(p)) ptrs[p & ~uintptr_t(15)].push_back({ m + o, p, p & ~uintptr_t(15) });
        }
        std::vector<Field> fields;
        std::vector<held::Slot> slots;
        for (auto& [p, at] : ptrs) {
            size_t n = ReadSome(p, win.data(), win.size()) / 4 * 4;
            if (n < 64) continue;
            const float* f = reinterpret_cast<const float*>(win.data());
            std::vector<size_t> forceAt;
            std::set<float> distinct;
            for (size_t k = 0; k < n / 4; ++k)
                for (float v : sp.forces) if (f[k] == v) { forceAt.push_back(k); distinct.insert(v); }
            if (forceAt.empty()) continue;
            // the struct can hold the config more than once (the excavator keeps two copies): a
            // rate may match as often as the spec lists it times that, keeping the ones closest to a force
            size_t copies = 1;
            for (float v : sp.forces) {
                size_t c = 0;
                for (size_t a : forceAt) if (f[a] == v) ++c;
                if (c > copies) copies = c;
            }
            std::vector<size_t> rateAt;
            std::set<float> doneRate;
            for (float v : sp.rates) {
                if (!doneRate.insert(v).second) continue;
                size_t allowed = 0;
                for (float w : sp.rates) if (w == v) allowed += copies;
                std::vector<std::pair<size_t, size_t>> cand;          // (distance to nearest force, index)
                for (size_t k = 0; k < n / 4; ++k) {
                    if (f[k] != v) continue;
                    size_t best = ~size_t(0);
                    for (size_t a : forceAt) { size_t d = (k > a ? k - a : a - k) * 4; if (d < best) best = d; }
                    if (best <= 0x100) cand.push_back({ best, k });
                }
                std::sort(cand.begin(), cand.end());
                for (size_t j = 0; j < cand.size() && j < allowed; ++j) { rateAt.push_back(cand[j].second); distinct.insert(v); }
            }
            if (distinct.size() < 2) continue;
            size_t had = fields.size();
            for (size_t k : forceAt) if (claimed.insert(p + k * 4).second) fields.push_back({ p + k * 4, f[k], f[k], Force, p });
            for (size_t k : rateAt) if (claimed.insert(p + k * 4).second) fields.push_back({ p + k * 4, f[k], f[k], Rate, p });
            if (fields.size() > had) slots.insert(slots.end(), at.begin(), at.end());
        }
        if (fields.empty()) return;
        Found e; e.machine = m; e.vt = Vt(m); e.slots = std::move(slots); e.fields = std::move(fields);
        found[i] = std::move(e);
    }

    void Rescan() {
        lastScan = GetTickCount64();
        size_t n = game::MachineCount();
        for (size_t i = 0; i < n; ++i) {
            uintptr_t m = game::Machine(i);
            if (!m) continue;
            auto t = tried.find(i);                        // a slot is scanned again once another machine is in it
            if (t != tried.end() && t->second.machine == m && t->second.vt == Vt(m)) continue;
            char cls[64];                                  // the game's class name; the machine's own name as a fallback
            if (!game::MachineClass(i, cls, sizeof cls) && !game::MachineName(i, cls, sizeof cls)) continue;
            tried[i] = { m, Vt(m) };
            if (const Spec* sp = SpecFor(cls)) ScanMachine(i, *sp);
        }
    }

    // still the machine and the structs it was found with: the same object in its slot of the game's list, and
    // every struct we write still hangs off it. Anything else is freed or reused memory and is not written.
    bool Held(const Found& e, uintptr_t now) {
        if (!now || now != e.machine || Vt(now) != e.vt) return false;
        for (auto& f : e.fields) if (!held::holds(e.slots, f.base, ReadPtr)) return false;
        return true;
    }

    // its fields go back to stock only while a machine in the game's list still holds their struct (it was not freed
    // with the machine) and they still hold what we wrote; then they are dropped and the slot is scanned again
    std::map<size_t, Found>::iterator Drop(std::map<size_t, Found>::iterator it) {
        std::vector<uintptr_t> live, yes, no;          // the game's list now; structs found in use / not in use
        for (size_t i = 0, n = game::MachineCount(); i < n; ++i) if (uintptr_t m = game::Machine(i)) live.push_back(m);
        for (auto& f : it->second.fields) {
            bool alive;
            if (std::find(yes.begin(), yes.end(), f.base) != yes.end()) alive = true;
            else if (std::find(no.begin(), no.end(), f.base) != no.end()) alive = false;
            else {
                alive = held::referenced(it->second.slots, f.base, live, game::B().machine_end + 0xE0, ReadPtr);
                (alive ? yes : no).push_back(f.base);
            }
            float v; if (alive && game::ReadAt(f.addr, v) && v == f.written) game::WriteAt(f.addr, f.orig);
            claimed.erase(f.addr);
        }
        tried.erase(it->first);
        return found.erase(it);
    }

    void Report() {
        FILE* fp = nullptr;
        if (_wfopen_s(&fp, paths::Temp(L"dt_hydraulics.txt").c_str(), L"w") || !fp) return;
        for (auto& [i, e] : found) {
            char name[64] = "?"; game::MachineName(i, name, sizeof name);
            fprintf(fp, "%zu %s:", i, name);
            for (auto& f : e.fields) fprintf(fp, " %s=%g", f.kind == Rate ? "rate" : "force", f.orig);
            fputc('\n', fp);
        }
        fclose(fp);
    }

    void Apply(bool restore) {
        for (auto it = found.begin(); it != found.end();) {
            bool gone = false;
            for (auto& f : it->second.fields) {
                float cur;
                if (!game::ReadAt(f.addr, cur)) continue;
                if (cur != f.written) {                            // reloaded by the game: new stock value,
                    if (!held::plausible(cur, f.orig)) { gone = true; break; }   // unless it is no setting at all any more
                    f.orig = cur;
                }
                float want = restore ? f.orig : f.orig * mult[f.kind];
                if (cur != want) game::WriteAt(f.addr, want);
                f.written = want;
            }
            it = gone ? Drop(it) : std::next(it);
        }
    }

    void Forget() { found.clear(); claimed.clear(); tried.clear(); }

    // a machine number can be reused for a newly bought machine, or empty when one is sold, and the game can put a
    // new machine at the old one's address: those are dropped before anything else is written to them
    void DropGone() {
        for (auto it = found.begin(); it != found.end();)
            it = Held(it->second, game::Machine(it->first)) ? std::next(it) : Drop(it);
    }

    void Tick() override {
        if (!game::Session()) { Forget(); scannedFor = 0; return; }
        if (scannedFor != game::Session()) { Forget(); scannedFor = game::Session(); lastScan = 0; }
        DropGone();
        if (GetTickCount64() - lastScan > 3000) {
            size_t before = found.size();
            Rescan();
            if (found.size() != before) Report();
        }
        Apply(false);
    }

    void Shutdown() override { if (game::Session()) { DropGone(); Apply(true); } }

    void Draw() override {
        if (!game::Session()) { ui::Hint("Load into a site to use this."); return; }
        int seat = game::Seat();
        if (seat >= 0) {
            char raw[64] = "", name[64] = "";
            game::MachineName(seat, raw, sizeof raw); tp::Pretty(raw, name, sizeof name);
            if (found.count(size_t(seat))) ui::Hint("%s: %zu hydraulic settings found.", name, found[size_t(seat)].fields.size());
            else ui::Hint("%s has no arm or bed this card knows.", name);
        } else {
            ui::Hint("Excavator, loaders, dozer blade, hooklift, hauler bed and the pickup's winch. %zu machines found on this site.", found.size());
        }
        ui::Mult("Arm speed", &mult[Rate], 0.5f, 8.0f);
        ui::Mult("Arm strength", &mult[Force], 0.5f, 10.0f);
        static const char* presets[] = { "Stock", "Quick \xC3\x97" "2", "Beast \xC3\x97" "4" };
        bool stock = mult[Rate] == 1 && mult[Force] == 1, quick = mult[Rate] == 2 && mult[Force] == 2, beast = mult[Rate] == 4 && mult[Force] == 5;
        int p = ui::Pick("Preset", presets, 3, stock ? 0 : quick ? 1 : beast ? 2 : -1);
        if (p == 0) mult[Rate] = mult[Force] = 1;
        if (p == 1) { mult[Rate] = 2; mult[Force] = 2; }
        if (p == 2) { mult[Rate] = 4; mult[Force] = 5; }
        ui::Hint("Speed moves the boom, stick, bucket, blade and bed faster. Strength lets them lift and push more.");
    }
};

REGISTER_FEATURE(Hydraulics);
