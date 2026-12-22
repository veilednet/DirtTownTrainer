// Blasting: the belt's drill and dynamite. The game reads rock.toml into the session (offsets of the public
// build; build.h has where each build keeps the two blocks, and the blast fields that moved in staging):
//   [belt]  session + 0x1133C: reach, depth, drill_s, soft_speed, pick_radius, fire_s, safe_m, int max_charges, wet_m
//   [blast] session + 0x5988:  radius +0, throw_speed +4, crater_radius +0x34, crater_depth +0x38, launch_max +0x54,
//                              spray_up +0x60, spray_out +0x64, soil_radius +0x6C, soil_depth +0x70,
//                              rock_soil_radius +0x78, rock_soil_depth +0x7C
// and avatar.toml [explosives] into the walker's config: +0x398 push_s, the seconds until the charge is in, and
//   +0x3AC / +0x3B0 the lengths of the raise and place animations (0.63 s, 1.63 s; 0.2.0 has them 8 bytes later,
//   build.h a_push_s, a_raise_len, a_place_len). You stand still until the place
//   animation's length has passed, so "instant" shortens all three.
// Only these numbers are changed; the game's own code does the drilling, loading and firing.
#include "../feature.h"
#include "../lang.h"
#include "../game.h"
#include "../settings.h"
#include "../ui.h"
#include "imgui.h"
#include <cmath>
#include <cstdio>

namespace {
    // in the avatar config (where depends on the build)
    uintptr_t PushS() { return game::B().a_push_s - game::AvatarBack(); }
    uintptr_t RaiseLen() { return game::B().a_raise_len - game::AvatarBack(); }
    uintptr_t PlaceLen() { return game::B().a_place_len - game::AvatarBack(); }
    constexpr int kUnlimited = 100000;
    constexpr float kTick = 1.0f / 60.0f, kPushFast = 0.02f, kClipFast = 0.05f;

    enum { Reach, Depth, DrillS, FireS, SafeM, Radius, CraterR, CraterD, SoilR, SoilD, RockSoilR, RockSoilD,
           Throw, LaunchMax, SprayUp, SprayOut, NFields };
    // where each figure is: the belt and blast blocks, and the blast block's fields, depend on the game's build (build.h)
    uintptr_t Off(int f) {
        const game::Build& L = game::B();
        const uintptr_t belt = L.belt, blast = game::Blast();
        if (!blast && f != Reach && f != Depth && f != DrillS && f != FireS && f != SafeM) return 0;   // blast block not found
        switch (f) {
        case Reach: return belt + 0x00;
        case Depth: return belt + 0x04;
        case DrillS: return belt + 0x08;
        case FireS: return belt + 0x14;
        case SafeM: return belt + 0x18;
        case Radius: return blast + 0x00;
        case Throw: return blast + 0x04;
        case CraterR: return blast + L.blast_crater;
        case CraterD: return blast + L.blast_crater + 4;
        case LaunchMax: return blast + L.blast_launch;
        case SprayUp: return blast + L.blast_spray;
        case SprayOut: return blast + L.blast_spray + 4;
        case SoilR: return blast + L.blast_soil;
        case SoilD: return blast + L.blast_soil + 4;
        case RockSoilR: return blast + L.blast_rock_soil;
        default: return blast + L.blast_rock_soil + 4;    // RockSoilD
        }
    }
    uintptr_t MaxCharges() { return game::B().belt + 0x1C; }
}

struct Blasting : Feature {
    bool unlimited = false, instant = false, fast = false, noDelay = false, noSafe = false;
    float speed = 10.0f;                                       // drill: times faster
    float reach = 1, depth = 1, size = 1, toss = 1;            // multipliers
    uintptr_t seen = 0, cfg = 0;                               // the session / avatar config the originals are from
    int origMax = 3; float orig[NFields] = {}, origPush = 0.9f, origRaise = 0.63f, origPlace = 1.63f;
    bool have = false, havePush = false;
    int wroteMax = 0; float wrote[NFields] = {}, wrotePush[3] = {}; bool wroteSet = false, wrotePushSet = false;   // what we last wrote

