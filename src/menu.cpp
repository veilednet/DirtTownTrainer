#include "menu.h"
#include "paths.h"
#include "feature.h"
#include "game.h"
#include "ui.h"
#include "settings.h"
#include "keys.h"
#include "lang.h"
#include "version.h"
#include <windows.h>
#include "imgui.h"
#include <cstring>
#include <cmath>
#include <cstdio>
#include <string>
#include "log.h"

namespace {
    bool g_visible = false;                 // closed at launch: the "Trainer ready" note names the key that opens it
    const char* kTabs[] = { "Money", "Move", "Vehicle", "World", "Game" };
    int g_tab = 0;
    int g_page[IM_ARRAYSIZE(kTabs)] = {};      // per tab: which feature's page is showing
    float g_pageH = 300, g_chromeH = 260;      // measured last frame: the page's content, and everything around it
    bool g_settingsLoaded = false;
    ULONGLONG g_lastSave = 0;

    void SaveAll() {
        for (Feature* f : Features()) f->SaveSettings();
        settings::Set("menu.tab", float(g_tab));
        for (int t = 0; t < int(IM_ARRAYSIZE(kTabs)); ++t) {
            char key[32]; snprintf(key, sizeof key, "menu.page.%d", t);
            settings::Set(key, float(g_page[t]));
        }
        settings::Flush();
    }
}

namespace menu {
    bool Visible() { return g_visible; }
    void Toggle() { g_visible = !g_visible; ImGui::GetIO().MouseDrawCursor = g_visible; }

    // the folder with the game's fonts (mods\internal\assets\fonts), found from where this module sits
    // (wide paths: a user or game folder with any letters works; ImGui gets them as UTF-8 and opens them wide)
    static std::wstring FontDir() {
        std::wstring d = paths::ModuleDir() + L"x";       // ...\folder\x: the loop cuts the last part first
        for (int up = 0; up < 4; ++up) {                 // build\loaded\x.dll -> build\loaded -> build -> mods\internal
            size_t cut = d.find_last_of(L"\\/");
            if (cut == std::wstring::npos) break;
            d.resize(cut);
            std::wstring dir = d + L"\\assets\\fonts\\";
            if (GetFileAttributesW((dir + L"Roboto-Bold.ttf").c_str()) != INVALID_FILE_ATTRIBUTES) return dir;
        }
        return L"";
    }

