// HUD (speed, heading, what is on), a crosshair dot, and labels over machines in the world.
// Drawn behind the menu, and while the menu is hidden.
#include "teleport.h"
#include "../feature.h"
#include "../lang.h"
#include "../settings.h"
#include "../ui.h"
#include "imgui.h"
#include <windows.h>
#include <cmath>
#include <cstdio>
#include <cstring>

struct HudOverlay : Feature {
    bool hud = true, labels = false, compass = true, fps = false, crosshair = false, topSpeed = true, coords = false, bottom = false;
    float labelDist = 400.0f;
    double speed = 0;                 // m/s, smoothed
    double best = 0;                  // highest speed since the last reset
    game::Vec3 last; bool haveLast = false;
    LARGE_INTEGER lastT{};

    const char* Name() override { return "HUD & labels"; }
    const char* Page() override { return "HUD"; }
    const char* Tab() override { return "Game"; }
    int Order() override { return 20; }

    bool OverlayActive() override { return hud || labels || crosshair; }

    void LoadSettings() override {
        hud = settings::B("hud.on", true); labels = settings::B("labels.on", false);
        compass = settings::B("hud.compass", true); fps = settings::B("hud.fps", false);
        crosshair = settings::B("hud.cross", false); topSpeed = settings::B("hud.best", true);
        coords = settings::B("hud.coords", false); bottom = settings::B("hud.bottom", false);
        labelDist = settings::F("labels.dist", 400.0f, 50.0f, 1500.0f);
    }
    void SaveSettings() override {
        settings::Set("hud.on", hud); settings::Set("labels.on", labels); settings::Set("labels.dist", labelDist);
        settings::Set("hud.compass", compass); settings::Set("hud.fps", fps); settings::Set("hud.cross", crosshair);
        settings::Set("hud.best", topSpeed); settings::Set("hud.coords", coords); settings::Set("hud.bottom", bottom);
    }

    void Tick() override {
        game::Vec3 p;
        LARGE_INTEGER now, f; QueryPerformanceCounter(&now); QueryPerformanceFrequency(&f);
        if (!game::Session() || !tp::PlayerPos(p)) { haveLast = false; speed = 0; return; }
        if (haveLast) {
            double dt = double(now.QuadPart - lastT.QuadPart) / double(f.QuadPart);
            if (dt > 0.0005) {
                double d = std::sqrt((p.x - last.x) * (p.x - last.x) + (p.y - last.y) * (p.y - last.y) + (p.z - last.z) * (p.z - last.z));
                double v = d / dt;
                if (d > 50) v = speed;                                   // a teleport, not speed
                double a = dt / (dt + 0.25);
                speed += (v - speed) * a;
                if (speed > best && speed < 150) best = speed;
            }
        }
        last = p; lastT = now; haveLast = true;
    }

    void Overlay() override {
        if (!game::Session()) return;
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        ImVec2 disp = ImGui::GetIO().DisplaySize;
        if (labels) DrawLabels(dl, disp);
        if (crosshair) {
            ImVec2 c(disp.x * 0.5f, disp.y * 0.5f);
            dl->AddCircleFilled(c, 4.0f, ui::kPaperTop);
            dl->AddCircleFilled(c, 2.4f, ui::kRed);
        }
        if (hud) DrawHud(dl, disp);
    }

    static const char* Heading(float yawRad, int& deg) {
        // yaw 0 looks down -z; the game's map has north up at -z
        double d = std::fmod(yawRad * 180.0 / 3.14159265, 360.0);
        if (d < 0) d += 360;
        deg = int(d + 0.5) % 360;
        // "compass E" in the translations, not "E" (that is also a key's name); untranslated, the letters after "compass "
        static const char* n[] = { "compass N", "compass NE", "compass E", "compass SE", "compass S", "compass SW", "compass W", "compass NW" };
        const char* en = n[int((d + 22.5) / 45.0) % 8];
        const char* t = T(en);
        return t == en ? en + 8 : t;
    }

