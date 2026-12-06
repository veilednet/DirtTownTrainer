// Hotkeys and held keys for features. Only counts while the game window is in front and no
// menu text box has the keyboard.
#pragma once
#include <windows.h>
#include "imgui.h"

namespace input {
    inline bool GameFocused() {
        DWORD pid = 0;
        GetWindowThreadProcessId(GetForegroundWindow(), &pid);
        if (pid != GetCurrentProcessId()) return false;
        return !(ImGui::GetCurrentContext() && ImGui::GetIO().WantTextInput);
    }
    inline bool Down(int vk) { return GameFocused() && (GetAsyncKeyState(vk) & 0x8000) != 0; }
    // true once per press; call once per frame per key
    inline bool Pressed(int vk) {
        static bool was[256];
        bool now = (GetAsyncKeyState(vk) & 0x8000) != 0;
        bool hit = now && !was[vk & 255];
        was[vk & 255] = now;
        return hit && GameFocused();
    }
}
