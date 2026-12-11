// Hydraulics: arm, bucket, blade, bed and hook speed and strength for every machine that has them.
// The machine tomls give each class's stock rates (rad/s or m/s) and forces (N, Nm). The live
// copies sit in structs hanging off the machine object; they are found by those exact stock
// values: a struct counts when it holds at least two of them, one a force, and a rate only counts
// within 0x100 bytes of a force. Verified on excavator, large loader, dozer, hooklift and hauler.
#include "teleport.h"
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
    struct Field { uintptr_t addr; float orig, written; Kind kind; uintptr_t machine; };
}

struct Hydraulics : Feature {
    float mult[2] = { 1, 1 };
    std::map<size_t, std::vector<Field>> found;     // by machine number
    std::set<uintptr_t> claimed;                     // every address we write, across machines
    std::set<size_t> tried;                          // machines scanned (found or not)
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
        static thread_local std::vector<unsigned char> obj(0x1400), win(0x2000);   // 0x1400: 48a7 moved machine fields +0x200
        size_t got = ReadSome(m, obj.data(), obj.size());
        std::set<uintptr_t> ptrs;
        for (size_t o = 0; o + 8 <= got; o += 8) {
            uintptr_t p; memcpy(&p, &obj[o], 8);
            if (Plaus(p)) ptrs.insert(p & ~uintptr_t(15));
        }
        std::vector<Field> fields;
        for (uintptr_t p : ptrs) {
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
            for (size_t k : forceAt) if (claimed.insert(p + k * 4).second) fields.push_back({ p + k * 4, f[k], f[k], Force, m });
            for (size_t k : rateAt) if (claimed.insert(p + k * 4).second) fields.push_back({ p + k * 4, f[k], f[k], Rate, m });
        }
        if (!fields.empty()) found[i] = std::move(fields);
    }

    void Rescan() {
        lastScan = GetTickCount64();
        size_t n = game::MachineCount();
        for (size_t i = 0; i < n; ++i) {
            if (tried.count(i) || !game::Machine(i)) continue;
            char cls[64];                                  // the game's class name; the machine's own name as a fallback
            if (!game::MachineClass(i, cls, sizeof cls) && !game::MachineName(i, cls, sizeof cls)) continue;
            tried.insert(i);
            if (const Spec* sp = SpecFor(cls)) ScanMachine(i, *sp);
        }
    }

    void Report() {
        FILE* fp = nullptr;
        if (_wfopen_s(&fp, paths::Temp(L"dt_hydraulics.txt").c_str(), L"w") || !fp) return;
        for (auto& [i, fs] : found) {
            char name[64] = "?"; game::MachineName(i, name, sizeof name);
            fprintf(fp, "%zu %s:", i, name);
            for (auto& f : fs) fprintf(fp, " %s=%g", f.kind == Rate ? "rate" : "force", f.orig);
            fputc('\n', fp);
        }
        fclose(fp);
    }

    void Apply(bool restore) {
        for (auto& [i, fs] : found)
            for (auto& f : fs) {
                float cur;
                if (!game::ReadAt(f.addr, cur)) continue;
                if (cur != f.written) f.orig = cur;                // reloaded by the game: new stock value
                float want = restore ? f.orig : f.orig * mult[f.kind];
                if (cur != want) game::WriteAt(f.addr, want);
                f.written = want;
            }
    }

    void Forget() { found.clear(); claimed.clear(); tried.clear(); }

    // a machine number can be reused for a newly bought machine, or empty when one is sold: its fields go back
    // to stock while they still hold what we wrote, and are dropped before anything else is written to them
    void DropGone() {
        for (auto it = found.begin(); it != found.end();) {
            if (!it->second.empty() && game::Machine(it->first) == it->second[0].machine) { ++it; continue; }
            for (auto& f : it->second) {
                float v; if (game::ReadAt(f.addr, v) && v == f.written) game::WriteAt(f.addr, f.orig);
                claimed.erase(f.addr);
            }
            tried.erase(it->first); it = found.erase(it);
        }
    }

    void Tick() override {
        if (!game::Session()) { Forget(); scannedFor = 0; return; }
        if (scannedFor != game::Session()) { Forget(); scannedFor = game::Session(); lastScan = 0; }
        DropGone();
        if (GetTickCount64() - lastScan > 3000) {
            for (size_t i : std::set<size_t>(tried)) if (!found.count(i) && !game::Machine(i)) tried.erase(i);   // empty slots: scan again when refilled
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
            if (found.count(size_t(seat))) ui::Hint("%s: %zu hydraulic settings found.", name, found[size_t(seat)].size());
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
