// Player: walk / run speed, jump height and swim speed on foot (avatar.toml values, scaled live).
#include "../feature.h"
#include "../lang.h"
#include "../game.h"
#include "../settings.h"
#include "../ui.h"
#include "imgui.h"
#include <cmath>
#include <cstdio>

struct Player : Feature {
    static constexpr uintptr_t kSwim = 1;           // game::SwimSpeed() has the place
    struct Knob { const char* label; uintptr_t off; float mult; float orig; float wrote = -1; };   // wrote: what we last put there
    Knob knobs[6] = {
        { "Walk speed", game::off::a_walk, 1, 0 },
        { "Run speed", game::off::a_run, 1, 0 },
        { "Jump height", game::off::a_jump, 1, 0 },
        { "Swim speed", kSwim, 1, 0 },      // avatar.toml [swim] speed
        { "Rock you can carry", 0xFC, 1, 0 },       // avatar.toml [rock_carry] max_kg (160)
        { "Reach for a rock", 0x100, 1, 0 },        // reach_m (0.6)
    };
    uintptr_t cfg = 0;            // the avatar config the originals came from
    // where a knob is in the avatar config: carry and reach moved in 0.2.0 (build.h a_carry, a_reach)
    static uintptr_t At(const Knob& k) { return k.off == 0xFC ? game::B().a_carry - game::AvatarBack() : k.off == 0x100 ? game::B().a_reach - game::AvatarBack() : k.off == kSwim ? game::SwimSpeed() : k.off; }
    bool applied = false;

    const char* Name() override { return "On foot"; }
    const char* Tab() override { return "Move"; }
    int Order() override { return 30; }
    bool Badge(char* b, size_t n) override {
        float hi = 0; for (auto& k : knobs) if (k.mult > hi) hi = k.mult;
        bool any = false; for (auto& k : knobs) any |= k.mult != 1;
        if (!any) return false;
        snprintf(b, n, hi > 1 ? T("SUPER x%g") : T("SLOW WALK"), hi);
        return true;
    }
    void Reset() override { for (auto& k : knobs) k.mult = 1; }
    void LoadSettings() override {
        const char* keys[] = { "foot.walk", "foot.run", "foot.jump", "foot.swim", "foot.carry", "foot.reach" };
        const float hi[] = { 8, 8, 10, 8, 50, 5 };
        for (int i = 0; i < 6; ++i) knobs[i].mult = settings::F(keys[i], 1.0f, 0.5f, hi[i]);
    }
    void SaveSettings() override {
        const char* keys[] = { "foot.walk", "foot.run", "foot.jump", "foot.swim", "foot.carry", "foot.reach" };
        for (int i = 0; i < 6; ++i) settings::Set(keys[i], knobs[i].mult);
    }

    uintptr_t Config() {
        uintptr_t w = game::Walker(), c = 0;
        if (!w || !game::ReadAt(w + game::B().w_config, c)) return 0;
        return c;
    }

    void Apply(bool restore) {
        uintptr_t c = Config();
        if (!c) { cfg = 0; return; }
        if (c != cfg) {                                       // a new site: read fresh originals; a value that is still
            float v[6];                                       // exactly what we wrote keeps the original noted before
            for (int i = 0; i < 6; ++i) {
                v[i] = 0;
                if (!At(knobs[i])) continue;                  // this build: not known where
                if (!game::ReadAt(c + At(knobs[i]), v[i]) || !std::isfinite(v[i]) || v[i] < 0 || v[i] > 100000) return;
                if (knobs[i].wrote >= 0 && v[i] == knobs[i].wrote) v[i] = knobs[i].orig;
            }
            cfg = c; applied = false;
            for (int i = 0; i < 6; ++i) knobs[i].orig = v[i];
        }
        bool any = false;
        for (auto& k : knobs) {
            if (!At(k)) continue;
            float want = restore ? k.orig : k.orig * k.mult, cur;
            if (game::ReadAt(c + At(k), cur) && cur != want) game::WriteAt(c + At(k), want);
            k.wrote = want;
            any |= k.mult != 1;
        }
        applied = any && !restore;
    }

    void Tick() override { if (game::Session()) Apply(false); else cfg = 0; }
    void Shutdown() override { if (game::Session()) Apply(true); }

    void Draw() override {
        if (!game::Session()) { ui::Hint("Load into a site to use this."); return; }
        for (auto& k : knobs) if (At(k)) ui::Mult(k.label, &k.mult, 0.5f, k.off == 0xFC ? 50.0f : k.off == game::off::a_jump ? 10.0f : k.off == 0x100 ? 5.0f : 8.0f);
        static const char* presets[] = { "Normal", "Super \xC3\x97" "3" };
        bool normal = true, super = true;
        for (auto& k : knobs) { normal &= k.mult == 1; super &= k.mult == 3; }
        int p = ui::Pick("Preset", presets, 2, normal ? 0 : super ? 1 : -1);
        if (p >= 0) for (auto& k : knobs) k.mult = p ? 3.0f : 1.0f;
    }
};

REGISTER_FEATURE(Player);
