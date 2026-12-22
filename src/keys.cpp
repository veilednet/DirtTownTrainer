#include "keys.h"
#include "lang.h"
#include "input.h"
#include "settings.h"
#include "ui.h"
#include <windows.h>
#include <cstdio>
#include <atomic>
#include <cstring>

namespace {
    struct Bind { const char* slug; const char* what; const char* group; int def; int vk; bool was; };
    Bind g_b[keys::Count] = {
        { "menu",       "Show or hide this menu",              "Trainer", VK_INSERT, 0, false },
        { "alloff",     "Switch everything off",               "Trainer", 0, 0, false },
        { "hotkeys",    "All other hotkeys on or off",         "Trainer", 0, 0, false },
        { "teleport",   "Teleport to the crosshair",           "Move",    0, 0, false },
        { "jump",       "Jump forward",                        "Move",    0, 0, false },
        { "back",       "Back to before the last teleport",    "Move",    0, 0, false },
        { "fly",        "Fly on or off",                       "Move",    0, 0, false },
        { "flyup",      "Fly up (hold)",                       "Move",    VK_SPACE, 0, false },
        { "flydown",    "Fly down (hold)",                     "Move",    VK_CONTROL, 0, false },
        { "flyfast",    "Fly fast (hold)",                     "Move",    VK_SHIFT, 0, false },
        { "unflip",     "Unflip the machine you are in",       "Vehicle", 0, 0, false },
        { "boost",      "Engine boost (hold)",                 "Vehicle", 0, 0, false },
        { "tomachine",  "Back to the machine you last drove",  "Vehicle", 0, 0, false },
        { "speedup",    "Game speed twice as fast",            "Game speed", 0, 0, false },
        { "speeddown",  "Game speed half",                     "Game speed", 0, 0, false },
        { "speednorm",  "Normal game speed",                   "Game speed", 0, 0, false },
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
        if (!g_b[keys::Menu].vk) g_b[keys::Menu].vk = g_b[keys::Menu].def;   // the menu always has a key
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

    const char* VkName(int vk) { return T(input::VkName(vk)); }     // as the game names keys, in the player's layout
    const char* Name(Id id) { snprintf(g_names[id], sizeof g_names[id], "%s", VkName(Vk(id))); return g_names[id]; }

    const char* Tag(Id id) { return Vk(id) ? Name(id) : "\x01"; }
    const char* Note(Id id) { return Vk(id) ? Name(id) : ""; }
    char* Tidy(char* text) {
        static const char* const open[] = { "(", "\xEF\xBC\x88" };       // and the full-width ones of Chinese
        static const char* const shut[] = { ")", "\xEF\xBC\x89" };
        char* mark;
        while ((mark = strchr(text, 1)) != nullptr) {
            char *from = mark, *to = mark + 1;
            bool paren = false;
            for (int i = 0; i < 2 && !paren; ++i) {
                const size_t a = strlen(open[i]), b = strlen(shut[i]);
                if (size_t(mark - text) < a || memcmp(mark - a, open[i], a) || strncmp(to, shut[i], b)) continue;
                from = mark - a; to += b; paren = true;
                while (from > text && from[-1] == ' ') --from;
            }
            if (!paren) {                                                 // a part between two middle dots
                for (char* p = mark; p > text + 1; --p) if (!memcmp(p - 2, "\xC2\xB7", 2)) { from = p - 2; break; }
                if (from != mark) {
                    while (from > text && from[-1] == ' ') --from;
                    char* next = strstr(to, "\xC2\xB7");
                    if (next) { to = next; while (to > text && to[-1] == ' ') --to; } else to += strlen(to);
                }
            }
            memmove(from, to, strlen(to) + 1);
        }
        return text;
    }

    // The menu key is already consumed in the window procedure. Keep short taps
    // until the render thread checks them and ignore Windows auto-repeat.
    static std::atomic<bool> menuPress{false};
    void QueueMenuPress() { menuPress.store(true); }

    bool MenuKey(int raw, int vk) {
        Load();
        const int m = g_b[Menu].vk;
        if (m && (vk == m || raw == m)) return true;       // raw: an old generic Shift / Ctrl / Alt still works
        if (raw != VK_INSERT) return false;
        for (int i = 0; i < Count; ++i) if (i != Menu && g_b[i].vk == VK_INSERT) return false;
        return true;
    }

    bool Pressed(Id id) {
        if (id == Menu) return menuPress.exchange(false) && g_capture < 0 && input::GameFocused();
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
        if (vk && id != Menu && g_b[Menu].vk == vk) {      // the menu's key is never taken away: it could not be opened again
            ui::Toast("The menu always needs a key.");
            g_b[id].was = true;
            return;
        }
        if (vk) for (int i = 0; i < Count; ++i)
            if (i != id && g_b[i].vk == vk) {            // one key, one job
                g_b[i].vk = 0; Save(g_b[i]);
                ui::Toast("%s now has no key", T(g_b[i].what));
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