    // a slip of the game's paper along the top: speed, then heading / top speed / position / fps, then what is on
    void DrawHud(ImDrawList* dl, ImVec2 disp) {
        const float k = ui::S();
        char sp[32]; snprintf(sp, sizeof sp, "%.0f", ui::Speed(speed));
        char where[96]; snprintf(where, sizeof where, "%s", T("on foot"));
        int seat = game::Seat();
        if (seat >= 0) { char raw[64]; if (game::MachineName(seat, raw, sizeof raw)) tp::Pretty(raw, where, sizeof where); }
        const char* unit = ui::SpeedUnit();

        char cols[4][2][32]; int ncol = 0;
        game::Vec3 c; float yaw, pitch;
        if (compass && game::Camera(c, yaw, pitch)) {
            int deg; const char* h = Heading(yaw, deg);
            snprintf(cols[ncol][0], 32, "%s", h); snprintf(cols[ncol][1], 32, T("%d deg"), deg); ++ncol;
        }
        if (topSpeed && best > 0.5) { snprintf(cols[ncol][0], 32, "%.0f", ui::Speed(best)); snprintf(cols[ncol][1], 32, T("top %s"), unit); ++ncol; }
        game::Vec3 me;
        if (coords && tp::PlayerPos(me)) { snprintf(cols[ncol][0], 32, "%.0f, %.0f", me.x, me.z); snprintf(cols[ncol][1], 32, T("height %.0f"), me.y); ++ncol; }
        if (fps) { snprintf(cols[ncol][0], 32, "%.0f", ImGui::GetIO().Framerate); snprintf(cols[ncol][1], 32, T("fps")); ++ncol; }

        char chips[8][48]; int nc = 0;
        for (Feature* f : Features()) if (nc < 8 && f->Badge(chips[nc], sizeof chips[nc])) ++nc;

        const float bigSize = 26.0f, midSize = ui::kSection, chipSize = ui::kCaps * 0.86f;
        auto Measure = [](ImFont* font, float size, const char* t) { ui::Font f(font, size); return ImGui::CalcTextSize(t); };
        ImVec2 big = Measure(ui::bold, bigSize, sp);
        ImVec2 unitS = Measure(ui::fine, ui::kSmall, unit), sub = Measure(ui::fine, ui::kSmall, where);
        float left = big.x + 7 * k + (unitS.x > sub.x ? unitS.x : sub.x);
        float colW[4]{}, colsW = 0;
        for (int i = 0; i < ncol; ++i) {
            float a = Measure(ui::bold, midSize, cols[i][0]).x, b = Measure(ui::fine, ui::kSmall, cols[i][1]).x;
            colW[i] = a > b ? a : b; colsW += 22 * k + colW[i];
        }
        float chipsW = 0;
        for (int i = 0; i < nc; ++i) chipsW += Measure(ui::caps, chipSize, chips[i]).x + 19 * k;
        float w = 28 * k + left + colsW + (nc ? 17 * k + chipsW : 0), h = big.y + 14 * k;
        if (w > disp.x - 20) w = disp.x - 20;
        float x = float(int((disp.x - w) * 0.5f)), y = bottom ? disp.y - h - 12 : 10;
        ui::Paper(dl, ImVec2(x, y), ImVec2(x + w, y + h), 1.0f, false);
        dl->PushClipRect(ImVec2(x, y), ImVec2(x + w, y + h), true);

        { ui::Font f(ui::bold, bigSize); dl->AddText(ImVec2(x + 14 * k, y + 7 * k), ui::kInk, sp); }
        {
            ui::Font f(ui::fine, ui::kSmall);
            dl->AddText(ImVec2(x + 21 * k + big.x, y + 8 * k), ui::kMuted, unit);
            dl->AddText(ImVec2(x + 21 * k + big.x, y + 8 * k + unitS.y), ui::kInk, where);
        }
        float cx = x + 14 * k + left;
        for (int i = 0; i < ncol; ++i) {
            cx += 11 * k;
            dl->AddLine(ImVec2(float(int(cx)) + 0.5f, y + 8 * k), ImVec2(float(int(cx)) + 0.5f, y + h - 8 * k), ui::kRule);
            cx += 11 * k;
            float mh;
            { ui::Font f(ui::bold, midSize); dl->AddText(ImVec2(cx, y + 6 * k), ui::kInk, cols[i][0]); mh = ImGui::GetFontSize(); }
            { ui::Font f(ui::fine, ui::kSmall); dl->AddText(ImVec2(cx, y + 6 * k + mh - 1 * k), ui::kMuted, cols[i][1]); }
            cx += colW[i];
        }
        if (nc) {
            cx += 11 * k;
            dl->AddLine(ImVec2(float(int(cx)) + 0.5f, y + 8 * k), ImVec2(float(int(cx)) + 0.5f, y + h - 8 * k), ui::kRule);
            cx += 11 * k;
            ui::Font f(ui::caps, chipSize);
            float ch = ImGui::GetFontSize() + 7 * k, cy = float(int(y + (h - ch) * 0.5f));
            for (int i = 0; i < nc; ++i) {                                   // inked tags, as in the menu
                float tw = ImGui::CalcTextSize(chips[i]).x + 14 * k;
                dl->AddRectFilled(ImVec2(cx, cy), ImVec2(cx + tw, cy + ch), ui::kInk);
                dl->AddText(ImVec2(cx + 7 * k, cy + 3.5f * k), ui::kPaper, chips[i]);
                cx += tw + 5 * k;
            }
        }
        dl->PopClipRect();
    }

