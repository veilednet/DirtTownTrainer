// Hotkeys and held keys for features. Only counts while the game window is in front and no
// menu text box has the keyboard.
//
// Keyboard layouts (AZERTY, QWERTZ, Dvorak, Cyrillic...): the game reads keys through SDL3 by where they sit on the
// keyboard (scancodes), so its W / A / S / D are the keys in those places whatever is printed on them: Z / Q / S / D on
// AZERTY. It names them from the layout Windows has on its window (GetKeyboardLayout, MapVirtualKey, as SDL does),
// with SDL's default key options: the number row reads 1..0 (AZERTY too) and a non-Latin layout shows the Latin
// letters. The trainer does the same: Phys() holds keys by place, ScanName() / VkName() name them as the game would.
#pragma once
#include <windows.h>
#include "imgui.h"

namespace input {
    // scancodes (set 1) of the keys the game's defaults use, where they sit on a US keyboard
    enum Scan { kQ = 0x10, kW = 0x11, kE = 0x12, kA = 0x1E, kS = 0x1F, kD = 0x20 };

    void SetWindow(HWND w);              // the game's window (its thread's layout is the one the game reads)
    HKL Layout();                        // the keyboard layout the game is reading keys with now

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

    int MessageVk(WPARAM w, LPARAM l);   // a WM_(SYS)KEYDOWN's key with its side: Right Shift, not Shift
    int ScanVk(int scan);                // the virtual key the layout puts at that place
    inline bool Phys(int scan) { int vk = ScanVk(scan); return vk && Down(vk); }   // held, by place
    const char* ScanName(int scan);      // "Z" for kW on AZERTY (UTF-8)
    const char* VkName(int vk);          // "Q", "Ù", "F2", "Left Alt" (UTF-8, English names for the keys without a letter)
}
