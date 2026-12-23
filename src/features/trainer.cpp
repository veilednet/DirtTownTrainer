// Game tab: the trainer itself. Menu size, everything off at once, every hotkey, unload.
#include "../feature.h"
#include "../lang.h"
#include "../input.h"
#include "../keys.h"
#include "../menu.h"
#include "../settings.h"
#include "../ui.h"
#include "../game.h"
#include "../version.h"
#include "imgui.h"
#include <windows.h>
#include <cmath>
#include <cstdio>


struct Trainer : Feature {
    const char* Name() override { return "Trainer"; }
    const char* Tab() override { return "Game"; }
    int Order() override { return 90; }

    void Tick() override {
        keys::CaptureTick();
        if (keys::Pressed(keys::Menu)) menu::Toggle();
        if (keys::Pressed(keys::AllOff)) menu::ResetAll();
        if (keys::Pressed(keys::Hotkeys)) {
            keys::SetOn(!keys::On());
            if (keys::On()) ui::Toast("Hotkeys on");
            else ui::Toast("Hotkeys off: %s turns them back on", keys::Name(keys::Hotkeys));
        }
    }

    void Draw() override {
        // the game's own "UI size" row
        static const char* sizes[] = { "80%", "100%", "125%", "150%", "200%" };
        static const float sizeV[] = { 0.8f, 1.0f, 1.25f, 1.5f, 2.0f };
        float scale = menu::Scale();
        int sel = 0; for (int i = 1; i < 5; ++i) if (std::fabs(sizeV[i] - scale) < std::fabs(sizeV[sel] - scale)) sel = i;
        int hit = ui::Pick("Menu size", sizes, 5, sel);
        if (hit >= 0) settings::Set("menu.scale", sizeV[hit]);

        char off[192]; snprintf(off, sizeof off, T("Switch everything off (%s)###alloff"), keys::Tag(keys::AllOff));
        if (ui::Button(keys::Tidy(off), ImVec2(-1, 0))) menu::ResetAll();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("Every cheat off and every multiplier back to normal. Your HUD and menu settings stay."));

        ui::Stat("Trainer", TRAINER_VERSION);
        ui::Stat("Dirt Town", game::PreviewMode() ? "778e4f870e24" : game::BuildName());
        ImGui::Dummy(ImVec2(0, 4 * ui::S()));
        ui::Hint("Switching everything off puts every changed figure back to the game's own (money you set, season, "
                 "ground wetness and snow laid or melted are kept, as the game keeps them). Every setting, key and the menu's place are kept between game starts in %%LOCALAPPDATA%%\\DirtTownTrainer\\settings.ini. Log: %%TEMP%%\\dt_internal.log.");
    }
};

REGISTER_FEATURE(Trainer);
