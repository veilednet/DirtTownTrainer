// Wind, snow cover and how dark the night is.
// Offsets below are the public build's; build.h has where each build keeps them.
//   look settings at session + 0x253A8 (look.toml): snowfall.wind +0x2F0, wind_deg +0x2F4; rain.wind_m_s +0x354,
//   wind_deg +0x358; night.tint +0x6E8 (rgb), night.moonlight +0x6F4 (rgb)
//   snow cover: the game's own routine (dirttown.exe+0xC6B440: session, material number, metres), the one behind
//   its "snow 10 cm" button; the material is the one named "snow" in the site's list (session + 0x3090, 0x170 each).
//   where the snow lies: in the ground's own cells. The ground (session + 0x3830) is a grid of 0.25 m columns
//   (+0x9C wide, +0xA0 deep, in blocks of 32 x 32, +0xA4 blocks a row). Each column's cell is 32 bytes: +0x0C four
//   material bytes (low 5 bits: the material's number), +0x10 four float thicknesses, bottom layer first. Laid snow
//   is a layer of the "snow" material on top. Columns with overhangs have more cells, one per level, in the block's
//   list (+0x1F8, 24 bytes a block: u32 chunk numbers) of the voxel pool (+0x230, chunk << 10 | column in block).
//   The game's own routines: +0x71F470 (ground, column) -> its cell; +0x737520 (ground, {column, level or -1,
//   column in block}, cell) writes one, and marks the block for redrawing, collision and the save.
//   The site's tally of each material (session + 0x1CA80, doubles, m3) counts the snow too.
//   "Melt it all" takes the snow layer out of every cell, a slice of the site each frame (about a second for a
//   whole site), through those routines. The weather's own snow cover (depth in 2 mm steps, +0x22CBC), when there
//   is any, is thawed too: a warm air temperature (+0x80C) and a very high melt rate (+0x828) until it is gone.
#include "../feature.h"
#include "../lang.h"
#include "../game.h"
#include "../log.h"
#include "../settings.h"
#include "../ui.h"
#include "imgui.h"
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>

namespace {
    // where the session keeps each of these depends on the game's build (build.h)
    uintptr_t Look(uintptr_t o) { return game::B().look + o; }
    uintptr_t SnowWind() { return Look(0x2F0); }
    uintptr_t SnowDeg() { return Look(0x2F4); }
    uintptr_t RainWind() { return Look(0x354); }
    uintptr_t RainDeg() { return Look(0x358); }
    uintptr_t Tint() { return Look(0x6E8 + game::B().look_shift); }
    uintptr_t Moon() { return Look(0x6F4 + game::B().look_shift); }
    uintptr_t Snowfall() { return game::B().weather + 0x04; }
    uintptr_t Air() { return game::B().weather + 0x0C; }
    uintptr_t MeltRate() { return game::B().weather + 0x28; }
    uintptr_t Thaw() { return game::B().snow_thaw; }
    uintptr_t SnowSteps() { return game::B().snow_thaw + 4; }
    uintptr_t Ground() { return game::B().ground; }
    constexpr float kMeltFast = 4000.0f, kMeltAir = 25.0f;            // the weather's cover goes within a frame or two
    constexpr uint32_t kColumnsPerTick = 1u << 17;                   // 6.5 million columns on a big site: 50 frames

    // the cell without its snow layer(s); false when it has none. The other layers keep their order.
    bool Unsnow(const unsigned char* in, unsigned char* out, int snow, double& metres) {
        float th[4]; memcpy(th, in + 16, 16);
        bool any = false;
        for (int i = 0; i < 4; ++i) if ((in[12 + i] & 0x1F) == snow && std::isfinite(th[i]) && th[i] > 0) any = true;
        if (!any) return false;
        memcpy(out, in, 32);
        unsigned char ids[4] = {}; float keep[4] = {}; int n = 0;
        for (int i = 0; i < 4; ++i) {
            if ((in[12 + i] & 0x1F) == snow && std::isfinite(th[i]) && th[i] > 0) { metres += th[i]; continue; }
            ids[n] = in[12 + i]; keep[n] = th[i]; ++n;
        }
        memcpy(out + 12, ids, 4); memcpy(out + 16, keep, 16);
        return true;
    }

