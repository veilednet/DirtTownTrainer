#include "ui.h"
#include "settings.h"
#include "lang.h"
#include <windows.h>
#include "imgui_internal.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cmath>

namespace ui {
    ImFont *black = nullptr, *bold = nullptr, *caps = nullptr, *label = nullptr, *fine = nullptr, *mono = nullptr, *monoBold = nullptr;

    float S() { return ImGui::GetStyle().FontScaleMain; }

    ImU32 Col(ImU32 c, float alpha) {
        ImVec4 v = ImGui::ColorConvertU32ToFloat4(c);
        v.w *= alpha * ImGui::GetStyle().Alpha;
        return ImGui::ColorConvertFloat4ToU32(v);
    }

    Font::Font(ImFont* f, float size) { ImGui::PushFont(f, size); }
    Font::~Font() { ImGui::PopFont(); }

    namespace {
        float RowH() { return std::floor(30.0f * S()); }
        float Px(float v) { float r = std::floor(v * S() + 0.5f); return r < 1.0f ? 1.0f : r; }   // a whole number of pixels

        // the visible part of a label in the player's language ("Stock##hyd" -> "STOCK"), in capitals when asked
        // (any letters: "é" -> "É", "ж" -> "Ж")
        void Visible(const char* text, char* out, size_t n, bool upper) {
            text = T(text);
            const char* end = ImGui::FindRenderedTextEnd(text);
            size_t len = size_t(end - text); if (len >= n) len = n - 1;
            while (len && (text[len] & 0xC0) == 0x80) --len;            // not in the middle of a letter
            memcpy(out, text, len); out[len] = 0;
            if (!upper) return;
            wchar_t w[256];
            int wn = MultiByteToWideChar(CP_UTF8, 0, out, int(len), w, 255);
            if (wn <= 0) return;
            CharUpperBuffW(w, DWORD(wn));
            for (int i = 0; i < wn; ++i) {               // Greek capitals take no accents, and final ς is Σ
                static const wchar_t from[] = L"\x03C2\x0386\x0388\x0389\x038A\x038C\x038E\x038F\x0390\x03B0";
                static const wchar_t to[]   = L"\x03A3\x0391\x0395\x0397\x0399\x039F\x03A5\x03A9\x03AA\x03AB";
                if (const wchar_t* f = wcschr(from, w[i]); f && w[i]) w[i] = to[f - from];
            }
            int bn = WideCharToMultiByte(CP_UTF8, 0, w, wn, out, int(n) - 1, nullptr, nullptr);
            if (bn > 0) out[bn] = 0;
        }

        // an ink frame drawn inside a..b
        void Frame(ImDrawList* dl, ImVec2 a, ImVec2 b, float thick, ImU32 col) {
            float h = thick * 0.5f;
            dl->AddRect(ImVec2(a.x + h, a.y + h), ImVec2(b.x - h, b.y - h), col, 0, 0, thick);
        }
    }

    const char* Caps(const char* text, char* out, size_t n) { Visible(text, out, n, true); return out; }

    void Paper(ImDrawList* dl, ImVec2 a, ImVec2 b, float alpha, bool rules) {
        for (int i = 3; i >= 1; --i)                                   // the sheet's soft shadow, down and to the right
            dl->AddRectFilled(ImVec2(a.x - i + 3, a.y - i + 5), ImVec2(b.x + i + 3, b.y + i + 5), IM_COL32(0, 0, 0, int(20 * alpha)), 3.0f);
        ImU32 top = (kPaperTop & 0x00FFFFFF) | (ImU32(255 * alpha) << 24), bot = (kPaperBot & 0x00FFFFFF) | (ImU32(255 * alpha) << 24);
        dl->AddRectFilledMultiColor(a, b, top, top, bot, bot);
        if (!rules) return;
        float step = 21.0f * S();                                      // the faint upright rules of the game's paper
        for (float x = a.x + step; x < b.x - 2; x += step)
            dl->AddLine(ImVec2(std::floor(x) + 0.5f, a.y), ImVec2(std::floor(x) + 0.5f, b.y), IM_COL32(120, 96, 30, int(13 * alpha)));
    }

    void Leader(ImDrawList* dl, float x0, float x1, float y, float alpha) {
        float step = 5.0f * S(), d = Px(1.4f);
        if (x1 - x0 < step * 3) return;
        ImU32 c = Col(kInk, alpha);
        y = std::floor(y);
        for (float x = std::ceil(x0 / step) * step; x + d <= x1; x += step)      // on one grid, so rows of dots line up
            dl->AddRectFilled(ImVec2(std::floor(x), y), ImVec2(std::floor(x) + d, y + d), c);
    }

