// Session stats: what this play session has earned, per hour, and how far you have travelled.
#include "teleport.h"
#include "../feature.h"
#include "../lang.h"
#include "../ui.h"
#include "imgui.h"
#include <windows.h>
#include <cmath>
#include <cstdarg>
#include <cstdio>

struct Stats : Feature {
    uintptr_t session = 0;
    ULONGLONG start = 0;
    double sales0 = 0, paid0 = 0, bal0 = 0;
    double driven = 0, walked = 0;       // metres
    game::Vec3 last; bool haveLast = false;
    int loads = 0; double lastSales = 0;

    const char* Name() override { return "This session"; }
    const char* Page() override { return "Session"; }
    const char* Tab() override { return "Money"; }
    int Order() override { return 30; }

    void Begin() {
        session = game::Session(); start = GetTickCount64();
        game::Read(game::B().total_sales, sales0); game::Read(game::B().recovery_paid, paid0);
        game::Read(game::B().balance, bal0);
        lastSales = sales0; driven = walked = 0; loads = 0; haveLast = false;
    }

    void Tick() override {
        if (!game::Session()) { session = 0; return; }
        if (session != game::Session()) Begin();
        double s;
        if (game::Read(game::B().total_sales, s) && s > lastSales + 0.5) { ++loads; lastSales = s; }
        game::Vec3 p;
        if (tp::PlayerPos(p)) {
            if (haveLast) {
                double d = std::sqrt((p.x - last.x) * (p.x - last.x) + (p.z - last.z) * (p.z - last.z));
                if (d < 20) (game::Seat() >= 0 ? driven : walked) += d;     // bigger jumps are teleports
            }
            last = p; haveLast = true;
        }
    }

    // laid out like the game's own "This session" block on its pause page
    void Draw() override {
        if (!game::Session()) { ui::Hint("Load into a site to see stats."); return; }
        double sales = 0, paid = 0, bal = 0;
        game::Read(game::B().total_sales, sales); game::Read(game::B().recovery_paid, paid); game::Read(game::B().balance, bal);
        double hours = (GetTickCount64() - start) / 3600000.0;
        double earned = sales - sales0, fees = paid - paid0, change = bal - bal0;
        int mins = int(hours * 60);

        bool mph = ui::Mph();
        auto Dist = [&](double m, char* out, size_t n) {
            if (mph) snprintf(out, n, m > 1609 ? T("%.1f mi") : T("%.0f yd"), m > 1609 ? m / 1609.34 : m * 1.0936);
            else snprintf(out, n, m > 1000 ? T("%.1f km") : "%.0f m", m > 1000 ? m / 1000 : m);
        };
        char dd[32], dw[32]; Dist(driven, dd, sizeof dd); Dist(walked, dw, sizeof dw);
        char a[48], b[96];
        snprintf(b, sizeof b, T("%d h %02d min"), mins / 60, mins % 60); ui::Stat("playing for", b);
        snprintf(b, sizeof b, "%d", loads); ui::Stat("loads sold", b);
        ui::Stat("sales", ui::Money(earned, a, sizeof a));
        snprintf(b, sizeof b, "%s%s", fees >= 0.5 ? "-" : "", ui::Money(fees, a, sizeof a)); ui::Stat("recovery", b, fees >= 0.5);
        snprintf(b, sizeof b, "%s%s", change >= 0 ? "+" : "-", ui::Money(std::fabs(change), a, sizeof a)); ui::Stat("balance change", b, change < 0);
        snprintf(b, sizeof b, "%s / %s", dd, dw); ui::Stat("driven / walked", b);
        ui::Stat("all-time sales", ui::Money(sales, a, sizeof a));
        ui::Total("Per hour, from sales", ui::Money(hours > 0.01 ? earned / hours : 0.0, a, sizeof a));
        if (ui::SmallButton("Start over")) Begin();
        ImGui::SameLine(); ui::Dim("counts from when the trainer saw this site");
    }
};

REGISTER_FEATURE(Stats);
