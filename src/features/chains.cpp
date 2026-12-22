// Tow chains (the staging branch): chains and winch lines that never snap, and more chains on the site at once.
//
// Both values are avatar.toml [chain] keys, read into the avatar config every walker points at (walker +0x14E0,
// the session's own copy). The chain code reads them there each tick:
//   snap_kn     a segment whose pull is over snap_kn * 1000 N snaps the tow chain or winch line (0x520 on staging)
//   max_chains  laying one more than this puts the oldest away (0x514 on staging; the chains are a growing list,
//               so a higher cap only means more of them)
// The public branch's chains have neither: B().chain_snap / chain_cap are 0 there and this page says so.
#include "../feature.h"
#include "../lang.h"
#include "../game.h"
#include "../settings.h"
#include "../ui.h"
#include "imgui.h"
#include <cmath>
#include <cstdio>

struct Chains : Feature {
    bool noSnap = false, moreChains = false;
    static constexpr float kNeverSnap = 1.0e7f;      // kN: no machine pulls that
    static constexpr int kManyChains = 64;

    uintptr_t cfg = 0;                  // the avatar config the originals came from
    float snapOrig = 0; int capOrig = 0;
    float snapWrote = -1; int capWrote = -1;

    const char* Name() override { return "Tow chains"; }
    const char* Page() override { return "Chains"; }
    const char* Tab() override { return "Vehicle"; }
    int Order() override { return 40; }

    bool Has() { return game::Ready() && game::B().chain_snap && game::B().chain_cap; }

    bool Badge(char* b, size_t n) override {
        if (!Has() || (!noSnap && !moreChains)) return false;
        snprintf(b, n, noSnap ? T("CHAINS HOLD") : T("MORE CHAINS"));
        return true;
    }
    void Reset() override { noSnap = moreChains = false; }
    void LoadSettings() override { noSnap = settings::B("chains.nosnap", false); moreChains = settings::B("chains.more", false); }
    void SaveSettings() override { settings::Set("chains.nosnap", noSnap); settings::Set("chains.more", moreChains); }

    uintptr_t Config() {
        uintptr_t w = game::Walker(), c = 0;
        if (!w || !game::ReadAt(w + game::B().w_config, c) || c < 0x10000 || c % 8) return 0;
        return c;
    }

    void Apply(bool restore) {
        if (!Has()) return;
        const uintptr_t snapAt = game::B().chain_snap - game::AvatarBack(), capAt = game::B().chain_cap - game::AvatarBack();
        uintptr_t c = Config();
        if (!c) { cfg = 0; return; }
        if (c != cfg) {                                   // a new site: note its stock values (a value that is still
            float s; int k;                               // what we wrote keeps the one noted before)
            if (!game::ReadAt(c + snapAt, s) || !game::ReadAt(c + capAt, k)) return;
            if (snapWrote >= 0 && s == snapWrote) s = snapOrig;
            if (capWrote >= 0 && k == capWrote) k = capOrig;
            if (!std::isfinite(s) || s <= 0 || s > 1.0e6f || k < 1 || k > 10000) return;   // not the layout we know
            cfg = c; snapOrig = s; capOrig = k;
        }
        float s = restore || !noSnap ? snapOrig : kNeverSnap, cs;
        int k = restore || !moreChains ? capOrig : (capOrig > kManyChains ? capOrig : kManyChains), ck;
        if (game::ReadAt(c + snapAt, cs) && cs != s) game::WriteAt(c + snapAt, s);
        if (game::ReadAt(c + capAt, ck) && ck != k) game::WriteAt(c + capAt, k);
        snapWrote = s; capWrote = k;
    }

    void Tick() override { if (game::Session()) Apply(false); else cfg = 0; }
    void Shutdown() override { if (game::Session()) Apply(true); }

    void Draw() override {
        if (game::PreviewMode()) { cfg = 1; capOrig = 10; snapOrig = 1700; Body(); return; }   // staging's stock values
        if (!game::Ready()) { ui::Hint("This game build is not one the trainer knows (%s).", game::BuildName()); return; }
        if (!Has()) {
            ui::Hint("Tow chains on this branch of the game never snap and have no limit, so there is nothing to change here. "
                     "This page is for the staging branch (%s).", game::BuildName());
            return;
        }
        if (!game::Session()) { ui::Hint("Load into a site to use this."); return; }
        Body();
    }

    void Body() {
        ui::Toggle("Chains never snap", &noSnap, "Tow chains and winch lines hold whatever pulls on them.");
        const int cap = moreChains && capOrig < kManyChains ? kManyChains : capOrig;
        char hint[256];
        snprintf(hint, sizeof hint, T("The site holds %d tow chains before the oldest is put away (stock %d)."), cap, capOrig);
        ui::Toggle("More tow chains", &moreChains, hint);
        if (cfg) {
            char snap[64];
            if (noSnap) snprintf(snap, sizeof snap, T("never snap"));
            else snprintf(snap, sizeof snap, T("snap at %.0f kN"), snapOrig);
            ui::Dim("chains %s \xC2\xB7 %d on the site at most", snap, cap);
        }
        ui::Hint("In multiplayer this counts for the chains your PC runs.");
    }
};

REGISTER_FEATURE(Chains);