    void Underline(ImDrawList* dl, float x0, float x1, float y, float alpha) {
        float w = x1 - x0, s = S();
        ImVec2 pts[5] = { ImVec2(x0 - 4 * s, y + 2.0f * s), ImVec2(x0 + w * 0.25f, y + 3.0f * s), ImVec2(x0 + w * 0.55f, y + 2.8f * s),
                          ImVec2(x0 + w * 0.85f, y + 1.8f * s), ImVec2(x1 + 7 * s, y + 0.2f * s) };
        dl->AddPolyline(pts, 5, Col(kRed, alpha), 0, 2.2f * s);
    }

    const char* Money(double v, char* out, size_t n, bool cents) {
        char digits[40];
        double a = std::fabs(v);
        if (a > 9e15) { snprintf(out, n, "%s$%.3g", v < 0 ? "-" : "", a); return out; }
        unsigned long long whole = (unsigned long long)(cents ? a : a + 0.5);
        int frac = cents ? int((a - double(whole)) * 100 + 0.5) : 0;
        if (frac >= 100) { frac = 0; ++whole; }
        int len = snprintf(digits, sizeof digits, "%llu", whole);
        char grouped[56]; int at = 0;
        for (int i = 0; i < len; ++i) {
            if (i && (len - i) % 3 == 0) grouped[at++] = ' ';
            grouped[at++] = digits[i];
        }
        grouped[at] = 0;
        if (cents) snprintf(out, n, "%s$%s.%02d", v < 0 ? "-" : "", grouped, frac);
        else snprintf(out, n, "%s$%s", v < 0 ? "-" : "", grouped);
        return out;
    }

    // ------------------------------------------------------------------------------------------ headings
    void Section(const char* title, const char* note) {
        ImGui::Dummy(ImVec2(0, 5 * S()));
        ImVec2 p = ImGui::GetCursorScreenPos();
        float full = ImGui::GetContentRegionAvail().x;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        char up[256]; Visible(title, up, sizeof up, true);
        float x = p.x, h;
        {
            Font f(bold, kSection);
            ImVec2 ts = ImGui::CalcTextSize(up);
            dl->AddText(p, Col(kInk), up);
            x += ts.x + 10 * S(); h = ts.y;
        }
        if (note && note[0]) {
            Font f(fine, kSmall);
            ImVec2 ts = ImGui::CalcTextSize(note);
            dl->AddText(ImVec2(x, p.y + h - ts.y - 1.5f * S()), Col(kMuted), note);
            x += ts.x + 10 * S();
        }
        Leader(dl, x, p.x + full, p.y + h * 0.60f);
        ImGui::Dummy(ImVec2(full, h + 3 * S()));
    }

    void Sub(const char* title) {
        ImGui::Dummy(ImVec2(0, 3 * S()));
        ImVec2 p = ImGui::GetCursorScreenPos();
        float full = ImGui::GetContentRegionAvail().x;
        char up[256]; Visible(title, up, sizeof up, true);
        Font f(fine, kSmall);
        ImVec2 ts = ImGui::CalcTextSize(up);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddText(p, Col(kMuted), up);
        Leader(dl, p.x + ts.x + 10 * S(), p.x + full, p.y + ts.y * 0.58f, 0.32f);
        ImGui::Dummy(ImVec2(full, ts.y + 2 * S()));
    }

    // ------------------------------------------------------------------------------------------ rows
    void Row(const char* text, float controlW) {
        text = T(text);
        ImVec2 p = ImGui::GetCursorScreenPos();
        float h = RowH(), full = ImGui::GetContentRegionAvail().x;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        {
            Font f(label, kLabel);
            const char* end = ImGui::FindRenderedTextEnd(text);
            ImVec2 ts = ImGui::CalcTextSize(text, end);
            dl->AddText(ImVec2(p.x, p.y + (h - ts.y) * 0.5f), Col(kInk), text, end);
            Leader(dl, p.x + ts.x + 10 * S(), p.x + full - controlW - 10 * S(), p.y + h * 0.60f);
        }
        ImGui::SetCursorScreenPos(ImVec2(p.x + full - controlW, p.y));
    }