    const char* Name() override { return "Drill & dynamite"; }
    const char* Page() override { return "Blasting"; }
    const char* Tab() override { return "World"; }
    int Order() override { return 18; }
    bool Any() { return unlimited || instant || fast || noDelay || noSafe || reach != 1 || depth != 1 || size != 1 || toss != 1; }
    bool Badge(char* b, size_t n) override {
        if (!Any()) return false;
        bool only = fast && !unlimited && !instant && !noDelay && !noSafe && reach == 1 && depth == 1 && size == 1 && toss == 1;
        if (only) snprintf(b, n, T("DRILL x%.0f"), speed); else snprintf(b, n, T("BLAST+"));
        return true;
    }
    void Reset() override { unlimited = instant = fast = noDelay = noSafe = false; reach = depth = size = toss = 1; }
    void LoadSettings() override {
        unlimited = settings::B("blast.unlimited", false); instant = settings::B("blast.instant", false);
        fast = settings::B("blast.fast", false); speed = settings::F("blast.speed", 10.0f);
        noDelay = settings::B("blast.nodelay", false); noSafe = settings::B("blast.nosafe", false);
        reach = settings::F("blast.reach", 1); depth = settings::F("blast.depth", 1);
        size = settings::F("blast.size", 1); toss = settings::F("blast.throw", 1);
        if (!(speed >= 1.0f && speed <= 1200.0f)) speed = 10.0f;
        for (float* m : { &reach, &depth, &size, &toss }) if (!(*m >= 0.25f && *m <= 8.0f)) *m = 1;
    }
    void SaveSettings() override {
        settings::Set("blast.unlimited", unlimited); settings::Set("blast.instant", instant);
        settings::Set("blast.fast", fast); settings::Set("blast.speed", speed);
        settings::Set("blast.nodelay", noDelay); settings::Set("blast.nosafe", noSafe);
        settings::Set("blast.reach", reach); settings::Set("blast.depth", depth);
        settings::Set("blast.size", size); settings::Set("blast.throw", toss);
    }

    uintptr_t Config() {
        uintptr_t w = game::Walker(), c = 0;
        return w && game::ReadAt(w + game::B().w_config, c) ? c : 0;
    }

    float Want(int f, bool restore) {
        float o = orig[f];
        if (restore) return o;
        switch (f) {
        case Reach: return o * reach;
        case Depth: return o * depth;
        case DrillS: { float d = fast ? o / speed : o; return d < kTick ? kTick : d; }
        case FireS: return noDelay ? (o < 0.03f ? o : 0.03f) : o;
        case SafeM: return noSafe ? 0.0f : o;
        case Throw: case LaunchMax: case SprayUp: case SprayOut: return o * toss;
        default: return o * size;
        }
    }

    void Apply(bool restore) {
        uintptr_t s = game::Session();
        if (s != seen) { seen = s; have = false; cfg = 0; havePush = false; }
        if (!s) return;
        // Read this site's own figures before anything is changed. A figure that still holds exactly what we wrote
        // (the site was lost for a moment and found again) keeps the original noted before, so nothing compounds.
        if (!have) {
            int m; float v[NFields]; bool ok = game::Read(MaxCharges(), m);
            if (ok && wroteSet && m == wroteMax) m = origMax;
            ok = ok && m >= 0 && m <= 1000;
            for (int f = 0; ok && f < NFields; ++f) {
                ok = game::Read(Off(f), v[f]);
                if (ok && wroteSet && v[f] == wrote[f]) v[f] = orig[f];
                ok = ok && std::isfinite(v[f]) && v[f] >= 0 && v[f] <= 100000;
            }
            ok = ok && v[DrillS] >= 0.5f && v[DrillS] <= 600.0f && v[Depth] > 0.05f && v[Reach] > 0.05f;
            if (ok) { origMax = m; for (int f = 0; f < NFields; ++f) orig[f] = v[f]; have = true; }
        }
        if (have) {
            int wantMax = !restore && unlimited ? kUnlimited : origMax, m;
            if (game::Read(MaxCharges(), m) && m != wantMax) game::Write(MaxCharges(), wantMax);
            wroteMax = wantMax;
            for (int f = 0; f < NFields; ++f) {
                float want = Want(f, restore), cur;
                if (game::Read(Off(f), cur) && cur != want) game::Write(Off(f), want);
                wrote[f] = want;
            }
            wroteSet = true;
        }
        uintptr_t c = Config();
        if (c != cfg) { cfg = c; havePush = false; }
        if (c && !havePush) {
            float p, r, l;
            bool ok = game::ReadAt(c + PushS(), p) && game::ReadAt(c + RaiseLen(), r) && game::ReadAt(c + PlaceLen(), l);
            if (ok && wrotePushSet) {
                if (p == wrotePush[0]) p = origPush;
                if (r == wrotePush[1]) r = origRaise;
                if (l == wrotePush[2]) l = origPlace;
            }
            if (ok && std::isfinite(p) && p >= 0.1f && p <= 30.0f && std::isfinite(r) && r >= 0.1f && r <= 30.0f
                && std::isfinite(l) && l >= 0.1f && l <= 30.0f) { origPush = p; origRaise = r; origPlace = l; havePush = true; }
        }
        if (c && havePush) {
            bool on = !restore && instant;
            const float want[3] = { on ? kPushFast : origPush, on ? kClipFast : origRaise, on ? kClipFast : origPlace };
            const uintptr_t at[3] = { PushS(), RaiseLen(), PlaceLen() };
            for (int i = 0; i < 3; ++i) {
                float p;
                if (game::ReadAt(c + at[i], p) && p != want[i]) game::WriteAt(c + at[i], want[i]);
                wrotePush[i] = want[i];
            }
            wrotePushSet = true;
        }
    }

