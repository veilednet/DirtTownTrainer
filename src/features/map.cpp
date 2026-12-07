// Map: the site's terrain from the game's own height field, machines and you on it.
// Left click teleports there. North is up (-z), x to the right.
// Waypoints: right click puts one down (right click it again to take it away). They are drawn on the map and, as
// tags with their distance, in the world; kept per site in %LOCALAPPDATA%\DirtTownTrainer\waypoints.txt.
// The Teleport page's saved spots are drawn too (diamonds); a click on one goes exactly there.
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
#include <string>
#include <vector>

namespace {
    struct Waypoint { long long site; int no; game::Vec3 p; };

    std::wstring WaypointsFile() { return paths::Data(L"waypoints.txt"); }
}

struct Map : Feature {
    static constexpr int N = 96;
    std::vector<float> h;
    float lo = 0, hi = 1;
    double x0 = 0, z0 = 0, x1 = 1, z1 = 1;
    uintptr_t builtFor = 0;
    ULONGLONG builtAt = 0;
    float size = 330.0f;
    char note[256] = "";
    std::vector<Waypoint> wps;                 // every site's; `site` tells them apart
    bool wpLoaded = false, inWorld = true;
    long long site = 0;                        // this site's key (tp::SiteKey: from its file's name)

    const char* Name() override { return "Map"; }
    const char* Tab() override { return "World"; }
    int Order() override { return 10; }
    void LoadSettings() override { inWorld = settings::B("map.world", true); }
    void SaveSettings() override { settings::Set("map.world", inWorld); }
    bool OverlayActive() override { return inWorld && Count() > 0; }

    int Count() { int n = 0; if (site) for (auto& w : wps) n += w.site == site; return n; }
    void LoadWaypoints() {
        wpLoaded = true; wps.clear();
        if (FILE* f = paths::Read(WaypointsFile())) {
            Waypoint w;
            while (fscanf(f, "%lld %d %lf %lf %lf", &w.site, &w.no, &w.p.x, &w.p.y, &w.p.z) == 5 && wps.size() < 2000) wps.push_back(w);
            fclose(f);
        }
    }
    void SaveWaypoints() {
        if (FILE* f = paths::Write(WaypointsFile())) {
            for (auto& w : wps) fprintf(f, "%lld %d %.3f %.3f %.3f\n", w.site, w.no, w.p.x, w.p.y, w.p.z);
            paths::Commit(f, WaypointsFile());
        }
    }
    void AddWaypoint(double x, double z) {
        if (!site) return;
        if (Count() >= 40) { snprintf(note, sizeof note, T("40 waypoints is the most a site holds")); return; }
        int no = 1;
        for (bool used = true; used; ) { used = false; for (auto& w : wps) if (w.site == site && w.no == no) { used = true; ++no; break; } }
        float gy = 0; game::GroundHeight(x, z, gy);
        wps.push_back({ site, no, { x, gy, z } });
        SaveWaypoints();
        snprintf(note, sizeof note, T("waypoint %d at %.0f, %.0f"), no, x, z);
    }
    void Tick() override {
        if (!wpLoaded) LoadWaypoints();
        site = tp::SiteKey();
    }

