// Economy: sale payout multiplier and free recovery (respawn) - both through the game's own config
// values, so the game shows and logs the changed amounts itself.
//
//   payout = gross * crew[min(players, n) - 1] / players       (dirttown.exe+0x53BE80)
//   the crew table is world.toml [pay] crew = [1.0, 1.5, 1.75, 2.0], a vector<float> in the session.
//   recovery: if fee > 0, fee is taken from the balance          (dirttown.exe+0xC8C260)
#include "../feature.h"
#include "../lang.h"
#include "../game.h"
#include "../settings.h"
#include "../ui.h"
#include "imgui.h"
#include <windows.h>
#include <cstdio>
#include <vector>

struct Economy : Feature {
    // sale multiplier
    bool saleOn = false;
    float mult = 5.0f;
    uintptr_t crewAt = 0;            // vector data the originals were read from
    std::vector<float> crewOrig;
    float applied = 1.0f;            // multiplier currently written into the game

    // free recovery
    bool freeRecovery = false;
    float feeOrig = -1.0f;           // >= 0 while we hold the fee at 0

    // passive income: dollars a minute, paid in once a second of real time
    bool income = false;
    float perMin = 1000.0f;
    ULONGLONG lastPay = 0;

    const char* Name() override { return "Earnings"; }
    const char* Tab() override { return "Money"; }
    int Order() override { return 20; }

    // the HUD shows one chip per feature: sales take it, free recovery only when that is all
    bool Badge(char* b, size_t n) override {
        int at = 0;
        if (saleOn && mult != 1.0f) at += snprintf(b + at, n - at, T("SALES x%g"), mult);
        if (income && at < int(n)) at += snprintf(b + at, n - at, T("%s+$%.0f/MIN"), at ? "  " : "", perMin);
        if (freeRecovery && at < int(n)) at += snprintf(b + at, n - at, T("%sFREE RESPAWN"), at ? "  " : "");
        return at > 0;
    }
    void Reset() override { saleOn = false; freeRecovery = false; income = false; }
    void LoadSettings() override {
        saleOn = settings::B("eco.sale", false); mult = settings::F("eco.mult", 5.0f, 1.0f, 100.0f); freeRecovery = settings::B("eco.free", false);
        income = settings::B("eco.income", false); perMin = settings::F("eco.permin", 1000.0f, 100.0f, 100000.0f);
    }
    void SaveSettings() override {
        settings::Set("eco.sale", saleOn); settings::Set("eco.mult", mult); settings::Set("eco.free", freeRecovery);
        settings::Set("eco.income", income); settings::Set("eco.permin", perMin);
    }

    bool CrewVector(uintptr_t& data, size_t& n) {
        uintptr_t be[2];
        if (!game::Read(game::CrewPay(), be)) return false;
        if (!be[0] || be[1] < be[0] || (be[1] - be[0]) % 4 || be[1] - be[0] > 64) return false;
        data = be[0]; n = (be[1] - be[0]) / 4;
        return n > 0;
    }

    void ApplyMultiplier(float m) {
        uintptr_t data; size_t n;
        if (!CrewVector(data, n)) { crewAt = 0; return; }
        float first;
        if (!game::ReadAt(data, first)) { crewAt = 0; return; }
        // a new site (or a reloaded config) brings a fresh table: take its values as the originals
        bool fresh = data != crewAt || crewOrig.size() != n || first != crewOrig[0] * applied;
        if (fresh) {
            crewOrig.resize(n);
            if (!game::CopyIn(data, crewOrig.data(), n * sizeof(float))) { crewAt = 0; return; }
            crewAt = data; applied = 1.0f;
        }
        if (applied == m) return;
        for (size_t i = 0; i < n; ++i) game::WriteAt(data + i * sizeof(float), crewOrig[i] * m);
        applied = m;
    }

    void ApplyRecovery(bool on) {
        float fee;
        if (!game::Read(game::RespawnFee(), fee)) return;
        if (on) {
            if (fee != 0.0f) { feeOrig = fee; game::Write(game::RespawnFee(), 0.0f); }
        } else if (feeOrig >= 0.0f) {
            if (fee == 0.0f) game::Write(game::RespawnFee(), feeOrig);
            feeOrig = -1.0f;
        }
    }

    void Tick() override {
        if (!game::Session()) { crewAt = 0; feeOrig = -1.0f; lastPay = 0; return; }
        if (game::Guest()) return;
        ApplyMultiplier(saleOn ? mult : 1.0f);
        ApplyRecovery(freeRecovery);
        ULONGLONG now = GetTickCount64();
        if (!income || !lastPay || now - lastPay > 5000) lastPay = now;        // off, just started, or the game was paused
        else if (now - lastPay >= 1000) {
            double bal;
            if (game::ReadDouble(game::B().balance, bal)) game::WriteDouble(game::B().balance, bal + perMin / 60.0 * ((now - lastPay) / 1000.0));
            lastPay = now;
        }
    }

    void Shutdown() override {
        if (!game::Session()) return;
        ApplyMultiplier(1.0f);
        ApplyRecovery(false);
    }

    void Draw() override {
        if (!game::Session()) { ui::Hint("Load into a site to use this."); return; }
        if (game::Guest()) { ui::Hint("In multiplayer the host's game decides this: it is off while you are a guest."); return; }

        ui::Toggle("Sale multiplier", &saleOn, "Every load you sell (and every machine you sell) pays this many times more. "
                                               "The game's own sale popup shows the boosted amount.");
        ImGui::BeginDisabled(!saleOn);
        ui::Slider("Every sale pays", &mult, 1.0f, 100.0f, "%.1f\xC3\x97", true);
        static const char* quick[] = { "\xC3\x97" "2", "\xC3\x97" "5", "\xC3\x97" "10", "\xC3\x97" "50" };
        static const float quickV[] = { 2.0f, 5.0f, 10.0f, 50.0f };
        int sel = -1; for (int i = 0; i < 4; ++i) if (mult == quickV[i]) sel = i;
        int q = ui::Pick("Quick set", quick, 4, sel);
        if (q >= 0) mult = quickV[q];
        ImGui::EndDisabled();

        float fee = 0;
        game::Read(game::RespawnFee(), fee);
        char hint[256]; snprintf(hint, sizeof hint, T("Respawning normally costs $%.0f. This makes it free."), feeOrig >= 0 ? feeOrig : fee);
        ui::Toggle("Free recovery", &freeRecovery, hint);

        ui::Toggle("Passive income", &income, "Money arrives every second while you are in a site, whatever you are doing.");
        ImGui::BeginDisabled(!income);
        ui::Slider("Per minute", &perMin, 100, 100000, "$%.0f", true);
        ImGui::EndDisabled();
    }
};

REGISTER_FEATURE(Economy);