    void Tick() override { if (!game::Guest()) Apply(false); }
    void Shutdown() override { Apply(true); }

    void Draw() override {
        if (!game::Session()) { ui::Hint("Load into a site to use this."); return; }
        if (game::Guest()) { ui::Hint("In multiplayer the host's game decides this: it is off while you are a guest."); return; }
        if (!have) { ui::Warn("This game version keeps its belt settings somewhere else."); return; }
        char hint[256];
        snprintf(hint, sizeof hint, T("The game lets %d charges stand at once."), origMax);
        ui::Toggle("Unlimited dynamite", &unlimited, hint);
        ImGui::BeginDisabled(!havePush);
        snprintf(hint, sizeof hint, T("A charge is in its hole at once and you can move again, instead of after %.1f s."), origPlace);
        ui::Toggle("Load charges instantly", &instant, hint);
        ImGui::EndDisabled();
        snprintf(hint, sizeof hint, T("The detonator fires at once instead of after %.1f s."), orig[FireS]);
        ui::Toggle("Fire without delay", &noDelay, hint);
        snprintf(hint, sizeof hint, T("The game's safety distance to the charges is %.0f m; this makes it 0."), orig[SafeM]);
        ui::Toggle("No safety distance", &noSafe, hint);

        ui::Sub("Drill");
        ui::Toggle("Faster drill", &fast);
        if (ui::Slider("Drill speed", &speed, 1, 1200, "%.0f\xC3\x97", true)) fast = true;
        static const char* labels[] = { "\xC3\x97" "2", "\xC3\x97" "5", "\xC3\x97" "20", "\xC3\x97" "100", "Instant" };
        static const float values[] = { 2, 5, 20, 100, 1200 };
        int sel = -1; if (fast) for (int i = 0; i < 5; ++i) if (speed == values[i]) sel = i;
        int p = ui::Pick("Set", labels, 5, sel);
        if (p >= 0) { speed = values[p]; fast = true; }
        ui::Mult("Hole depth", &depth, 1.0f, 4.0f);
        ui::Mult("Drill reach", &reach, 1.0f, 4.0f);
        float secs = Want(DrillS, false);
        ui::Hint("Holes go to %.1f m, drilled from up to %.1f m away; a full one takes %.*f s (the game's own: %.0f s).",
                 orig[Depth] * depth, orig[Reach] * reach, secs >= 1 ? 1 : 2, secs, orig[DrillS]);

        ui::Sub("Blast");
        ui::Mult("Blast size", &size, 0.5f, 4.0f);
        ui::Mult("Throw", &toss, 0.5f, 4.0f);
        ui::Hint("Size widens what a charge breaks and the crater it leaves (%.1f m now). Throw is how hard the pieces fly. "
                 "Big blasts with many charges can slow the game for a moment.", orig[Radius] * size);
    }
};

REGISTER_FEATURE(Blasting);
