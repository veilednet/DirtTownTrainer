#include "input.h"
#include <cstdio>

namespace {
    HWND g_win = nullptr;

    // the letters on a US keyboard by scancode: what SDL's "latin_letters" falls back to on a layout without them
    char UsLetter(int scan) {
        static const char row1[] = "QWERTYUIOP", row2[] = "ASDFGHJKL", row3[] = "ZXCVBNM";
        if (scan >= 0x10 && scan <= 0x19) return row1[scan - 0x10];
        if (scan >= 0x1E && scan <= 0x26) return row2[scan - 0x1E];
        if (scan >= 0x2C && scan <= 0x32) return row3[scan - 0x2C];
        return 0;
    }

    int Utf8(wchar_t c, char* out) {
        if (c < 0x80) { out[0] = char(c); out[1] = 0; return 1; }
        if (c < 0x800) { out[0] = char(0xC0 | (c >> 6)); out[1] = char(0x80 | (c & 0x3F)); out[2] = 0; return 2; }
        out[0] = char(0xE0 | (c >> 12)); out[1] = char(0x80 | ((c >> 6) & 0x3F)); out[2] = char(0x80 | (c & 0x3F)); out[3] = 0; return 3;
    }

    char* Slot() { static char buf[8][24]; static int turn = 0; return buf[turn++ & 7]; }

    const char* Named(int vk) {
        static const struct { int vk; const char* n; } known[] = {
            { 0, "none" }, { VK_INSERT, "Insert" }, { VK_DELETE, "Delete" }, { VK_HOME, "Home" }, { VK_END, "End" },
            { VK_PRIOR, "PgUp" }, { VK_NEXT, "PgDn" }, { VK_BACK, "Backspace" }, { VK_TAB, "Tab" }, { VK_RETURN, "Enter" },
            { VK_SPACE, "Space" }, { VK_SHIFT, "Shift" }, { VK_CONTROL, "Ctrl" }, { VK_MENU, "Alt" }, { VK_ESCAPE, "Esc" },
            { VK_LSHIFT, "Left Shift" }, { VK_RSHIFT, "Right Shift" }, { VK_LCONTROL, "Left Ctrl" }, { VK_RCONTROL, "Right Ctrl" },
            { VK_LMENU, "Left Alt" }, { VK_RMENU, "Right Alt" }, { VK_UP, "Up" }, { VK_DOWN, "Down" }, { VK_LEFT, "Left" }, { VK_RIGHT, "Right" },
            { VK_CAPITAL, "Caps Lock" }, { VK_PAUSE, "Pause" }, { VK_SCROLL, "Scroll Lock" }, { VK_NUMLOCK, "Num Lock" },
            { VK_LBUTTON, "Mouse 1" }, { VK_RBUTTON, "Mouse 2" }, { VK_MBUTTON, "Mouse 3" }, { VK_XBUTTON1, "Mouse 4" }, { VK_XBUTTON2, "Mouse 5" },
            { VK_MULTIPLY, "Num *" }, { VK_ADD, "Num +" }, { VK_SUBTRACT, "Num -" }, { VK_DECIMAL, "Num ." }, { VK_DIVIDE, "Num /" },
        };
        for (auto& k : known) if (k.vk == vk) return k.n;
        if (vk >= VK_F1 && vk <= VK_F24) { char* b = Slot(); snprintf(b, 24, "F%d", vk - VK_F1 + 1); return b; }
        if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) { char* b = Slot(); snprintf(b, 24, "Num %d", vk - VK_NUMPAD0); return b; }
        return nullptr;
    }
}

namespace input {
    void SetWindow(HWND w) { g_win = w; }

    HKL Layout() {
        DWORD tid = g_win ? GetWindowThreadProcessId(g_win, nullptr) : 0;
        return GetKeyboardLayout(tid);
    }

    int ScanVk(int scan) { return int(MapVirtualKeyExW(UINT(scan), MAPVK_VSC_TO_VK_EX, Layout())); }

    const char* ScanName(int scan) {
        HKL hkl = Layout();
        if (scan >= 0x02 && scan <= 0x0B) { char* b = Slot(); snprintf(b, 24, "%d", (scan - 1) % 10); return b; }   // the number row
        int vk = int(MapVirtualKeyExW(UINT(scan), MAPVK_VSC_TO_VK_EX, hkl));
        if (const char* n = vk ? Named(vk) : nullptr) return n;
        wchar_t c = wchar_t(MapVirtualKeyExW(UINT(vk), MAPVK_VK_TO_CHAR, hkl) & 0x7FFFFFFF);   // a dead key has the top bit
        if (c >= L'a' && c <= L'z') c = wchar_t(c - 32);
        bool latin = c >= L'A' && c <= L'Z';
        if (!latin && UsLetter(scan) && (c == 0 || c >= 0x370)) c = wchar_t(UsLetter(scan));   // Cyrillic, Greek...: Latin letters
        char* b = Slot();
        if (c >= 0x20) {
            wchar_t up[2] = { c, 0 }; CharUpperW(up);
            Utf8(up[0], b);
            return b;
        }
        wchar_t w[32];
        if (GetKeyNameTextW(LONG(scan) << 16, w, 32) > 0) { WideCharToMultiByte(CP_UTF8, 0, w, -1, b, 24, nullptr, nullptr); return b; }
        snprintf(b, 24, "Key %d", vk);
        return b;
    }

    const char* VkName(int vk) {
        if (const char* n = Named(vk)) return n;
        int scan = int(MapVirtualKeyExW(UINT(vk), MAPVK_VK_TO_VSC, Layout()));
        if (scan) return ScanName(scan);
        char* b = Slot(); snprintf(b, 24, "Key %d", vk);
        return b;
    }
}