    bool Toggle(const char* text, bool* v, const char* hint) {
        ImGuiWindow* w = ImGui::GetCurrentWindow();
        if (w->SkipItems) return false;
        ImVec2 p = ImGui::GetCursorScreenPos();
        float h = RowH(), full = ImGui::GetContentRegionAvail().x, box = std::floor(h * 0.86f);
        ImGui::PushID(text);
        bool clicked = ImGui::InvisibleButton("##t", ImVec2(full, h));      // the whole row is the target
        ImGui::PopID();
        if (clicked) *v = !*v;
        bool hov = ImGui::IsItemHovered();
        text = T(text);
        ImDrawList* dl = w->DrawList;
        {
            Font f(label, kLabel);
            const char* end = ImGui::FindRenderedTextEnd(text);
            ImVec2 ts = ImGui::CalcTextSize(text, end);
            dl->AddText(ImVec2(p.x, p.y + (h - ts.y) * 0.5f), Col(kInk), text, end);
            Leader(dl, p.x + ts.x + 10 * S(), p.x + full - box - 10 * S(), p.y + h * 0.60f);
        }
        ImVec2 a(p.x + full - box, p.y + std::floor((h - box) * 0.5f)), b(a.x + box, a.y + box);
        if (hov) dl->AddRectFilled(a, b, Col(kInk, 0.09f));
        Frame(dl, a, b, Px(2.0f), Col(kInk));
        if (*v) {                                                          // two strokes of a red pen, not quite square
            float in = box * 0.24f, t = 3.2f * S();
            dl->AddLine(ImVec2(a.x + in, a.y + in * 1.05f), ImVec2(b.x - in, b.y - in), Col(kRed), t);
            dl->AddLine(ImVec2(b.x - in * 0.95f, a.y + in), ImVec2(a.x + in * 1.1f, b.y - in * 0.95f), Col(kRed), t);
        }
        if (hint && hov) ImGui::SetTooltip("%s", T(hint));
        return clicked;
    }

    namespace {
        // how many decimals the format prints ("%.2f" -> 2), for rounding what a drag gives
        int Decimals(const char* fmt) {
            const char* p = strstr(fmt, "%.");
            return p && p[2] >= '0' && p[2] <= '9' ? p[2] - '0' : 2;
        }

        // the game's slider: a ruler with eleven ticks and a red pen mark, the value typed beside it
        bool Ruler(const char* text, float* v, float lo, float hi, const char* fmt, bool log, const float* normal) {
            ImGuiWindow* w = ImGui::GetCurrentWindow();
            if (w->SkipItems) return false;
            ImGui::PushID(text);
            float s = S(), h = RowH(), full = ImGui::GetContentRegionAvail().x;
            float valueW = 78 * s, gap = 12 * s, rulerW = std::floor(full * 0.36f);
            ImVec2 p = ImGui::GetCursorScreenPos();
            Row(text, rulerW + gap + valueW);
            ImVec2 r = ImGui::GetCursorScreenPos();
            ImGui::InvisibleButton("##r", ImVec2(rulerW, h));
            bool changed = false, hov = ImGui::IsItemHovered();
            float x0 = r.x + 2 * s, x1 = r.x + rulerW - 2 * s;
            if (ImGui::IsItemActive()) {
                float t = (ImGui::GetIO().MousePos.x - x0) / (x1 - x0);
                t = t < 0 ? 0 : t > 1 ? 1 : t;
                float nv = log ? lo * std::pow(hi / lo, t) : lo + (hi - lo) * t;
                float q = std::pow(10.0f, float(Decimals(fmt)));
                nv = std::floor(nv * q + 0.5f) / q;
                if (normal && std::fabs(nv - *normal) < std::fabs(*normal) * 0.04f) nv = *normal;   // easy to land on normal
                nv = nv < lo ? lo : nv > hi ? hi : nv;
                if (nv != *v) { *v = nv; changed = true; }
            }
            if (normal && hov && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && *v != *normal) { *v = *normal; changed = true; }
            if (normal && hov && *v != *normal && !ImGui::IsItemActive()) ImGui::SetTooltip("%s", T("Right-click: back to normal"));

            ImDrawList* dl = w->DrawList;
            float base = std::floor(p.y + h * 0.72f) + 0.5f;
            ImU32 ink = Col(kInk);
            dl->AddLine(ImVec2(x0, base), ImVec2(x1, base), ink, Px(1.6f));
            for (int i = 0; i <= 10; ++i) {
                float x = std::floor(x0 + (x1 - x0) * i / 10.0f) + 0.5f;
                float len = (i == 0 || i == 10 ? 9.0f : i == 5 ? 7.0f : 4.5f) * s;
                dl->AddLine(ImVec2(x, base), ImVec2(x, base - len), ink, Px(1.4f));
            }
            float cv = *v < lo ? lo : *v > hi ? hi : *v;
            float t = log ? std::log(cv / lo) / std::log(hi / lo) : (cv - lo) / (hi - lo);
            float mx = x0 + (x1 - x0) * t;
            dl->AddLine(ImVec2(mx - 2.2f * s, base - 15 * s), ImVec2(mx + 1.6f * s, base + 3.5f * s), Col(kRed), 3.0f * s);

            char buf[64]; snprintf(buf, sizeof buf, T(fmt), *v);
            {
                Font f(mono, kMono);
                ImVec2 ts = ImGui::CalcTextSize(buf);
                dl->AddText(ImVec2(r.x + rulerW + gap, p.y + (h - ts.y) * 0.5f + s), ink, buf);
            }
            ImGui::PopID();
            return changed;
        }
    }

