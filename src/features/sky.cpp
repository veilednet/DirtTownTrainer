// Wind, snow cover and how dark the night is.
//   look settings at session + 0x253A8 (look.toml): snowfall.wind +0x2F0, wind_deg +0x2F4; rain.wind_m_s +0x354,
//   wind_deg +0x358; night.tint +0x6E8 (rgb), night.moonlight +0x6F4 (rgb)
//   snow cover: the game's own routine (dirttown.exe+0xC6B440: session, material number, metres), the one behind
//   its "snow 10 cm" button; the material is the one named "snow" in the site's list (session + 0x3090, 0x170 each).
//   removing snow: the game's weather tick (+0xC92E80) melts the cover in 2 mm steps while the air (+0x80C) is above
//   freezing, at air temperature x the site's melt rate (+0x828, m per hour per degree). "Remove snow" holds a warm
//   air temperature and a very high melt rate until nothing moves, then puts both back. Two counters move: the cover's
//   depth in steps (+0x22CBC), and the thaw's own count (+0x22CB8), one per 2 mm step. Snow already part of the ground
//   (left from an earlier snowfall, or a saved site) melts with the depth staying at 0: only the thaw count moves, up to
//   1000 steps (2 m) past the last snowfall.
#include "../feature.h"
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
    constexpr uintptr_t kLook = 0x253A8;
    constexpr uintptr_t kSnowWind = kLook + 0x2F0, kSnowDeg = kLook + 0x2F4, kRainWind = kLook + 0x354, kRainDeg = kLook + 0x358;
    constexpr uintptr_t kTint = kLook + 0x6E8, kMoon = kLook + 0x6F4;
    constexpr uintptr_t kMaterials = 0x3090, kMaterialSize = 0x170;
    constexpr uintptr_t kLaySnow = 0xC6B440;
    constexpr uintptr_t kPending = 0x800, kSnowfall = 0x804, kAir = 0x80C, kMeltRate = 0x828, kSnowSteps = 0x22CBC, kThaw = 0x22CB8;
    constexpr uintptr_t kRemote = 0x15134, kGuestFlag = 0x157EA;      // the game's own tick leaves the cover alone when either is set
    constexpr float kMeltFast = 40.0f, kMeltAir = 25.0f;              // about 30 cm of snow a second
    const unsigned char kLaySnowProlog[16] = { 0x48, 0x83, 0xEC, 0x68, 0xC5, 0xF8, 0x57, 0xC0, 0xC5, 0xF8, 0x2F, 0xC2, 0x49, 0x89, 0xC9, 0x73 };

    bool CallLaySnow(uintptr_t session, int material, float metres) {
        __try {
            reinterpret_cast<void (*)(uintptr_t, int, float)>(game::Exe() + kLaySnow)(session, material, metres);
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }
}

namespace sky { bool melting = false; }                               // Weather leaves the air alone while this is on

struct Sky : Feature {
    bool windMine = false; float windX = 1, windDeg = 40;      // strength multiplier, direction
    float night = 1;                                           // brightness multiplier
    uintptr_t seen = 0; bool have = false;
    float oSnowW = 0, oSnowD = 0, oRainW = 0, oRainD = 0, oTint[3] = {}, oMoon[3] = {};
    std::map<uintptr_t, float> wrote;                          // what we last wrote: found again as is, the originals stay
    char note[96] = "";
    float mRate = 0, mAir = 0, mFall = 0; int mSteps = 0, mThaw = 0, mThawFrom = 0; ULONGLONG mStart = 0, mMoved = 0;   // a melt in progress

    const char* Name() override { return "Wind, snow & night"; }
    const char* Page() override { return "Sky"; }
    const char* Tab() override { return "World"; }
    int Order() override { return 16; }
    bool Badge(char* b, size_t n) override {
        if (!windMine && night == 1) return false;
        snprintf(b, n, windMine && night != 1 ? "WIND+NIGHT" : windMine ? "WIND" : "NIGHT x%g", night);
        return true;
    }
    void Reset() override { windMine = false; night = 1; StopMelt(true); }
    void LoadSettings() override {
        windMine = settings::B("sky.wind", false); windX = settings::F("sky.windx", 1); windDeg = settings::F("sky.winddeg", 40);
        night = settings::F("sky.night", 1);
        if (!(windX >= 0 && windX <= 10) || !(windDeg >= 0 && windDeg <= 360)) { windMine = false; windX = 1; windDeg = 40; }
        if (!(night >= 1 && night <= 8)) night = 1;
    }
    void SaveSettings() override {
        settings::Set("sky.wind", windMine); settings::Set("sky.windx", windX); settings::Set("sky.winddeg", windDeg);
        settings::Set("sky.night", night);
    }

