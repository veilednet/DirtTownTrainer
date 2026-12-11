// Money: set the balance, quick add, lock (spending is undone, earnings kept).
#include "../feature.h"
#include "../lang.h"
#include "../game.h"
#include "../ui.h"
#include "../settings.h"
#include "imgui.h"
#include <cstdio>

struct Money : Feature {
    double amount = 100000.0;
    bool lock = false;
    double lockedAt = -1;
    uintptr_t lockedFor = 0;              // the site lockedAt belongs to
    static constexpr double kMax = 1e11;  // the game (and the trainer's check that a site is loaded) wants sane sums
    char note[256] = "";

    const char* Name() override { return "Balance"; }
    const char* Tab() override { return "Money"; }
    int Order() override { return 10; }
    bool Badge(char* b, size_t n) override { if (!lock) return false; snprintf(b, n, T("LOCK $")); return true; }
    void Reset() override { lock = false; }
    void LoadSettings() override {
        amount = settings::D("money.amount", 100000.0);
        if (!(amount >= 0 && amount <= kMax)) amount = 100000.0;
        lock = settings::B("money.lock", false);
    }
    void SaveSettings() override { settings::SetD("money.amount", amount); settings::Set("money.lock", lock); }

    void Set(double v) {
        if (!(v >= -kMax)) v = -kMax;
        if (v > kMax) v = kMax;
        if (game::WriteDouble(game::B().balance, v)) { lockedAt = v; lockedFor = game::Session(); snprintf(note, sizeof note, T("balance set to $%.2f"), v); }
        else snprintf(note, sizeof note, T("not in a site"));
    }

    void Draw() override {
        double bal;
        if (!game::ReadDouble(game::B().balance, bal)) { ui::Hint("Load into a site to use this."); return; }
        if (game::Guest()) { ui::Hint("In multiplayer the host's game decides this: it is off while you are a guest."); return; }
        char m[48];
        ui::Total("In the bank", ui::Money(bal, m, sizeof m, true), false);

        float gap = 5 * ui::S(), bw = ui::ButtonWidth("Set"), iw = 130 * ui::S();
        ui::Row("Set it to", iw + gap + bw);
        {
            ui::Font f(ui::mono, ui::kMono);
            ImGui::SetNextItemWidth(iw);
            if (ImGui::InputDouble("##amount", &amount, 0, 0, "%.2f", ImGuiInputTextFlags_EnterReturnsTrue)) Set(amount);
        }
        ImGui::SameLine(0, gap);
        if (ui::Button("Set")) Set(amount);

        static const char* labels[] = { "+1K", "+10K", "+100K", "+1M" };
        const double adds[] = { 1000, 10000, 100000, 1000000 };
        int hit = ui::Pick("Add", labels, 4);
        if (hit >= 0) Set(bal + adds[hit]);

        ui::Toggle("Lock balance", &lock, "Anything you spend comes straight back. Money you earn is kept.");
        if (note[0]) ui::Note("%s", note);
    }

    void Tick() override {
        double bal;
        if (game::Guest() || !game::ReadDouble(game::B().balance, bal)) { lockedAt = -1; return; }
        if (!lock || lockedFor != game::Session()) { lockedAt = -1; lockedFor = game::Session(); if (!lock) return; }
        if (lockedAt < 0 || bal > lockedAt) lockedAt = bal;          // keep earnings
        else if (bal < lockedAt) game::WriteDouble(game::B().balance, lockedAt);
    }
};

REGISTER_FEATURE(Money);
