// Trainer features. To add one: make src/features/<name>.cpp with a Feature subclass and
// REGISTER_FEATURE(ClassName). build.bat compiles features\*.cpp; it shows up as a card in its tab.
#pragma once
#include <vector>
#include <algorithm>

struct Feature {
    virtual ~Feature() = default;
    virtual const char* Name() = 0;
    virtual const char* Tab() { return "Game"; }  // Money, Move, Vehicle, World or Game
    virtual const char* Page() { return Name(); } // short name on the tab's row of pages (each feature is one page)
    virtual int Order() { return 100; }      // lower = higher in its tab
    virtual const char* Key() { return nullptr; } // hotkey shown on the card, e.g. "F3"
    virtual bool StartOpen() { return false; } // section expanded when the menu first opens
    virtual void Draw() = 0;                 // ImGui widgets; only called while the menu is open
    virtual void Tick() {}                   // every frame, menu open or not (locks, freezes...)
    virtual void Shutdown() {}               // on unload: put back anything this feature changed
    virtual bool Badge(char*, size_t) { return false; } // short "active" chip for the HUD / header, e.g. "FLY"
    virtual void Overlay() {}                // every frame when overlays are on: draw on the background
    virtual void LoadSettings() {}           // once, before the first Tick (settings::F / B)
    virtual void SaveSettings() {}           // now and then (settings::Set)
    virtual void Reset() {}                  // "Reset all": switch every cheat of this feature off / back to stock
    virtual bool OverlayActive() { return false; } // true while Overlay() has something to draw with the menu closed
};

inline std::vector<Feature*>& Features() {
    static std::vector<Feature*> list;
    return list;
}

struct FeatureRegistrar {
    explicit FeatureRegistrar(Feature* f) {
        Features().push_back(f);
        std::stable_sort(Features().begin(), Features().end(),
                         [](Feature* a, Feature* b) { return a->Order() < b->Order(); });
    }
};

#define REGISTER_FEATURE(T) static T g_feature_##T; static FeatureRegistrar g_registrar_##T(&g_feature_##T)