    void Style() {
        ImGuiIO& io = ImGui::GetIO();
        // The game's own faces: Roboto for headings and labels, Courier Prime for figures. Each use has its
        // own letter spacing, as on the game's pages. Without the files it falls back to Windows fonts.
        std::wstring dir = FontDir();
        wchar_t win[MAX_PATH] = L"C:\\Windows";
        GetWindowsDirectoryW(win, MAX_PATH);
        auto load = [&](const wchar_t* file, const wchar_t* fallback, float size, float spacing) -> ImFont* {
            ImFontConfig cfg; cfg.OversampleH = 2; cfg.GlyphExtraAdvanceX = spacing;
            std::wstring p = dir.empty() ? std::wstring(win) + L"\\Fonts\\" + fallback : dir + file;
            if (GetFileAttributesW(p.c_str()) == INVALID_FILE_ATTRIBUTES) return nullptr;
            return io.Fonts->AddFontFromFileTTF(paths::Utf8(p).c_str(), size, &cfg);
        };
        ui::label = load(L"Roboto-Regular.ttf", L"segoeui.ttf", ui::kLabel, 0.55f);
        ui::fine = load(L"Roboto-Regular.ttf", L"segoeui.ttf", ui::kSmall, 0.75f);
        ui::bold = load(L"Roboto-Bold.ttf", L"segoeuib.ttf", ui::kSection, 0.6f);
        ui::caps = load(L"Roboto-Bold.ttf", L"segoeuib.ttf", ui::kCaps, 1.0f);
        ui::black = load(L"Roboto-Black.ttf", L"seguibl.ttf", ui::kTitle, 1.3f);
        ui::mono = load(L"CourierPrime-Regular.ttf", L"consola.ttf", ui::kMono, 0.0f);
        ui::monoBold = load(L"CourierPrime-Bold.ttf", L"consolab.ttf", ui::kMono, 0.0f);
        // Courier Prime has no Cyrillic or Vietnamese letters: Roboto stands in for those (Japanese, Korean and
        // Chinese come from the game's data.pack when the game is in one of them, lang.cpp)
        for (ImFont* f : { ui::mono, ui::monoBold }) {
            if (!f || dir.empty()) continue;
            ImFontConfig cfg; cfg.MergeMode = true; cfg.DstFont = f; cfg.OversampleH = 2;
            io.Fonts->AddFontFromFileTTF(paths::Utf8(dir + L"Roboto-Regular.ttf").c_str(), f->LegacySize, &cfg);
        }
        if (ui::label) io.FontDefault = ui::label;
        Log(dir.empty() ? "fonts: assets\\fonts not found, using Windows fonts" : "fonts: the game's, from %s", paths::Utf8(dir).c_str());

        // ink on paper: no rounding anywhere, ink frames, nothing glows
        ImGuiStyle& s = ImGui::GetStyle();
        s.WindowRounding = s.ChildRounding = s.FrameRounding = s.GrabRounding = s.PopupRounding = s.TabRounding = s.ScrollbarRounding = 0;
        s.WindowBorderSize = 0; s.ChildBorderSize = 0; s.TabBorderSize = 0;
        s.SeparatorTextBorderSize = 1; s.SeparatorTextPadding = ImVec2(0, 4);
        const ImVec4 ink = ImGui::ColorConvertU32ToFloat4(ui::kInk), none(0, 0, 0, 0);
        auto inkA = [&](float a) { return ImVec4(ink.x, ink.y, ink.z, a); };
        ImVec4* c = s.Colors;
        c[ImGuiCol_Text] = ink;
        c[ImGuiCol_TextDisabled] = ImGui::ColorConvertU32ToFloat4(ui::kMuted);
        c[ImGuiCol_WindowBg] = none;                       // the sheet is drawn by hand (gradient, rules, shadow)
        c[ImGuiCol_ChildBg] = none;
        c[ImGuiCol_PopupBg] = ImGui::ColorConvertU32ToFloat4(ui::kPaperTop);
        c[ImGuiCol_Border] = ink;
        c[ImGuiCol_FrameBg] = inkA(0.07f); c[ImGuiCol_FrameBgHovered] = inkA(0.11f); c[ImGuiCol_FrameBgActive] = inkA(0.14f);
        c[ImGuiCol_Button] = none; c[ImGuiCol_ButtonHovered] = inkA(0.11f); c[ImGuiCol_ButtonActive] = inkA(0.25f);
        c[ImGuiCol_Header] = inkA(0.08f); c[ImGuiCol_HeaderHovered] = inkA(0.12f); c[ImGuiCol_HeaderActive] = inkA(0.18f);
        c[ImGuiCol_CheckMark] = ImGui::ColorConvertU32ToFloat4(ui::kRed);
        c[ImGuiCol_SliderGrab] = c[ImGuiCol_SliderGrabActive] = ImGui::ColorConvertU32ToFloat4(ui::kRed);
        c[ImGuiCol_Separator] = ImGui::ColorConvertU32ToFloat4(ui::kRule);
        c[ImGuiCol_TextSelectedBg] = inkA(0.22f);
        c[ImGuiCol_TableHeaderBg] = none; c[ImGuiCol_TableRowBg] = none; c[ImGuiCol_TableRowBgAlt] = inkA(0.035f);
        c[ImGuiCol_TableBorderLight] = ImGui::ColorConvertU32ToFloat4(ui::kRule); c[ImGuiCol_TableBorderLight].w = 0.55f;
        c[ImGuiCol_TableBorderStrong] = ImGui::ColorConvertU32ToFloat4(ui::kRule);
        c[ImGuiCol_ScrollbarBg] = inkA(0.05f);
        c[ImGuiCol_ScrollbarGrab] = inkA(0.30f); c[ImGuiCol_ScrollbarGrabHovered] = inkA(0.45f); c[ImGuiCol_ScrollbarGrabActive] = inkA(0.60f);
        c[ImGuiCol_ResizeGrip] = none; c[ImGuiCol_ResizeGripHovered] = inkA(0.2f); c[ImGuiCol_ResizeGripActive] = inkA(0.35f);
        c[ImGuiCol_NavCursor] = none;
    }

