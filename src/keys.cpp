#include "keys.h"
#include "input.h"
#include "settings.h"
#include "ui.h"
#include <windows.h>
#include <cstdio>
#include <cstring>

namespace {
    struct Bind { const char* slug; const char* what; const char* group; int def; int vk; bool was; };
    Bind g_b[keys::Count] = {
        { "menu",       "Show or hide this menu",              "Trainer", VK_INSERT, 0, false },
        { "alloff",     "Switch everything off",               "Trainer", VK_DELETE, 0, false },
        { "hotkeys",    "All other hotkeys on or off",         "Trainer", VK_END, 0, false },
        { "teleport",   "Teleport to the crosshair",           "Move",    VK_F2, 0, false },
        { "jump",       "Jump forward",                        "Move",    VK_F4, 0, false },
        { "back",       "Back to before the last teleport",    "Move",    VK_F6, 0, false },
        { "fly",        "Fly on or off",                       "Move",    VK_F3, 0, false },
        { "flyup",      "Fly up (hold)",                       "Move",    VK_SPACE, 0, false },
        { "flydown",    "Fly down (hold)",                     "Move",    VK_CONTROL, 0, false },
        { "flyfast",    "Fly fast (hold)",                     "Move",    VK_SHIFT, 0, false },
        { "unflip",     "Unflip the machine you are in",       "Vehicle", VK_F5, 0, false },
        { "boost",      "Engine boost (hold)",                 "Vehicle", VK_LMENU, 0, false },
        { "tomachine",  "Back to the machine you last drove",  "Vehicle", VK_BACK, 0, false },
        { "speedup",    "Game speed twice as fast",            "Game speed", VK_PRIOR, 0, false },
        { "speeddown",  "Game speed half",                     "Game speed", VK_NEXT, 0, false },
        { "speednorm",  "Normal game speed",                   "Game speed", VK_HOME, 0, false },
    };
    bool g_loaded = false;
    bool g_on = true;
    int g_capture = -1;
    bool g_held[256];                    // keys that were down when the choosing began: they must come up first
    char g_names[keys::Count][24];

    void Load() {
        if (g_loaded) return;
        g_loaded = true;
        g_on = settings::F("keys.on", 1) != 0;
        for (Bind& b : g_b) {
            char key[40]; snprintf(key, sizeof key, "key.%s", b.slug);
            int vk = int(settings::F(key, float(b.def)));
            b.vk = vk >= 0 && vk < 256 ? vk : b.def;
        }
    }
    void Save(const Bind& b) {
        char key[40]; snprintf(key, sizeof key, "key.%s", b.slug);
        settings::Set(key, float(b.vk));
        settings::Flush();
    }
    bool Async(int vk) { return vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0; }
}

namespace keys {
    const char* What(Id id) { return g_b[id].what; }
    const char* Group(Id id) { return g_b[id].group; }
    int Default(Id id) { return g_b[id].def; }
    int Vk(Id id) { Load(); return g_b[id].vk; }

