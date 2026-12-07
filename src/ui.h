// The trainer's widget kit, drawn in the game's own look: a sheet of ruled paper on a clipboard,
// dark ink, red pen marks, Roboto headings and Courier Prime figures (the game's own font files).
// Every card is built from these, so the whole menu reads like one of the game's pages:
//   SECTION ...........................
//   Label ....................... [control]
#pragma once
#include "imgui.h"

namespace ui {
    // the game's faces; any may be null (then ImGui's current font is used at the same size)
    extern ImFont *black, *bold, *caps, *label, *fine, *mono, *monoBold;
    // sizes at menu size 1
    constexpr float kTitle = 27.0f, kSection = 17.5f, kLabel = 17.0f, kCaps = 13.5f, kSmall = 13.0f, kMono = 15.5f;

    // the game's palette, measured off its settings and pause pages
    constexpr ImU32 kInk = IM_COL32(42, 35, 22, 255);
    constexpr ImU32 kRed = IM_COL32(178, 59, 40, 255);
    constexpr ImU32 kMuted = IM_COL32(112, 98, 62, 255);
    constexpr ImU32 kPaperTop = IM_COL32(240, 224, 166, 255), kPaperBot = IM_COL32(222, 202, 130, 255);
    constexpr ImU32 kPaper = IM_COL32(236, 220, 160, 255);      // text on an inked button
    constexpr ImU32 kRule = IM_COL32(170, 150, 96, 255);        // the thin pencil rules

    float S();                                   // menu size (1 = normal); every pixel measure is times this
    ImU32 Col(ImU32 c, float alpha = 1.0f);      // c, faded with the style's alpha (so disabled rows grey out)

    // text in one of the faces: Font f(ui::bold, ui::kSection); ... (popped when it goes out of scope)
    struct Font { Font(ImFont* f, float size); ~Font(); };

    // a sheet of the game's paper (shadow, gradient, faint rules)
    void Paper(ImDrawList* dl, ImVec2 a, ImVec2 b, float alpha = 1.0f, bool rules = true);
    // a row of dots from x0 to x1
    void Leader(ImDrawList* dl, float x0, float x1, float y, float alpha = 0.55f);
    // the red pen stroke the game puts under a balance
    void Underline(ImDrawList* dl, float x0, float x1, float y, float alpha = 1.0f);
    // "$22 206", the way the game writes money
    const char* Money(double v, char* out, size_t n, bool cents = false);

    // the visible part of a label, in the player's language and in capitals ("Stock##hyd" -> "STOCK", "VORRAT")
    const char* Caps(const char* text, char* out, size_t n);

    // --- headings
    void Section(const char* title, const char* note = nullptr);   // TITLE  note ..............
    void Sub(const char* title);                                   // small caps heading inside a section

    // --- rows: label, dots, control at the right edge
    void Row(const char* label, float controlWidth);               // then draw your own control(s)
    bool Toggle(const char* label, bool* v, const char* hint = nullptr);   // a tick box, red cross when on
    bool Slider(const char* label, float* v, float lo, float hi, const char* fmt, bool log = false);
    bool Mult(const char* label, float* v, float lo, float hi);    // a multiplier; right-click puts it back to 1
    // a row of buttons at the right; returns the one clicked or -1. `selected` is drawn inked.
    int Pick(const char* label, const char* const* items, int count, int selected = -1);
    void Stat(const char* key, const char* value, bool red = false);       // typewriter key / value line
    void Total(const char* label, const char* value, bool rule = true);    // dotted rule, LABEL, bold value underlined red

    // --- buttons (always capitals, ink border; inked when held or selected)
    float ButtonWidth(const char* label);
    bool Button(const char* label, ImVec2 size = ImVec2(0, 0), bool selected = false);   // x: 0 fits, <0 fills the row
    bool SmallButton(const char* label);
    // equal-width buttons across the row, one selected (the tab bar); true when the choice changed
    bool Segmented(const char* id, const char* const* items, int count, int* sel);

    // --- text
    float Key(const char* k);                    // a key in a box; returns its height
    float KeyWidth(const char* k);
    void KeyHelp(const char* k, const char* what);   // a key and, beside it, what it does (small, muted)
    void Hint(const char* fmt, ...);             // small muted note that wraps
    void Dim(const char* fmt, ...);              // small muted text on one line
    void Note(const char* fmt, ...);             // typewriter line (what just happened)
    void Warn(const char* fmt, ...);             // the same in red
    void Strong(const char* fmt, ...);           // bold line

    // --- pop-up notes in the corner, also while the menu is hidden (hotkeys use them)
    void Toast(const char* fmt, ...);
    void ToastLong(const char* fmt, ...);               // the same, longer on screen (the "ready" note at start)
    bool ToastsActive();
    void DrawToasts();

    // speed units (a saved setting): Speed(m/s) in the chosen unit, and its label
    bool Mph();
    void SetMph(bool on);
    inline double Speed(double ms) { return ms * (Mph() ? 2.236936 : 3.6); }
    inline const char* SpeedUnit() { return Mph() ? "mph" : "km/h"; }
}