    // every measure follows the menu size
    static void Metrics(float k) {
        ImGuiStyle& s = ImGui::GetStyle();
        auto r = [k](float v) { return float(int(v * k + 0.5f)); };
        s.WindowPadding = ImVec2(r(26), r(20));
        s.FramePadding = ImVec2(r(9), r(6.5f));            // with the 17 px label face: 30 px rows, like the game's
        s.ItemSpacing = ImVec2(r(8), r(6));
        s.ItemInnerSpacing = ImVec2(r(8), r(5));
        s.CellPadding = ImVec2(r(6), r(4));
        s.ScrollbarSize = r(9);
        s.GrabMinSize = r(12);
        s.FrameBorderSize = r(2) < 1 ? 1 : r(2);
        s.PopupBorderSize = r(1.5f) < 1 ? 1 : r(1.5f);
        s.WindowMinSize = ImVec2(r(200), r(200));
    }

    void SetTab(int tab) { if (tab >= 0 && tab < int(IM_ARRAYSIZE(kTabs))) g_tab = tab; }

    static int Pages(int tab, Feature** out, int max) {
        int n = 0;
        for (Feature* f : Features()) if (!strcmp(f->Tab(), kTabs[tab]) && n < max) out[n++] = f;
        return n;
    }
    int PageCount(int tab) { Feature* f[16]; return tab >= 0 && tab < int(IM_ARRAYSIZE(kTabs)) ? Pages(tab, f, 16) : 0; }
    void SetPage(int tab, int page) { if (tab >= 0 && tab < int(IM_ARRAYSIZE(kTabs)) && page >= 0) g_page[tab] = page; }
    const char* PageName(int tab, int page) { Feature* f[16]; int n = PageCount(tab) ? Pages(tab, f, 16) : 0; return page >= 0 && page < n ? f[page]->Page() : ""; }