    // tags over the waypoints in the world; one that is out of view sits at the screen's edge, towards it
    void Overlay() override {
        if (!inWorld || !site || !game::Session()) return;
        game::Vec3 c; float yaw, pitch, fov = 55;
        if (!game::Camera(c, yaw, pitch, &fov)) return;
        ImDrawList* dl = ImGui::GetBackgroundDrawList();
        ImVec2 disp = ImGui::GetIO().DisplaySize;
        double fx = std::sin(yaw) * std::cos(pitch), fy = std::sin(pitch), fz = -std::cos(yaw) * std::cos(pitch);
        double rx = std::cos(yaw), rz = std::sin(yaw);
        double ux = -rz * fy, uy = rz * fx - rx * fz, uz = rx * fy;
        double focal = (disp.y * 0.5) / std::tan(fov * 3.14159265 / 360.0);
        game::Vec3 me = c; tp::PlayerPos(me);
        const float k = ui::S(), m = 46 * k;
        for (auto& w : wps) {
            if (w.site != site) continue;
            double dx = w.p.x - c.x, dy = w.p.y + 2.0 - c.y, dz = w.p.z - c.z;
            double X = dx * rx + dz * rz, Y = dx * ux + dy * uy + dz * uz, Z = dx * fx + dy * fy + dz * fz;
            float sx = 0, sy = 0; bool on = false;
            if (Z > 0.5) {
                sx = float(disp.x * 0.5 + X / Z * focal); sy = float(disp.y * 0.5 - Y / Z * focal);
                on = sx > m && sx < disp.x - m && sy > m && sy < disp.y - m;
            }
            if (!on) {
                double ax = X, ay = -Y, len = std::sqrt(ax * ax + ay * ay);
                if (len < 1e-6) { ax = 0; ay = 1; len = 1; }
                ax /= len; ay /= len;
                double tx = std::fabs(ax) > 1e-6 ? (disp.x * 0.5 - m) / std::fabs(ax) : 1e12, ty = std::fabs(ay) > 1e-6 ? (disp.y * 0.5 - m) / std::fabs(ay) : 1e12;
                double t = tx < ty ? tx : ty;
                sx = float(disp.x * 0.5 + ax * t); sy = float(disp.y * 0.5 + ay * t);
            }
            double dist = std::sqrt((w.p.x - me.x) * (w.p.x - me.x) + (w.p.z - me.z) * (w.p.z - me.z));
            char line[192];
            if (ui::Mph()) snprintf(line, sizeof line, T("%d   %.0f yd"), w.no, dist * 1.0936);
            else snprintf(line, sizeof line, "%d   %.0f m", w.no, dist);
            ui::Font f(ui::bold, ui::kSmall + 1.0f);
            ImVec2 ts = ImGui::CalcTextSize(line);
            ImVec2 a(float(int(sx - ts.x * 0.5f - 8)), float(int(sy - ts.y - 14))), b(a.x + ts.x + 16, a.y + ts.y + 8);
            dl->AddRectFilled(a, b, ui::kRed);
            dl->AddRect(a, b, ui::kInk, 0, 0, 1.5f);
            if (on) dl->AddTriangleFilled(ImVec2(sx - 5, b.y), ImVec2(sx + 5, b.y), ImVec2(sx, b.y + 7), ui::kRed);
            dl->AddText(ImVec2(a.x + 8, a.y + 4), ui::kPaperTop, line);
        }
    }

    void Build() {
        builtFor = 0;
        if (!game::MapRect(x0, z0, x1, z1)) return;
        h.assign(N * N, 0.0f);
        lo = 1e9f; hi = -1e9f;
        for (int j = 0; j < N; ++j)
            for (int i = 0; i < N; ++i) {
                float y = 0;
                game::GroundHeight(x0 + (i + 0.5) * (x1 - x0) / N, z0 + (j + 0.5) * (z1 - z0) / N, y);
                h[j * N + i] = y;
                if (y < lo) lo = y;
                if (y > hi) hi = y;
            }
        if (hi - lo < 1) hi = lo + 1;
        builtFor = game::Session();
        builtAt = GetTickCount64();
    }

    static ImU32 Shade(float t, float light) {
        // the colours of the game's own map: woods green low down, grass, then the bare tan of the high ground
        float r, g, b;
        if (t < 0.5f) { float k = t / 0.5f; r = 0.36f + 0.28f * k; g = 0.56f + 0.16f * k; b = 0.30f + 0.10f * k; }
        else { float k = (t - 0.5f) / 0.5f; r = 0.64f + 0.24f * k; g = 0.72f + 0.08f * k; b = 0.40f + 0.18f * k; }
        auto c = [&](float v) { v *= light; return v < 0 ? 0 : v > 1 ? 1 : v; };
        return ImGui::ColorConvertFloat4ToU32(ImVec4(c(r), c(g), c(b), 1));
    }