    // columns [from, to) of the ground: every cell with snow written again without it. false: the game faulted
    bool ClearColumns(uintptr_t ground, uint32_t from, uint32_t to, int snow, double& metres, uint32_t& cells) {
        using CellAt = unsigned char* (*)(uintptr_t, uint32_t);
        using PutCell = void (*)(uintptr_t, const int32_t*, const unsigned char*);
        CellAt cellAt = reinterpret_cast<CellAt>(game::Fn(game::B().cell_at));
        PutCell putCell = reinterpret_cast<PutCell>(game::Fn(game::B().put_cell));
        if (!cellAt || !putCell) return false;
        __try {
            const uintptr_t g = ground + game::B().ground_shift;
            const uint32_t w = *reinterpret_cast<uint32_t*>(g + 0x9C), bw = *reinterpret_cast<uint32_t*>(g + 0xA4);
            const uintptr_t extra = game::B().vt_position == 30 ? 0x40 : 0;
            const uintptr_t levels = *reinterpret_cast<uintptr_t*>(g + 0x1F8 + extra), pool = *reinterpret_cast<uintptr_t*>(g + 0x230 + extra);
            unsigned char cell[32];
            for (uint32_t col = from; col < to; ++col) {
                const uint32_t x = col % w, z = col / w;
                const int32_t local = int32_t(((z & 31) << 5) | (x & 31));
                if (const unsigned char* c = cellAt(ground, col)) {
                    if (Unsnow(c, cell, snow, metres)) {
                        const int32_t at[3] = { int32_t(col), -1, local };
                        putCell(ground, at, cell); ++cells;
                    }
                }
                if (!levels || !pool) continue;
                const uintptr_t blk = uintptr_t(z >> 5) * bw + (x >> 5);
                const uint32_t* b = *reinterpret_cast<uint32_t**>(levels + blk * 24);
                const uint32_t* e = reinterpret_cast<uint32_t*>(game::ListEnd(uintptr_t(b), *reinterpret_cast<uintptr_t*>(levels + blk * 24 + 8), 4));
                for (int32_t lv = 0; b && b + lv < e && lv < 4096; ++lv) {
                    const unsigned char* v = reinterpret_cast<const unsigned char*>(pool + ((uintptr_t(b[lv]) << 10) + uintptr_t(local)) * 32);
                    if (Unsnow(v, cell, snow, metres)) {
                        const int32_t at[3] = { int32_t(col), lv, local };
                        putCell(ground, at, cell); ++cells;
                    }
                }
            }
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }
    bool CallLaySnow(uintptr_t session, int material, float metres) {
        uintptr_t fn = game::Fn(game::B().lay_snow);
        if (!fn) return false;
        __try {
            reinterpret_cast<void (*)(uintptr_t, int, float)>(fn)(session, material, metres);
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
    char note[256] = "";
    float mRate = 0, mAir = 0, mFall = 0; int mSteps = 0, mThaw = 0; ULONGLONG mStart = 0, mMoved = 0;   // the weather's cover thawing
    bool thawing = false;
    // the ground's snow being taken out: where the sweep is, how many columns, how much came out so far
    bool clearing = false; int clearSnow = -1, clearPass = 0; uint32_t clearAt = 0, clearEnd = 0, clearCells = 0, passCells = 0;
    ULONGLONG clearStart = 0;
    double clearMetres = 0, clearArea = 0.0625;           // m2 a cell

    const char* Name() override { return "Wind, snow & night"; }
    const char* Page() override { return "Sky"; }
    const char* Tab() override { return "World"; }
    int Order() override { return 16; }
    bool Badge(char* b, size_t n) override {
        if (!windMine && night == 1) return false;
        snprintf(b, n, windMine && night != 1 ? T("WIND+NIGHT") : windMine ? T("WIND") : T("NIGHT x%g"), night);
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
            bool ok = Orig(SnowWind(), sw, oSnowW) && Orig(SnowDeg(), sd, oSnowD) && Orig(RainWind(), rw, oRainW) && Orig(RainDeg(), rd, oRainD)
                   && Ok(sw, 200) && Ok(rw, 200) && std::isfinite(sd) && std::isfinite(rd);
            for (int i = 0; ok && i < 3; ++i)
                ok = Orig(Tint() + 4 * i, t[i], oTint[i]) && Orig(Moon() + 4 * i, mo[i], oMoon[i]) && Ok(t[i], 50) && Ok(mo[i], 50);
            if (!ok) return;
            oSnowW = sw; oSnowD = sd; oRainW = rw; oRainD = rd;
            for (int i = 0; i < 3; ++i) { oTint[i] = t[i]; oMoon[i] = mo[i]; }
            have = true;
            if (!windMine) windDeg = oRainD < 0 ? 0 : oRainD > 360 ? 360 : oRainD;
        }
        bool wind = windMine && !restore;
        Put(SnowWind(), wind ? oSnowW * windX : oSnowW); Put(SnowDeg(), wind ? windDeg : oSnowD);
        Put(RainWind(), wind ? oRainW * windX : oRainW); Put(RainDeg(), wind ? windDeg : oRainD);
        float k = restore ? 1.0f : night;
        for (int i = 0; i < 3; ++i) { Put(Tint() + 4 * i, oTint[i] * k); Put(Moon() + 4 * i, oMoon[i] * k); }
    }
    bool MeltFigures(float& rate, float& air, float& fall, int& steps, int& thaw) {
        return game::Read(MeltRate(), rate) && game::Read(Air(), air) && game::Read(Snowfall(), fall) && game::Read(SnowSteps(), steps)
            && game::Read(Thaw(), thaw) && Ok(rate, 100000) && std::isfinite(air) && air > -90 && air < 90 && Ok(fall, 1000)
            && steps > -100000 && steps < 100000 && thaw >= 0;
    }
    bool HostOnly() {
        int remote = 0; unsigned char guest = 0;
        return game::Read(game::B().local_player, remote) && game::Read(game::B().guest, guest) && (remote || guest);
    }
    uint32_t Columns() {
        uint32_t w = 0, d = 0;
        if (!game::Read(Ground() + game::B().ground_shift + 0x9C, w) || !game::Read(Ground() + game::B().ground_shift + 0xA0, d) || !w || !d || w > 16384 || d > 16384) return 0;
        return w * d;
    }
    void StartMelt() {
        if (sky::melting || clearing) return;
        if (HostOnly()) { snprintf(note, sizeof note, T("the host decides the snow in multiplayer")); return; }
        clearSnow = SnowMaterial(); clearEnd = Columns();
        if (clearSnow < 0 || !clearEnd || !game::Fn(game::B().cell_at) || !game::Fn(game::B().put_cell)) {
            snprintf(note, sizeof note, T("this game version keeps its snow somewhere else")); return;
        }
        clearing = true; clearStart = GetTickCount64(); clearAt = 0; clearPass = 1; clearCells = passCells = 0; clearMetres = 0;
        float m = 0; clearArea = game::Read(game::B().block_m, m) && m > 0 && m < 10 ? double(m) * m : 0.0625;
        // the weather's own cover, if it has any depth: thawed alongside
        thawing = MeltFigures(mRate, mAir, mFall, mSteps, mThaw) && mSteps > 0;
        if (thawing) { sky::melting = true; mStart = mMoved = GetTickCount64(); }
        snprintf(note, sizeof note, T("taking the snow away..."));
    }
    void StopMelt(bool write) {
        clearing = false;
        if (!sky::melting) return;
        sky::melting = false; thawing = false;
        if (!write || game::Session() != seen) return;
        game::Write(MeltRate(), mRate); game::Write(Air(), mAir); game::Write(Snowfall(), mFall);
    }
    void ThawTick() {
        if (!thawing) return;
        float rate, air, fall; int steps, thaw;
        if (game::Session() != seen || !MeltFigures(rate, air, fall, steps, thaw)) { StopMelt(false); return; }
        ULONGLONG now = GetTickCount64();
        if (steps != mSteps) { mSteps = steps; mMoved = now; }
        if (steps <= 0 || now - mMoved > 1000 || now - mStart > 15000) {
            thawing = false; sky::melting = false;
            game::Write(MeltRate(), mRate); game::Write(Air(), mAir); game::Write(Snowfall(), mFall);
            return;
        }
        Put(MeltRate(), kMeltFast); Put(Snowfall(), 0.0f);
        if (air < kMeltAir) game::Write(Air(), kMeltAir);
    }
    void ClearTick() {
        if (!clearing) return;
        if (game::Session() != seen || !game::OnMainThread()) { if (game::Session() != seen) clearing = false; return; }
        uint32_t to = clearAt + kColumnsPerTick < clearEnd ? clearAt + kColumnsPerTick : clearEnd;
        double metres = 0; uint32_t cells = 0;
        bool ok = ClearColumns(game::Session() + Ground(), clearAt, to, clearSnow, metres, cells);
        clearMetres += metres; clearCells += cells; passCells += cells;
        uintptr_t tl[2] = {};                                   // the site's own tally of snow goes down by what came out
        if (metres > 0 && game::ReadList(game::B().tally, 8, tl)
            && tl[0] && (tl[1] - tl[0]) / 8 > uintptr_t(clearSnow)) {
            const uintptr_t tb = tl[0]; double v = 0;
            if (game::ReadAt(tb + 8 * clearSnow, v) && std::isfinite(v)) { v -= metres * clearArea; game::CopyOut(tb + 8 * clearSnow, &v, sizeof v); }
        }
        if (!ok) { clearing = false; snprintf(note, sizeof note, T("the game stopped the clearing: some snow may be left")); return; }
        clearAt = to;
        if (clearAt < clearEnd) return;
        // another look while the last one found any: snow that settled meanwhile (loose snow landing, the weather)
        if (passCells && clearPass < 6) { ++clearPass; clearAt = 0; passCells = 0; return; }
        clearing = false;
    }
    void MeltTick() {
        bool busy = clearing || thawing;
        ThawTick(); ClearTick();
        if (busy && !clearing && !thawing) {
            if (game::Session() != seen) { note[0] = 0; return; }   // the site went away mid-way: nothing to report
            Log("snow: melt it all took %.1f m3 off %u cell(s) in %d pass(es), %llu ms", clearMetres * clearArea, clearCells, clearPass,
                (unsigned long long)(GetTickCount64() - clearStart));
            if (clearCells) snprintf(note, sizeof note, T("snow gone: %.0f m\xC2\xB3 taken off %u cells"), clearMetres * clearArea, clearCells);
            else snprintf(note, sizeof note, T("there is no snow on the ground here"));
        }
    }
    void Tick() override { Apply(false); MeltTick(); }
    void Shutdown() override { StopMelt(true); Apply(true); }

    int SnowMaterial() {
        uintptr_t be[2];
        if (!game::ReadList(game::B().materials, game::B().material, be)) return -1;
        const uintptr_t b = be[0], e = be[1];
        if (!b || (e - b) / game::B().material > 256) return -1;
        for (uintptr_t i = 0; i < (e - b) / game::B().material; ++i) {
            uintptr_t p = 0; size_t len = 0; char name[5] = "";
            if (game::ReadAt(b + i * game::B().material, p) && game::ReadAt(b + i * game::B().material + 8, len) && len == 4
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
            if (!game::Fn(game::B().lay_snow) || !game::OnMainThread()) snprintf(note, sizeof note, T("the game's snow routine has moved in this version"));
            else if (!CallLaySnow(game::Session(), snow, sv[sp])) snprintf(note, sizeof note, T("the game refused the snow"));
            else snprintf(note, sizeof note, T("asked the game for %s of snow over the site"), T(sl[sp]));
        }
        ImGui::BeginDisabled(sky::melting || clearing);
        ui::Row("Remove the snow", ui::ButtonWidth("Melt it all"));
        if (ui::Button("Melt it all")) StartMelt();
        ImGui::EndDisabled();
        if (snow < 0) ui::Hint("This site has no snow material, so the game cannot lay any here.");
        else ui::Hint("Melt it all takes every bit of snow off the ground in a second or two, laid or fallen. "
                      "If it is still snowing and freezing, new snow settles again (World, Weather).");
        if (note[0]) ui::Note("%s", note);
    }
};

REGISTER_FEATURE(Sky);