    // the row of pages under the tabs: plain capitals, the open one in ink with the red pen under it
    static void PageRow(Feature** pages, int n, int* sel, float k) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ui::Font f(ui::caps, ui::kCaps);
        float gap = 16 * k, h = ImGui::GetTextLineHeight() + 9 * k;
        ImGui::Dummy(ImVec2(0, 1 * k));
        for (int i = 0; i < n; ++i) {
            char up[128]; ui::Caps(pages[i]->Page(), up, sizeof up);
            ImVec2 ts = ImGui::CalcTextSize(up);
            if (i) ImGui::SameLine(0, gap);
            ImVec2 p = ImGui::GetCursorScreenPos();
            ImGui::PushID(i);
            if (ImGui::InvisibleButton("##pg", ImVec2(ts.x, h))) *sel = i;
            bool hov = ImGui::IsItemHovered();
            ImGui::PopID();
            char badge[128];
            bool on = pages[i]->Badge(badge, sizeof badge);
            dl->AddText(ImVec2(p.x, p.y + 3 * k), i == *sel || hov ? ui::kInk : ui::kMuted, up);
            if (i == *sel) ui::Underline(dl, p.x, p.x + ts.x, p.y + 3 * k + ts.y + 1 * k);
            else if (on) dl->AddCircleFilled(ImVec2(p.x + ts.x + 5 * k, p.y + 6 * k), 2.5f * k, ui::kRed);   // something on that page is switched on
        }
    }

    void Tick() {
        if (!g_settingsLoaded) {
            g_settingsLoaded = true;
            for (Feature* f : Features()) f->LoadSettings();
            g_tab = int(settings::F("menu.tab", 0));
            if (g_tab < 0 || g_tab >= int(IM_ARRAYSIZE(kTabs))) g_tab = 0;
            for (int t = 0; t < int(IM_ARRAYSIZE(kTabs)); ++t) {
                char key[32]; snprintf(key, sizeof key, "menu.page.%d", t);
                g_page[t] = int(settings::F(key, 0));
            }
        }
        game::Update();
        for (Feature* f : Features()) f->Tick();
        if (GetTickCount64() - g_lastSave > 2000) { g_lastSave = GetTickCount64(); SaveAll(); }
    }

    void Shutdown() {
        SaveAll();
        for (Feature* f : Features()) f->Shutdown();
    }

    bool WantsOverlay() {
        if (ui::ToastsActive()) return true;
        for (Feature* f : Features()) if (f->OverlayActive()) return true;
        return false;
    }

    void ResetAll() {
        for (Feature* f : Features()) f->Reset();
        ui::Toast("Everything switched off");
    }

    float Scale() {
        // until a size is picked, one that suits the screen: 100% at 1080p, larger on 1440p and 4K
        float s = settings::F("menu.scale", -1.0f);
        if (s < 0) {
            float h = ImGui::GetCurrentContext() ? ImGui::GetIO().DisplaySize.y : 0.0f;
            if (h <= 0) h = 1080.0f;
            s = h < 800 ? 0.8f : h < 1300 ? 1.0f : h < 1700 ? 1.25f : h < 2000 ? 1.5f : 2.0f;
        }
        return s < 0.8f ? 0.8f : s > 2.0f ? 2.0f : s;
    }

    // the clipboard's metal clip, half on the sheet and half above it
    static void DrawClip(ImDrawList* dl, float cx, float top, float w, float k) {
        float x0 = float(int(cx - w * 0.5f)), x1 = float(int(cx + w * 0.5f));
        float y0 = top - 23 * k, y1 = top + 14 * k, lip = top + 21 * k;
        dl->AddRectFilled(ImVec2(x0 + 2 * k, y0 + 4 * k), ImVec2(x1 + 3 * k, lip + 4 * k), IM_COL32(0, 0, 0, 36), 4 * k);     // its shadow
        dl->AddRectFilled(ImVec2(x0, y1 - 4 * k), ImVec2(x1, lip), IM_COL32(172, 164, 128, 255), 5 * k, ImDrawFlags_RoundCornersBottom);
        dl->AddRectFilledMultiColor(ImVec2(x0, y0), ImVec2(x1, y1), IM_COL32(158, 155, 147, 255), IM_COL32(158, 155, 147, 255),
                                    IM_COL32(118, 115, 108, 255), IM_COL32(118, 115, 108, 255));
        dl->AddLine(ImVec2(x0, y0 + 0.5f), ImVec2(x1, y0 + 0.5f), IM_COL32(190, 188, 180, 255));
        float in = w * 0.085f, sy = y0 + 13 * k;
        dl->AddRectFilled(ImVec2(x0 + in, sy), ImVec2(x1 - in, sy + 5 * k), IM_COL32(88, 86, 80, 255), 2.5f * k);
    }

    void Draw() {
        const float scale = Scale();
        ImGui::GetStyle().FontScaleMain = scale;
        Metrics(scale);
        for (Feature* f : Features()) f->Overlay();
        ui::DrawToasts();
        if (!g_visible) return;
        const ImVec2 disp = ImGui::GetIO().DisplaySize;
        const float want = 540.0f * scale, clipRoom = 26.0f * scale;
        const float w = disp.x < want + 60 ? disp.x - 20 : want;
        const float maxH = disp.y * 0.9f;
        ImGui::SetNextWindowPos(ImVec2(settings::F("menu.x", 40), settings::F("menu.y", 60)), ImGuiCond_FirstUseEver);   // where it was left
        // the sheet is as tall as the open page needs, so a page is read whole; only a page longer than
        // the screen scrolls
        float wantH = g_chromeH + g_pageH;
        ImGui::SetNextWindowSize(ImVec2(w, wantH > maxH ? maxH : wantH), ImGuiCond_Always);
        if (!ImGui::Begin("##trainer", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollWithMouse)) { ImGui::End(); return; }

        // keep the whole sheet (and its clip) on screen
        ImVec2 pos = ImGui::GetWindowPos(), sz = ImGui::GetWindowSize();
        ImVec2 fix(pos.x < 0 ? 0 : pos.x + sz.x > disp.x ? disp.x - sz.x : pos.x, pos.y < clipRoom ? clipRoom : pos.y + sz.y > disp.y ? disp.y - sz.y : pos.y);
        if (fix.x != pos.x || fix.y != pos.y) ImGui::SetWindowPos(fix);
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) { settings::Set("menu.x", float(int(fix.x))); settings::Set("menu.y", float(int(fix.y))); }

        const float k = scale;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
        dl->PushClipRectFullScreen();
        ui::Paper(dl, wp, ImVec2(wp.x + ws.x, wp.y + ws.y));
        DrawClip(dl, wp.x + ws.x * 0.5f, wp.y, ws.x * 0.24f, k);
        dl->PopClipRect();

        // title, the red cross that puts the sheet away, and the heavy rule under them
        ImGui::Dummy(ImVec2(0, 4 * k));
        {
            ui::Font f(ui::black, ui::kTitle);
            char up[64]; ImGui::TextUnformatted(ui::Caps("Trainer", up, sizeof up));
        }
        {
            ImVec2 back = ImGui::GetCursorScreenPos();
            float c = 22 * k;
            ImVec2 a(wp.x + ws.x - ImGui::GetStyle().WindowPadding.x - c, wp.y + ImGui::GetStyle().WindowPadding.y + 8 * k);
            ImGui::SetCursorScreenPos(a);
            if (ImGui::InvisibleButton("##close", ImVec2(c, c))) Toggle();
            bool hov = ImGui::IsItemHovered();
            if (hov) ImGui::SetTooltip(T("Put the trainer away (%s brings it back)"), keys::Name(keys::Menu));
            float in = hov ? 2 * k : 3.5f * k;
            dl->AddLine(ImVec2(a.x + in, a.y + in), ImVec2(a.x + c - in, a.y + c - in), ui::kRed, 4.2f * k);
            dl->AddLine(ImVec2(a.x + c - in, a.y + in), ImVec2(a.x + in, a.y + c - in), ui::kRed, 4.2f * k);
            ImGui::SetCursorScreenPos(back);
        }
        {
            ImVec2 p = ImGui::GetCursorScreenPos();
            float full = ImGui::GetContentRegionAvail().x, t = float(int(3 * k + 0.5f));
            dl->AddRectFilled(p, ImVec2(p.x + full, p.y + t), ui::kInk);
            ImGui::Dummy(ImVec2(full, t + 3 * k));
        }

        // under the rule: where you are on the left, the balance (as the game notes it) on the right
        double bal = 0;
        bool attached = game::Session() && game::ReadDouble(game::B().balance, bal);
        {
            ImVec2 p = ImGui::GetCursorScreenPos();
            float full = ImGui::GetContentRegionAvail().x;
            if (!attached && !game::Ready() && !game::PreviewMode()) ui::Warn("GAME VERSION NOT SUPPORTED \xC2\xB7 THE TRAINER STAYS OFF");
            else ui::Dim(attached ? "IN A SITE" : "NOT IN A SITE \xC2\xB7 LOAD ONE TO START");
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("%s\ngame build: %s"), T(game::Status()), game::BuildName());
            if (attached) {
                char m[48]; ui::Money(bal, m, sizeof m);
                float mw, lw, mh;
                { ui::Font f(ui::bold, ui::kSection); ImVec2 ts = ImGui::CalcTextSize(m); mw = ts.x; mh = ts.y; }
                { ui::Font f(ui::label, ui::kLabel * 0.94f); lw = ImGui::CalcTextSize(T("Balance: ")).x; }
                float x = p.x + full - mw - 8 * k, y = p.y - 1 * k;
                { ui::Font f(ui::label, ui::kLabel * 0.94f); dl->AddText(ImVec2(x - lw, y + 1 * k), ui::kInk, T("Balance: ")); }
                { ui::Font f(ui::bold, ui::kSection); dl->AddText(ImVec2(x, y), ui::kInk, m); }
                ui::Underline(dl, x, x + mw, y + mh - 1 * k);
            }
            ImGui::Dummy(ImVec2(0, 5 * k));
        }

        // what is switched on right now: inked tags; a click opens the page it is on
        {
            ImVec2 at = ImGui::GetCursorScreenPos();
            float maxX = at.x + ImGui::GetContentRegionAvail().x, x = at.x, y = at.y, h = 0;
            int shown = 0;
            ui::Font f(ui::caps, ui::kCaps * 0.86f);
            for (Feature* ft : Features()) {
                char b[128];
                if (!ft->Badge(b, sizeof b)) continue;
                char tb[128]; snprintf(tb, sizeof tb, "%s", T(b));
                ImVec2 ts = ImGui::CalcTextSize(tb);
                float tw = ts.x + 14 * k; h = ts.y + 7 * k;
                if (x + tw > maxX && x > at.x) { x = at.x; y += h + 4 * k; }
                ImGui::SetCursorScreenPos(ImVec2(x, y));
                ImGui::PushID(ft);
                const bool go = ImGui::InvisibleButton("##tag", ImVec2(tw, h)), over = ImGui::IsItemHovered();
                ImGui::PopID();
                if (go) for (int t = 0; t < int(IM_ARRAYSIZE(kTabs)); ++t) {
                    Feature* on[16]; const int c = Pages(t, on, 16);
                    for (int i = 0; i < c; ++i) if (on[i] == ft) { g_tab = t; g_page[t] = i; }
                }
                dl->AddRectFilled(ImVec2(x, y), ImVec2(x + tw, y + h), over ? ui::kRed : ui::kInk);
                dl->AddText(ImVec2(x + 7 * k, y + 3.5f * k), ui::kPaper, tb);
                x += tw + 5 * k; ++shown;
            }
            ImGui::SetCursorScreenPos(at);
            if (shown) ImGui::Dummy(ImVec2(1, y - at.y + h + 3 * k));
        }

        ui::Segmented("##tabs", kTabs, int(IM_ARRAYSIZE(kTabs)), &g_tab);
        Feature* pages[16];
        int n = Pages(g_tab, pages, 16);
        int& page = g_page[g_tab];
        if (page < 0 || page >= n) page = 0;
        if (n > 1) PageRow(pages, n, &page, k);
        float footer = ImGui::GetTextLineHeightWithSpacing() + 10 * k;
        float pageTop = ImGui::GetCursorPosY();
        ImGui::BeginChild("##page", ImVec2(0, -footer), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
        if (n) {
            Feature* f = pages[page];
            ImGui::PushID(f);
            ui::Section(f->Name(), f->Key());
            // on a game version it does not know only the Game tab does anything: say so once, and which version it is
            if (!attached && !game::Ready() && !game::PreviewMode() && strcmp(f->Tab(), "Game"))
                ui::Hint("This game build is not one the trainer knows (%s).", game::BuildName());
            else f->Draw();
            ImGui::Dummy(ImVec2(0, 2 * k));
            ImGui::PopID();
        }
        g_pageH = ImGui::GetCursorPosY();                       // the page's whole content, scrolled or not
        ImGui::EndChild();
        g_chromeH = pageTop + footer + ImGui::GetStyle().WindowPadding.y + 2 * k;

        // the thin pencil rule and the small print, as at the foot of the game's settings page
        {
            ImVec2 p = ImGui::GetCursorScreenPos();
            float full = ImGui::GetContentRegionAvail().x;
            dl->AddRectFilled(ImVec2(p.x, p.y + 2 * k), ImVec2(p.x + full, p.y + 2 * k + (k < 1.25f ? 1.0f : 2.0f)), ui::kRule);
            ImGui::Dummy(ImVec2(full, 6 * k));
            const ImVec2 line = ImGui::GetCursorScreenPos();
            if (keys::On()) {
                char foot[256];
                snprintf(foot, sizeof foot, T("Dirt Town trainer \xC2\xB7 %s puts it away \xC2\xB7 %s switches everything off"), keys::Name(keys::Menu), keys::Tag(keys::AllOff));
                ui::Dim("%s", keys::Tidy(foot));
            }
            else ui::Dim("Dirt Town trainer \xC2\xB7 %s puts it away \xC2\xB7 hotkeys are off (Game, Keys)", keys::Name(keys::Menu));
            {
                ui::Font f(ui::fine, ui::kSmall);
                const float vw = ImGui::CalcTextSize(TRAINER_VERSION).x;
                if (ImGui::GetItemRectMax().x + 12 * k < line.x + full - vw)
                    dl->AddText(ImVec2(line.x + full - vw, line.y), ui::kMuted, TRAINER_VERSION);
            }
        }
        ImGui::End();
    }
}