    void Draw() override {
        if (!game::Session()) { ui::Hint("Load into a site to use this."); return; }
        if (builtFor != game::Session() || GetTickCount64() - builtAt > 15000) Build();
        if (h.empty()) { ui::Hint("No height field for this site."); return; }

        ui::Hint("Click: teleport there. Right click: put a waypoint down, or take one away. Dots: machines, diamonds: saved "
                 "spots, red arrow: you. North is up. %.0f x %.0f m.", x1 - x0, z1 - z0);

        // fit the card's width, and keep it short enough for small screens
        float aspect = float((z1 - z0) / (x1 - x0));
        // the page's whole width less a scrollbar, whether one shows or not: a width that followed the
        // scrollbar would make the map taller, then shorter, every other frame
        float wfit = ImGui::GetWindowWidth() - ImGui::GetStyle().ScrollbarSize - 2;
        float hmax = ImGui::GetIO().DisplaySize.y * 0.5f;
        if (wfit * aspect > hmax) wfit = hmax / aspect;
        ImVec2 sz(wfit, wfit * aspect);
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (ImGui::GetContentRegionAvail().x - sz.x) * 0.5f);
        ImVec2 o = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##map", sz);
        bool hovered = ImGui::IsItemHovered();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        float cw = sz.x / N, ch = sz.y / N;
        for (int j = 0; j < N; ++j)
            for (int i = 0; i < N; ++i) {
                float y = h[j * N + i];
                float east = h[j * N + (i + 1 < N ? i + 1 : i)], south = h[(j + 1 < N ? j + 1 : j) * N + i];
                float light = 1.0f + 0.08f * ((y - east) + (y - south));          // light from the north-west
                ImVec2 a(o.x + i * cw, o.y + j * ch);
                dl->AddRectFilled(a, ImVec2(a.x + cw + 0.5f, a.y + ch + 0.5f), Shade((y - lo) / (hi - lo), light));
            }
        dl->AddRect(ImVec2(o.x - 1, o.y - 1), ImVec2(o.x + sz.x + 1, o.y + sz.y + 1), ui::kInk, 0, 0, 2.0f * ui::S());

        auto toScreen = [&](double x, double z) { return ImVec2(o.x + float((x - x0) / (x1 - x0)) * sz.x, o.y + float((z - z0) / (z1 - z0)) * sz.y); };
        ImVec2 mouse = ImGui::GetIO().MousePos;
        const char* hoverName = nullptr; char nameBuf[64];

        size_t self = game::PlayerMachine();
        for (size_t i = 0, n = game::MachineCount(); i < n; ++i) {
            if (i == self || !game::Machine(i)) continue;
            char name[64];
            if (!game::MachineName(i, name, sizeof name) || !strncmp(name, "walker", 6)) continue;
            game::Vec3 p;
            if (!game::MachinePos(i, p) || std::fabs(p.x) + std::fabs(p.z) < 0.01 || p.x < x0 || p.x > x1 || p.z < z0 || p.z > z1) continue;
            ImVec2 s = toScreen(p.x, p.z);
            dl->AddCircleFilled(s, 4.5f, ui::kPaperTop);
            dl->AddCircle(s, 4.5f, ui::kInk, 0, 1.6f);
            if (hovered && (mouse.x - s.x) * (mouse.x - s.x) + (mouse.y - s.y) * (mouse.y - s.y) < 49) { strcpy(nameBuf, name); hoverName = nameBuf; }
        }

        // saved spots (Move, Teleport) and this site's waypoints
        int overSpot = -1, overWp = -1;
        auto over = [&](ImVec2 s, float r) { return hovered && (mouse.x - s.x) * (mouse.x - s.x) + (mouse.y - s.y) * (mouse.y - s.y) < r * r; };
        const float kk = ui::S();
        auto& spots = tp::Spots();
        for (int i = 0; i < int(spots.size()); ++i) {
            if (!tp::SpotHere(spots[i])) continue;
            const game::Vec3& p = spots[i].p;
            if (p.x < x0 || p.x > x1 || p.z < z0 || p.z > z1) continue;
            ImVec2 s = toScreen(p.x, p.z); float r = 6 * kk;
            dl->AddQuadFilled(ImVec2(s.x, s.y - r), ImVec2(s.x + r, s.y), ImVec2(s.x, s.y + r), ImVec2(s.x - r, s.y), ui::kInk);
            dl->AddQuad(ImVec2(s.x, s.y - r), ImVec2(s.x + r, s.y), ImVec2(s.x, s.y + r), ImVec2(s.x - r, s.y), ui::kPaperTop, 1.2f);
            if (over(s, r + 3)) overSpot = i;
        }
        for (int i = 0; i < int(wps.size()); ++i) {
            if (wps[i].site != site) continue;
            ImVec2 s = toScreen(wps[i].p.x, wps[i].p.z); float r = 8 * kk;
            dl->AddCircleFilled(s, r, ui::kRed);
            dl->AddCircle(s, r, ui::kInk, 0, 1.6f);
            char no[8]; snprintf(no, sizeof no, "%d", wps[i].no);
            ui::Font f(ui::bold, ui::kSmall - 1.0f);
            ImVec2 ts = ImGui::CalcTextSize(no);
            dl->AddText(ImVec2(s.x - ts.x * 0.5f, s.y - ts.y * 0.5f), ui::kPaperTop, no);
            if (over(s, r + 3)) overWp = i;
        }