    static bool Ok(float v, float hi) { return std::isfinite(v) && v >= 0 && v <= hi; }
    void Put(uintptr_t off, float want) { float cur; if (game::Read(off, cur) && cur != want) game::Write(off, want); wrote[off] = want; }
    bool Orig(uintptr_t off, float& v, float before) {         // read an original; the value we wrote means the one noted before
        if (!game::Read(off, v)) return false;
        auto it = wrote.find(off);
        if (it != wrote.end() && it->second == v) v = before;
        return true;
    }

    void Apply(bool restore) {
        uintptr_t s = game::Session();
        if (s != seen) { seen = s; have = false; sky::melting = false; }
        if (!s) return;
        if (!have) {
            float sw, sd, rw, rd, t[3], mo[3];
            bool ok = Orig(kSnowWind, sw, oSnowW) && Orig(kSnowDeg, sd, oSnowD) && Orig(kRainWind, rw, oRainW) && Orig(kRainDeg, rd, oRainD)
                   && Ok(sw, 200) && Ok(rw, 200) && std::isfinite(sd) && std::isfinite(rd);
            for (int i = 0; ok && i < 3; ++i)
                ok = Orig(kTint + 4 * i, t[i], oTint[i]) && Orig(kMoon + 4 * i, mo[i], oMoon[i]) && Ok(t[i], 50) && Ok(mo[i], 50);
            if (!ok) return;
            oSnowW = sw; oSnowD = sd; oRainW = rw; oRainD = rd;
            for (int i = 0; i < 3; ++i) { oTint[i] = t[i]; oMoon[i] = mo[i]; }
            have = true;
            if (!windMine) windDeg = oRainD < 0 ? 0 : oRainD > 360 ? 360 : oRainD;
        }
        bool wind = windMine && !restore;
        Put(kSnowWind, wind ? oSnowW * windX : oSnowW); Put(kSnowDeg, wind ? windDeg : oSnowD);
        Put(kRainWind, wind ? oRainW * windX : oRainW); Put(kRainDeg, wind ? windDeg : oRainD);
        float k = restore ? 1.0f : night;
        for (int i = 0; i < 3; ++i) { Put(kTint + 4 * i, oTint[i] * k); Put(kMoon + 4 * i, oMoon[i] * k); }
    }
    bool MeltFigures(float& rate, float& air, float& fall, int& steps, int& thaw) {
        return game::Read(kMeltRate, rate) && game::Read(kAir, air) && game::Read(kSnowfall, fall) && game::Read(kSnowSteps, steps)
            && game::Read(kThaw, thaw) && Ok(rate, 100000) && std::isfinite(air) && air > -90 && air < 90 && Ok(fall, 1000)
            && steps > -100000 && steps < 100000 && thaw >= 0;
    }
    bool HostOnly() {
        int remote = 0; unsigned char guest = 0;
        return game::Read(kRemote, remote) && game::Read(kGuestFlag, guest) && (remote || guest);
    }
    void StartMelt() {
        if (sky::melting) return;
        if (HostOnly()) { snprintf(note, sizeof note, "the host decides the snow in multiplayer"); return; }
        if (!MeltFigures(mRate, mAir, mFall, mSteps, mThaw)) { snprintf(note, sizeof note, "this game version keeps its snow somewhere else"); return; }
        sky::melting = true; mThawFrom = mThaw; mStart = mMoved = GetTickCount64();
        snprintf(note, sizeof note, "melting the snow...");
    }
    void StopMelt(bool write) {
        if (!sky::melting) return;
        sky::melting = false;
        if (!write || game::Session() != seen) return;
        game::Write(kMeltRate, mRate); game::Write(kAir, mAir); game::Write(kSnowfall, mFall);
    }
    void MeltTick() {
        if (!sky::melting) return;
        float rate, air, fall; int steps, thaw;
        if (game::Session() != seen || !MeltFigures(rate, air, fall, steps, thaw)) { sky::melting = false; return; }
        ULONGLONG now = GetTickCount64();
        if (steps != mSteps || thaw != mThaw) { mSteps = steps; mThaw = thaw; mMoved = now; }
        if (now - mMoved > 2000 || now - mStart > 90000) {     // the thaw stopped: nothing left (or it is taking far too long)
            StopMelt(true);
            if (mThaw != mThawFrom) snprintf(note, sizeof note, "snow melted (the thaw went through %.0f cm)", (mThaw - mThawFrom) * 0.2);
            else snprintf(note, sizeof note, "no snow left to melt here");
            return;
        }
        Put(kMeltRate, kMeltFast); Put(kSnowfall, 0.0f); Put(kPending, 0.0f);
        if (air < kMeltAir) game::Write(kAir, kMeltAir);
    }
    void Tick() override { Apply(false); MeltTick(); }
    void Shutdown() override { StopMelt(true); Apply(true); }