    bool Slider(const char* text, float* v, float lo, float hi, const char* fmt, bool log) { return Ruler(text, v, lo, hi, fmt, log, nullptr); }

    bool Mult(const char* text, float* v, float lo, float hi) {
        static const float one = 1.0f;
        return Ruler(text, v, lo, hi, "%.2f\xC3\x97", true, &one);
    }

    int Pick(const char* text, const char* const* items, int count, int selected) {
        float gap = 5 * S(), total = 0;
        for (int i = 0; i < count; ++i) total += ButtonWidth(items[i]) + (i ? gap : 0);
        ImGui::PushID(text);
        Row(text, total);
        int hit = -1;
        for (int i = 0; i < count; ++i) {
            if (i) ImGui::SameLine(0, gap);
            ImGui::PushID(i);
            if (Button(items[i], ImVec2(0, 0), i == selected)) hit = i;
            ImGui::PopID();
        }
        ImGui::PopID();
        return hit;
    }

    void Stat(const char* key, const char* value, bool red) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        float full = ImGui::GetContentRegionAvail().x;
        Font f(mono, kMono);
        ImVec2 ts = ImGui::CalcTextSize(value);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddText(p, Col(kMuted), T(key));
        dl->AddText(ImVec2(p.x + full - ts.x, p.y), Col(red ? kRed : kInk), value);
        ImGui::Dummy(ImVec2(full, ts.y + 3 * S()));
    }

    void Total(const char* text, const char* value, bool rule) {
        ImVec2 p = ImGui::GetCursorScreenPos();
        float full = ImGui::GetContentRegionAvail().x, s = S();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        if (rule) Leader(dl, p.x, p.x + full, p.y + 2 * s, 0.4f);
        float top = p.y + (rule ? 9 : 1) * s, vh;
        {
            Font f(bold, 22.0f);
            ImVec2 ts = ImGui::CalcTextSize(value);
            dl->AddText(ImVec2(p.x + full - ts.x - 6 * s, top), Col(kInk), value);
            Underline(dl, p.x + full - ts.x - 6 * s, p.x + full - 6 * s, top + ts.y);
            vh = ts.y;
        }
        {
            char up[256]; Visible(text, up, sizeof up, true);
            Font f(fine, kSmall);
            ImVec2 ts = ImGui::CalcTextSize(up);
            dl->AddText(ImVec2(p.x, top + vh - ts.y - 3 * s), Col(kMuted), up);
        }
        ImGui::Dummy(ImVec2(full, top - p.y + vh + 8 * s));
    }

    // ------------------------------------------------------------------------------------------ buttons
    namespace {
        bool ButtonImpl(const char* text, ImVec2 size, bool selected, float fontSize, float padX, float height) {
            ImGuiWindow* w = ImGui::GetCurrentWindow();
            if (w->SkipItems) return false;
            char up[256]; Visible(text, up, sizeof up, true);
            ImVec2 ts;
            { Font f(caps, fontSize); ts = ImGui::CalcTextSize(up); }
            float bw = size.x > 0 ? size.x : size.x < 0 ? ImGui::GetContentRegionAvail().x + size.x + 1 : ts.x + padX * 2;
            float bh = size.y > 0 ? size.y : height;
            float room = bw - 8 * S();                  // a long translation in a fixed-width button: smaller text, not cut
            if (ts.x > room && room > 0) {
                fontSize *= room / ts.x;
                Font f(caps, fontSize); ts = ImGui::CalcTextSize(up);
            }
            ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + bw, a.y + bh);
            bool clicked = ImGui::InvisibleButton(text, ImVec2(bw, bh));
            bool held = ImGui::IsItemActive(), hov = ImGui::IsItemHovered();
            bool inked = selected || held;
            ImDrawList* dl = w->DrawList;
            if (inked) dl->AddRectFilled(a, b, Col(kInk));
            else {
                if (hov) dl->AddRectFilled(a, b, Col(kInk, 0.11f));
                Frame(dl, a, b, Px(2.0f), Col(kInk));
            }
            Font f(caps, fontSize);
            dl->PushClipRect(a, b, true);
            dl->AddText(ImVec2(a.x + std::floor((bw - ts.x) * 0.5f), a.y + std::floor((bh - ts.y) * 0.5f)), Col(inked ? kPaper : kInk), up);
            dl->PopClipRect();
            return clicked;
        }
    }

    float ButtonWidth(const char* text) {
        char up[256]; Visible(text, up, sizeof up, true);
        Font f(caps, kCaps);
        return std::floor(ImGui::CalcTextSize(up).x + 26 * S());
    }

    bool Button(const char* text, ImVec2 size, bool selected) { return ButtonImpl(text, size, selected, kCaps, 13 * S(), RowH()); }
    bool SmallButton(const char* text) { return ButtonImpl(text, ImVec2(0, 0), false, kCaps * 0.88f, 8 * S(), std::floor(22 * S())); }

    bool Segmented(const char* id, const char* const* items, int count, int* sel) {
        ImGui::PushID(id);
        float gap = 5 * S(), full = ImGui::GetContentRegionAvail().x;
        float bw = std::floor((full - gap * (count - 1)) / count);
        bool changed = false;
        for (int i = 0; i < count; ++i) {
            if (i) ImGui::SameLine(0, gap);
            ImGui::PushID(i);
            if (Button(items[i], ImVec2(i == count - 1 ? full - (bw + gap) * (count - 1) : bw, 0), i == *sel) && *sel != i) { *sel = i; changed = true; }
            ImGui::PopID();
        }
        ImGui::PopID();
        return changed;
    }

    // ------------------------------------------------------------------------------------------ text
    float KeyWidth(const char* k) {
        Font f(monoBold, kMono * 0.9f);
        return ImGui::CalcTextSize(k).x + 12 * S();
    }

    void KeyHelp(const char* k, const char* what) {
        what = T(what);
        float h = Key(k);
        ImGui::SameLine(0, 6 * S());
        Font f(fine, kSmall);
        ImVec2 ts = ImGui::CalcTextSize(what), p = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddText(ImVec2(p.x, p.y + (h - ts.y) * 0.5f), Col(kMuted), what);
        ImGui::Dummy(ImVec2(ts.x, h));
    }

    float Key(const char* k) {
        Font f(monoBold, kMono * 0.9f);
        ImVec2 ts = ImGui::CalcTextSize(k);
        float padx = 6 * S(), h = std::floor(ts.y + 5 * S());
        ImVec2 p = ImGui::GetCursorScreenPos(), b(p.x + ts.x + padx * 2, p.y + h);
        ImGui::Dummy(ImVec2(b.x - p.x, h));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p, b, Col(kInk, 0.07f));
        Frame(dl, p, b, Px(1.4f), Col(kInk));
        dl->AddText(ImVec2(p.x + padx, p.y + (h - ts.y) * 0.5f + S()), Col(kInk), k);
        return h;
    }

    namespace {
        void TextV(ImFont* font, float size, ImU32 col, bool wrap, const char* fmt, va_list a) {
            char buf[1024]; vsnprintf(buf, sizeof buf, T(fmt), a);
            Font f(font, size);
            ImGui::PushStyleColor(ImGuiCol_Text, Col(col));
            if (wrap) ImGui::TextWrapped("%s", buf); else ImGui::TextUnformatted(buf);
            ImGui::PopStyleColor();
        }
    }
    void Hint(const char* fmt, ...) { va_list a; va_start(a, fmt); TextV(fine, kSmall, kMuted, true, fmt, a); va_end(a); }
    void Dim(const char* fmt, ...) { va_list a; va_start(a, fmt); TextV(fine, kSmall, kMuted, false, fmt, a); va_end(a); }
    void Note(const char* fmt, ...) { va_list a; va_start(a, fmt); TextV(mono, kMono, kInk, true, fmt, a); va_end(a); }
    void Warn(const char* fmt, ...) { va_list a; va_start(a, fmt); TextV(mono, kMono, kRed, true, fmt, a); va_end(a); }
    void Strong(const char* fmt, ...) { va_list a; va_start(a, fmt); TextV(bold, kLabel, kInk, true, fmt, a); va_end(a); }

    // ------------------------------------------------------------------------------------------ pop-up notes
    namespace {
        struct ToastItem { char text[256]; double born, life; };
        ToastItem g_toasts[4]; int g_toastCount = 0;

        void ToastV(double life, const char* fmt, va_list a) {
            ToastItem t{};
            vsnprintf(t.text, sizeof t.text, T(fmt), a);
            t.born = ImGui::GetCurrentContext() ? ImGui::GetTime() : 0;
            t.life = life;
            if (g_toastCount == 4) { for (int i = 1; i < 4; ++i) g_toasts[i - 1] = g_toasts[i]; g_toastCount = 3; }
            g_toasts[g_toastCount++] = t;
        }

        // The Dirt Town Mod Loader (version.dll beside the game) shows its own slip at the top when the game starts;
        // the trainer's notes go below it. It exports where its slip ends: > 0 a y in pixels, -1 its slip is still
        // to come (keep its room), 0 nothing of it at the top. Older loaders have no such export: 0.
        float LoaderBottom() {
            using Fn = float (*)();
            static Fn fn = nullptr;
            static bool looked = false;
            if (!looked) {
                looked = true;
                wchar_t p[MAX_PATH];
                DWORD n = GetModuleFileNameW(nullptr, p, MAX_PATH);
                wchar_t* s = n && n < MAX_PATH ? wcsrchr(p, L'\\') : nullptr;
                if (s && size_t(s + 1 - p) + 12 < MAX_PATH) {
                    wcscpy_s(s + 1, MAX_PATH - size_t(s + 1 - p), L"version.dll");
                    if (HMODULE m = GetModuleHandleW(p)) fn = reinterpret_cast<Fn>(GetProcAddress(m, "ModLoaderNoticeBottom"));
                }
            }
            return fn ? fn() : 0.0f;
        }
    }

    void Toast(const char* fmt, ...) { va_list a; va_start(a, fmt); ToastV(2.6, fmt, a); va_end(a); }
    void ToastLong(const char* fmt, ...) { va_list a; va_start(a, fmt); ToastV(8.0, fmt, a); va_end(a); }

    bool ToastsActive() { return g_toastCount > 0; }

    // slips of the game's paper, like its own "Balance: $22 206" note, at the top of the screen: the mod loader's
    // slip first (when it shows one), then these, the oldest on top
    void DrawToasts() {
        double now = ImGui::GetTime();
        int keep = 0;
        for (int i = 0; i < g_toastCount; ++i) if (now - g_toasts[i].born < g_toasts[i].life) g_toasts[keep++] = g_toasts[i];
        g_toastCount = keep;
        if (!g_toastCount) return;
        ImDrawList* dl = ImGui::GetForegroundDrawList();
        ImVec2 disp = ImGui::GetIO().DisplaySize;
        float s = S();
        Font f(bold, 18.0f);
        float slip = ImGui::CalcTextSize("Ag").y + 18 * s;
        float y = std::floor(16 * s), below = LoaderBottom();
        if (below > 0) y = std::floor(below);
        else if (below < 0) y += slip + 10 * s;          // the loader's slip is on its way: leave its place
        for (int i = 0; i < g_toastCount; ++i) {
            double age = now - g_toasts[i].born, life = g_toasts[i].life;
            float a = float(age < 0.15 ? age / 0.15 : age > life - 0.4 ? (life - age) / 0.4 : 1.0);
            ImVec2 ts = ImGui::CalcTextSize(g_toasts[i].text);
            float w = ts.x + 36 * s, h = ts.y + 18 * s, x = std::floor((disp.x - w) * 0.5f), drop = (1 - a) * 8;
            ImVec2 p0(x, std::floor(y - drop)), p1(x + w, std::floor(y - drop) + h);
            Paper(dl, p0, p1, a, false);
            dl->AddText(ImVec2(p0.x + 18 * s, p0.y + 9 * s), IM_COL32(42, 35, 22, int(255 * a)), g_toasts[i].text);
            y += h + 10 * s;
        }
    }

    bool Mph() { return settings::B("units.mph", false); }
    void SetMph(bool on) { settings::Set("units.mph", on); }
}