        game::Vec3 me; game::Vec3 c; float yaw = 0, pitch = 0;
        if (tp::PlayerPos(me)) {
            game::Camera(c, yaw, pitch);
            ImVec2 s = toScreen(me.x, me.z);
            float fx = std::sin(yaw), fz = -std::cos(yaw);                  // screen y grows with z
            ImVec2 tip(s.x + fx * 11, s.y + fz * 11), l(s.x - fz * 6 - fx * 5, s.y + fx * 6 - fz * 5), r(s.x + fz * 6 - fx * 5, s.y - fx * 6 - fz * 5);
            dl->AddTriangleFilled(tip, l, r, ui::kRed);
            dl->AddTriangle(tip, l, r, ui::kInk, 1.5f);
        }

        if (hovered) {
            double wx = x0 + (mouse.x - o.x) / sz.x * (x1 - x0), wz = z0 + (mouse.y - o.y) / sz.y * (z1 - z0);
            float gy = 0; game::GroundHeight(wx, wz, gy);
            if (overWp >= 0) ImGui::SetTooltip(T("Waypoint %d: click to go there, right click to take it away"), wps[overWp].no);
            else if (overSpot >= 0) ImGui::SetTooltip(T("%s (saved spot): click to go there"), spots[overSpot].name.c_str());
            else if (hoverName) ImGui::SetTooltip("%s", hoverName);
            else ImGui::SetTooltip(T("%.0f, %.0f  (height %.1f)"), wx, wz, gy);
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                const char* why; bool ok;
                if (overSpot >= 0 && overWp < 0) {
                    ok = tp::GoToSpot(spots[overSpot], &why);
                    if (ok) snprintf(note, sizeof note, T("teleported to %s"), spots[overSpot].name.c_str());
                } else {
                    if (overWp >= 0) { wx = wps[overWp].p.x; wz = wps[overWp].p.z; game::GroundHeight(wx, wz, gy); }
                    ok = tp::Player({ wx, gy, wz }, true, &why);
                    if (ok && overWp >= 0) snprintf(note, sizeof note, T("teleported to waypoint %d"), wps[overWp].no);
                    else if (ok) snprintf(note, sizeof note, T("teleported to %.0f, %.0f"), wx, wz);
                }
                if (!ok) snprintf(note, sizeof note, T("teleport failed: %s"), why);
            } else if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
                if (overWp >= 0) {
                    snprintf(note, sizeof note, T("waypoint %d taken away"), wps[overWp].no);
                    wps.erase(wps.begin() + overWp); SaveWaypoints();
                } else AddWaypoint(wx, wz);
            }
        }

        int n = Count();
        char label[128]; snprintf(label, sizeof label, n == 1 ? T("1 waypoint") : T("%d waypoints"), n);
        const float gap = 5 * kk;
        ui::Row(label, ui::ButtonWidth("Where I stand") + gap + ui::ButtonWidth("Clear all") + gap + ui::ButtonWidth("Redraw map"));
        if (ui::Button("Where I stand") && tp::PlayerPos(me)) AddWaypoint(me.x, me.z);
        ImGui::SameLine(0, gap);
        ImGui::BeginDisabled(n == 0);
        if (ui::Button("Clear all")) {
            for (size_t i = wps.size(); i-- > 0; ) if (wps[i].site == site) wps.erase(wps.begin() + i);
            SaveWaypoints(); snprintf(note, sizeof note, T("waypoints cleared"));
        }
        ImGui::EndDisabled();
        ImGui::SameLine(0, gap);
        if (ui::Button("Redraw map")) Build();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("Reads the ground again (it also redraws itself every 15 s), after digging or blasting."));
        ui::Toggle("Show waypoints in the world", &inWorld, "A red tag with its number and distance; at the screen's edge when it is out of view.");
        if (note[0]) ui::Note("%s", note);
    }
};

REGISTER_FEATURE(Map);