    void DrawLabels(ImDrawList* dl, ImVec2 disp) {
        game::Vec3 c; float yaw, pitch, fov = 55;
        if (!game::Camera(c, yaw, pitch, &fov)) return;
        double fx = std::sin(yaw) * std::cos(pitch), fy = std::sin(pitch), fz = -std::cos(yaw) * std::cos(pitch);
        double rx = std::cos(yaw), ry = 0, rz = std::sin(yaw);
        double ux = ry * fz - rz * fy, uy = rz * fx - rx * fz, uz = rx * fy - ry * fx;     // up = right x forward
        double focal = (disp.y * 0.5) / std::tan(fov * 3.14159265 / 360.0);
        size_t self = game::PlayerMachine();
        int seat = game::Seat();
        bool mph = ui::Mph();
        for (size_t i = 0, n = game::MachineCount(); i < n; ++i) {
            if (i == self || int(i) == seat || !game::Machine(i)) continue;
            char raw[64];
            if (!game::MachineName(i, raw, sizeof raw) || !strncmp(raw, "walker", 6)) continue;
            game::Vec3 p;
            if (!game::MachinePos(i, p) || std::fabs(p.x) + std::fabs(p.z) < 0.01) continue;
            double dx = p.x - c.x, dy = p.y + 3.0 - c.y, dz = p.z - c.z;
            double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (dist > labelDist) continue;
            double z = dx * fx + dy * fy + dz * fz;
            if (z < 1.0) continue;
            float sx = float(disp.x * 0.5 + (dx * rx + dy * ry + dz * rz) / z * focal);
            float sy = float(disp.y * 0.5 - (dx * ux + dy * uy + dz * uz) / z * focal);
            if (sx < -100 || sx > disp.x + 100 || sy < -50 || sy > disp.y + 50) continue;
            char name[64]; tp::Pretty(raw, name, sizeof name);
            char line[192];
            if (mph) snprintf(line, sizeof line, T("%s  %.0f yd"), name, dist * 1.0936);
            else snprintf(line, sizeof line, "%s  %.0f m", name, dist);
            float fade = dist < labelDist * 0.7 ? 1.0f : float(1.0 - (dist - labelDist * 0.7) / (labelDist * 0.3));
            // a paper tag with a point, in the game's label face
            ui::Font f(ui::label, ui::kSmall + 1.0f);
            ImVec2 ts = ImGui::CalcTextSize(line);
            ImVec2 a(float(int(sx - ts.x * 0.5f - 8)), float(int(sy - ts.y - 12))), b(a.x + ts.x + 16, a.y + ts.y + 8);
            ui::Paper(dl, a, b, fade, false);
            dl->AddTriangleFilled(ImVec2(sx - 5, b.y), ImVec2(sx + 5, b.y), ImVec2(sx, b.y + 6), IM_COL32(222, 202, 130, int(255 * fade)));
            dl->AddText(ImVec2(a.x + 8, a.y + 4), IM_COL32(42, 35, 22, int(255 * fade)), line);
        }
    }

    void Draw() override {
        static const char* units[] = { "km/h", "mph" };
        int hit = ui::Pick("Speed units", units, 2, ui::Mph() ? 1 : 0);
        if (hit >= 0) ui::SetMph(hit == 1);

        ui::Toggle("Speed HUD", &hud, "Speed and the cheats that are on, at the top of the screen. Stays when the menu is closed.");
        ImGui::BeginDisabled(!hud);
        ui::Toggle("Compass", &compass);
        ui::Toggle("Top speed", &topSpeed);
        ui::Toggle("Frames a second", &fps);
        ui::Toggle("Position", &coords);
        ui::Toggle("At the bottom", &bottom, "Puts the HUD along the bottom edge instead of the top.");
        ImGui::EndDisabled();
        if (topSpeed && best > 0.5) {
            ui::Dim("Top speed so far: %.0f %s", ui::Speed(best), ui::SpeedUnit());
            ImGui::SameLine(); if (ui::SmallButton("Reset top speed")) best = 0;
        }
        ui::Toggle("Crosshair dot", &crosshair, "A small dot in the middle of the screen: aim it, then teleport.");
        ui::Toggle("Machine labels", &labels, "Names and distances over every machine in view.");
        ImGui::BeginDisabled(!labels);
        ui::Slider("Label range", &labelDist, 50, 1500, "%.0f m", true);
        ImGui::EndDisabled();
    }
};

REGISTER_FEATURE(HudOverlay);