    const char* VkName(int vk) {
        static const struct { int vk; const char* n; } known[] = {
            { 0, "none" }, { VK_INSERT, "Insert" }, { VK_DELETE, "Delete" }, { VK_HOME, "Home" }, { VK_END, "End" },
            { VK_PRIOR, "PgUp" }, { VK_NEXT, "PgDn" }, { VK_BACK, "Backspace" }, { VK_TAB, "Tab" }, { VK_RETURN, "Enter" },
            { VK_SPACE, "Space" }, { VK_SHIFT, "Shift" }, { VK_CONTROL, "Ctrl" }, { VK_MENU, "Alt" },
            { VK_LSHIFT, "Left Shift" }, { VK_RSHIFT, "Right Shift" }, { VK_LCONTROL, "Left Ctrl" }, { VK_RCONTROL, "Right Ctrl" },
            { VK_LMENU, "Left Alt" }, { VK_RMENU, "Right Alt" }, { VK_UP, "Up" }, { VK_DOWN, "Down" }, { VK_LEFT, "Left" }, { VK_RIGHT, "Right" },
            { VK_CAPITAL, "Caps Lock" }, { VK_PAUSE, "Pause" }, { VK_SCROLL, "Scroll Lock" }, { VK_NUMLOCK, "Num Lock" },
            { VK_MBUTTON, "Mouse 3" }, { VK_XBUTTON1, "Mouse 4" }, { VK_XBUTTON2, "Mouse 5" },
            { VK_MULTIPLY, "Num *" }, { VK_ADD, "Num +" }, { VK_SUBTRACT, "Num -" }, { VK_DECIMAL, "Num ." }, { VK_DIVIDE, "Num /" },
            { VK_OEM_1, ";" }, { VK_OEM_PLUS, "=" }, { VK_OEM_COMMA, "," }, { VK_OEM_MINUS, "-" }, { VK_OEM_PERIOD, "." },
            { VK_OEM_2, "/" }, { VK_OEM_3, "`" }, { VK_OEM_4, "[" }, { VK_OEM_5, "\\" }, { VK_OEM_6, "]" }, { VK_OEM_7, "'" },
        };
        for (auto& k : known) if (k.vk == vk) return k.n;
        static char buf[4][16]; static int turn = 0;
        char* b = buf[turn++ & 3];
        if (vk >= VK_F1 && vk <= VK_F24) snprintf(b, 16, "F%d", vk - VK_F1 + 1);
        else if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) snprintf(b, 16, "%c", vk);
        else if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) snprintf(b, 16, "Num %d", vk - VK_NUMPAD0);
        else snprintf(b, 16, "Key %d", vk);
        return b;
    }
    const char* Name(Id id) { snprintf(g_names[id], sizeof g_names[id], "%s", VkName(Vk(id))); return g_names[id]; }

    bool Pressed(Id id) {
        Load();
        Bind& b = g_b[id];
        bool now = Async(b.vk), hit = now && !b.was;
        b.was = now;
        return hit && g_capture < 0 && input::GameFocused() && (g_on || id == Menu || id == Hotkeys);
    }
    bool Down(Id id) {
        Load();
        bool fly = id == FlyUp || id == FlyDown || id == FlyFast;
        return g_capture < 0 && input::GameFocused() && (g_on || fly) && Async(g_b[id].vk);
    }
    bool On() { Load(); return g_on; }
    void SetOn(bool on) {
        Load();
        g_on = on;
        settings::Set("keys.on", on ? 1.0f : 0.0f);
        settings::Flush();
    }

    void Set(Id id, int vk) {
        Load();
        if (vk) for (int i = 0; i < Count; ++i)
            if (i != id && g_b[i].vk == vk) {            // one key, one job
                g_b[i].vk = 0; Save(g_b[i]);
                ui::Toast("%s now has no key", g_b[i].what);
            }
        g_b[id].vk = vk; g_b[id].was = true;             // the press that chose it does not also fire it
        Save(g_b[id]);
    }
    void Defaults() {
        Load();
        for (Bind& b : g_b) { b.vk = b.def; b.was = true; Save(b); }
    }

    void Capture(Id id) {
        g_capture = id;
        for (int vk = 0; vk < 256; ++vk) g_held[vk] = Async(vk);
    }
    int Capturing() { return g_capture; }
    void CaptureTick() {
        if (g_capture < 0) return;
        if (!input::GameFocused()) { g_capture = -1; return; }
        for (int vk = 3; vk < 255; ++vk) {
            if (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU) continue;     // the left / right ones are told apart
            if (vk == VK_LWIN || vk == VK_RWIN || vk == VK_SNAPSHOT) continue;
            if (g_capture == Menu && vk < 8) continue;                                 // the menu key is a keyboard key
            bool now = Async(vk);
            if (!now) { g_held[vk] = false; continue; }
            if (g_held[vk]) continue;
            if (vk != VK_ESCAPE) Set(Id(g_capture), vk);                           // Esc: leave it as it was
            g_capture = -1;
            return;
        }
    }
}
