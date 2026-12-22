// Game speed: the game times its simulation ticks with QueryPerformanceCounter (through SDL), so a
// scaled clock runs the whole world faster or slower. The menu itself keeps real time (the DLL
// imports its own QueryPerformanceCounter).
#include "../feature.h"
#include "../game.h"
#include "../lang.h"
#include "../hooks.h"
#include "../ui.h"
#include "../keys.h"
#include "../settings.h"
#include "imgui.h"
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstring>

namespace {
    using QpcFn = BOOL(WINAPI*)(LARGE_INTEGER*);
    QpcFn oQpc;
    void** g_slot;
    SRWLOCK g_lock = SRWLOCK_INIT;
    LONGLONG g_realBase = 0, g_fakeBase = 0;
    double g_speed = 1.0;
    std::atomic<LONGLONG> g_last{ 0 };              // the game's clock never runs backwards

    LONGLONG FakeAt(LONGLONG real) { return g_fakeBase + static_cast<LONGLONG>(static_cast<double>(real - g_realBase) * g_speed); }

    LONGLONG Monotonic(LONGLONG v) {
        LONGLONG prev = g_last.load();
        while (v > prev && !g_last.compare_exchange_weak(prev, v)) {}
        return v > prev ? v : prev;
    }

    BOOL WINAPI HkQpc(LARGE_INTEGER* out) {
        LARGE_INTEGER r;
        if (!oQpc(&r)) return FALSE;
        AcquireSRWLockShared(&g_lock);
        LONGLONG v = FakeAt(r.QuadPart);
        ReleaseSRWLockShared(&g_lock);
        out->QuadPart = Monotonic(v);
        return TRUE;
    }

    bool Install() {
        if (oQpc) return true;
        g_slot = FindIat("kernel32.dll", "QueryPerformanceCounter");
        if (!g_slot) return false;
        LARGE_INTEGER r; QueryPerformanceCounter(&r);
        g_realBase = g_fakeBase = r.QuadPart;
        g_last = r.QuadPart;
        oQpc = static_cast<QpcFn>(*g_slot);
        PatchPtr(g_slot, reinterpret_cast<void*>(HkQpc));
        return true;
    }

    void SetSpeed(double s) {
        if (!Install()) return;
        LARGE_INTEGER r; oQpc(&r);
        AcquireSRWLockExclusive(&g_lock);
        g_fakeBase = FakeAt(r.QuadPart); g_realBase = r.QuadPart; g_speed = s;
        ReleaseSRWLockExclusive(&g_lock);
    }

    // On unload the game's clock is ahead of (or behind) the real one. Jumping back would hand the
    // game a negative frame time, so a tiny stub that lives on after the DLL keeps the offset:
    //   push rcx; sub rsp,20h; mov rax,oQpc; call rax; add rsp,20h; pop rcx
    //   test eax,eax; je done; mov rdx,offset; add [rcx],rdx; done: ret
    void Uninstall() {
        if (!oQpc) return;
        SetSpeed(1.0);
        LARGE_INTEGER r; oQpc(&r);
        LONGLONG offset = Monotonic(FakeAt(r.QuadPart)) - r.QuadPart;
        if (offset == 0) { PatchPtr(g_slot, reinterpret_cast<void*>(oQpc)); oQpc = nullptr; return; }
        unsigned char code[] = {
            0x51, 0x48, 0x83, 0xEC, 0x20, 0x48, 0xB8, 0,0,0,0,0,0,0,0, 0xFF, 0xD0, 0x48, 0x83, 0xC4, 0x20, 0x59,
            0x85, 0xC0, 0x74, 0x0D, 0x48, 0xBA, 0,0,0,0,0,0,0,0, 0x48, 0x01, 0x11, 0xC3 };
        void* fn = reinterpret_cast<void*>(oQpc);
        memcpy(code + 7, &fn, 8);
        memcpy(code + 28, &offset, 8);
        void* stub = VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!stub) return;                            // keep our hook; the DLL must then stay loaded
        memcpy(stub, code, sizeof code);
        DWORD old; VirtualProtect(stub, 4096, PAGE_EXECUTE_READ, &old);
        FlushInstructionCache(GetCurrentProcess(), stub, sizeof code);
        PatchPtr(g_slot, stub);
        oQpc = nullptr;
    }
}

struct Speed : Feature {
    float speed = 1.0f;
    float applied = 1.0f;
    char note[256] = "";

    const char* Name() override { return "Game speed"; }
    const char* Page() override { return "Speed"; }
    const char* Tab() override { return "Game"; }
    int Order() override { return 10; }
    const char* Key() override { static char k[56]; const char *u = keys::Note(keys::SpeedUp), *d = keys::Note(keys::SpeedDown); snprintf(k, sizeof k, "%s%s%s", u, *u && *d ? " / " : "", d); return k; }
    void LoadSettings() override { speed = settings::F("speed.game", 1.0f); if (!(speed >= 0.125f && speed <= 16.0f)) speed = 1.0f; }
    void SaveSettings() override { settings::Set("speed.game", speed); }
    bool Badge(char* b, size_t n) override { if (applied == 1.0f) return false; snprintf(b, n, T("TIME x%g"), applied); return true; }

    void Reset() override { speed = 1.0f; }

    void Tick() override {
        // hotkeys work with the menu closed: PageUp / PageDown double / halve, Home resets
        bool up = keys::Pressed(keys::SpeedUp), down = keys::Pressed(keys::SpeedDown), home = keys::Pressed(keys::SpeedNormal);
        if (up) speed = speed * 2.0f > 16.0f ? 16.0f : speed * 2.0f;
        if (down) speed = speed * 0.5f < 0.125f ? 0.125f : speed * 0.5f;
        if (home) speed = 1.0f;
        // in a session every player's game must run at the same speed: it stays normal there
        if (game::Online() && speed != 1.0f) { speed = 1.0f; if (up || down) ui::Toast("Game speed stays normal in multiplayer"); }
        if (speed != applied) {
            bool hotkey = up || down || home;
            SetSpeed(speed);
            if (hotkey && oQpc) ui::Toast(speed == 1.0f ? "Normal speed" : "Game speed x%g", speed);
            applied = oQpc ? speed : 1.0f;
            if (!oQpc) { speed = 1.0f; snprintf(note, sizeof note, T("QueryPerformanceCounter import not found")); }
        }
    }

    void Shutdown() override { Uninstall(); }

    void Draw() override {
        ui::Slider("Game speed", &speed, 0.125f, 16.0f, "%.2f\xC3\x97", true);
        static const float qs[] = { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f, 8.0f };
        static const char* ql[] = { "\xC3\x97" "0.25", "\xC3\x97" "0.5", "Normal", "\xC3\x97" "2", "\xC3\x97" "4", "\xC3\x97" "8" };
        int sel = -1; for (int i = 0; i < 6; ++i) if (speed == qs[i]) sel = i;
        int q = ui::Pick("Set", ql, 6, sel);
        if (q >= 0) speed = qs[q];
        float sp = 14 * ui::S();
        bool first = true;
        auto help = [&](keys::Id id, const char* what) {      // only the ones that have a key
            if (!keys::Vk(id)) return;
            if (!first) ImGui::SameLine(0, sp);
            first = false;
            ui::KeyHelp(keys::Name(id), what);
        };
        help(keys::SpeedUp, "twice as fast"); help(keys::SpeedDown, "half"); help(keys::SpeedNormal, "normal");
        ui::Hint("Speeds the whole world up or down. Single player only: in multiplayer it stays normal.");
        if (note[0]) ui::Warn("%s", note);
    }
};

REGISTER_FEATURE(Speed);