    int SnowMaterial() {
        uintptr_t b = 0, e = 0;
        if (!game::Read(kMaterials, b) || !game::Read(kMaterials + 8, e) || !b || e < b || (e - b) % kMaterialSize || (e - b) / kMaterialSize > 256) return -1;
        for (uintptr_t i = 0; i < (e - b) / kMaterialSize; ++i) {
            uintptr_t p = 0; size_t len = 0; char name[5] = "";
            if (game::ReadAt(b + i * kMaterialSize, p) && game::ReadAt(b + i * kMaterialSize + 8, len) && len == 4
                && game::CopyIn(p, name, 4) && !memcmp(name, "snow", 4)) return int(i);
        }
        return -1;
    }

    void Draw() override {
        if (!game::Session()) { ui::Hint("Load into a site to use this."); return; }
        if (!have) { ui::Warn("This game version keeps its look settings somewhere else."); return; }

        ui::Sub("Wind on rain and snow");
        ui::Toggle("Set the wind myself", &windMine);
        if (ui::Slider("Strength", &windX, 0, 8, "%.1f\xC3\x97")) windMine = true;
        if (ui::Slider("Blowing towards", &windDeg, 0, 360, "%.0f\xC2\xB0")) windMine = true;
        ui::Hint("How far rain and snow are blown sideways as they fall, and which way (rain at %.1f m/s now).", windMine ? oRainW * windX : oRainW);

        ui::Sub("Night");
        ui::Slider("Night brightness", &night, 1, 8, "%.1f\xC3\x97");
        static const char* nl[] = { "Game's", "\xC3\x97" "2", "\xC3\x97" "4", "\xC3\x97" "8" };
        static const float nv[] = { 1, 2, 4, 8 };
        int ns = -1; for (int i = 0; i < 4; ++i) if (night == nv[i]) ns = i;
        int np = ui::Pick("Set", nl, 4, ns);
        if (np >= 0) night = nv[np];
        ui::Hint("Brightens the moonlight and the night's own light, so you can work after dark.");

        ui::Sub("Snow cover");
        int snow = SnowMaterial();
        ImGui::BeginDisabled(snow < 0);
        static const char* sl[] = { "10 cm", "30 cm", "1 m" };
        static const float sv[] = { 0.1f, 0.3f, 1.0f };
        int sp = ui::Pick("Lay snow now", sl, 3);
        ImGui::EndDisabled();
        if (sp >= 0) {
            if (!game::Prolog(kLaySnow, kLaySnowProlog) || !game::OnMainThread()) snprintf(note, sizeof note, "the game's snow routine has moved in this version");
            else if (!CallLaySnow(game::Session(), snow, sv[sp])) snprintf(note, sizeof note, "the game refused the snow");
            else snprintf(note, sizeof note, "asked the game for %s of snow over the site", sl[sp]);
        }
        ImGui::BeginDisabled(sky::melting);
        ui::Row("Remove the snow", ui::ButtonWidth("Melt it all"));
        if (ui::Button("Melt it all")) StartMelt();
        ImGui::EndDisabled();
        if (snow < 0) ui::Hint("This site has no snow material, so the game cannot lay any here.");
        else ui::Hint("Melting uses the game's own thaw, sped up: the cover goes in a few seconds. If it is still snowing and "
                      "freezing afterwards, new snow settles again (World, Weather).");
        if (note[0]) ui::Note("%s", note);
    }
};

REGISTER_FEATURE(Sky);
