// The menu in the game's language. The trainer follows the language the game is showing, found the way the game
// finds it: the "language" in its settings.machine.toml (Settings > Language), else the language Steam runs the game
// in, else Windows' display languages, else English. A change in the game's settings is picked up within a second.
//
// T("English text") gives the text in that language, or the English when there is no translation. The ui:: widgets
// translate their labels, hints and formats themselves; T() is for text built elsewhere (snprintf, tooltips). A
// "label##id" keeps its id. Formats keep their placeholders: a translation that changes them is left out (English).
// The translations are in lang/<code>.json, built into the DLL by tools/gen_lang.py (src/lang_data.cpp).
#pragma once

namespace lang {
    const char* T(const char* en);
    const char* Code();                  // "fr", "pt-br", "en"...
    const char* Name();                  // "Français"
    // once a frame, before ImGui::NewFrame: follows the game's language and adds the fonts it needs (Japanese,
    // Korean, Chinese come from the game's data.pack)
    void Tick();
    bool FontLoading();                  // a font for the language is still being read from data.pack
}

using lang::T;
