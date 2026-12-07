// Fly / noclip on foot: the game places the walker where we say every frame, so walls, gravity and
// falls do not apply. WASD along the camera, Space up, Ctrl down, Shift fast. F3 toggles.
#include "teleport.h"
#include "../feature.h"
#include "../input.h"
#include "../lang.h"
#include "../keys.h"
#include "../settings.h"
#include "../ui.h"
#include "imgui.h"
#include <cmath>
#include <cstdio>

struct Fly : Feature {
    bool on = false;
    float speed = 12.0f;
    float boost = 4.0f;
    bool land = true;
    bool have = false;
    game::Vec3 pos;
    float facing = 0;
    int flyingIn = -1;                 // machine number moved: the walker, or the machine sat in
    LARGE_INTEGER last{};
    char note[256] = "";

    const char* Name() override { return "Fly / noclip"; }
    const char* Page() override { return "Fly"; }
    const char* Tab() override { return "Move"; }
    int Order() override { return 20; }
    const char* Key() override { return keys::Name(keys::Fly); }
    bool Badge(char* b, size_t n) override { if (!on) return false; snprintf(b, n, T("FLY")); return true; }
    void Reset() override { if (on) Stop(); }
    void LoadSettings() override { speed = settings::F("fly.speed", 12.0f, 2.0f, 80.0f); boost = settings::F("fly.boost", 4.0f, 1.0f, 10.0f); land = settings::B("fly.land", true); }
    void SaveSettings() override { settings::Set("fly.speed", speed); settings::Set("fly.boost", boost); settings::Set("fly.land", land); }

    void Stop() {
        if (have && land && flyingIn >= 0 && game::Machine(size_t(flyingIn))) {
            float g;
            double up = flyingIn == int(game::PlayerMachine()) ? 1.0 : 1.5;
            if (game::GroundHeight(pos.x, pos.z, g) && pos.y > g) { pos.y = g + up; game::Place(size_t(flyingIn), pos, facing); }
        }
        on = false; have = false; flyingIn = -1;
    }

    void Tick() override {
        if (keys::Pressed(keys::Fly)) {
            if (on) { Stop(); ui::Toast("Fly off"); }
            else if (!game::Session()) ui::Toast("Load a site first");
            else { on = true; note[0] = 0; ui::Toast(game::Seat() >= 0 ? "Fly on (machine)" : "Fly on"); }
        }
        if (!on) return;
        if (!game::Session()) { on = false; have = false; return; }
        int seat = game::Seat();
        size_t me = seat >= 0 ? size_t(seat) : game::PlayerMachine();
        if (have && int(me) != flyingIn) have = false;                  // got in or out: start again from here

        LARGE_INTEGER now, freq; QueryPerformanceCounter(&now); QueryPerformanceFrequency(&freq);
        if (!have) {
            if (!tp::PlayerPos(pos)) { on = false; return; }
            facing = tp::PlayerYaw();
            pos.y += seat >= 0 ? 1.0 : 0.5;
            have = true; last = now; flyingIn = int(me);
        }
        double dt = double(now.QuadPart - last.QuadPart) / double(freq.QuadPart);
        last = now;
        if (dt > 0.1) dt = 0.1;

        game::Vec3 c; float yaw = 0, pitch = 0;
        bool cam = game::Camera(c, yaw, pitch);
        // the game's W / A / S / D by where they sit (Z / Q / S / D on AZERTY), as it reads its own
        double f = (input::Phys(input::kW) ? 1 : 0) - (input::Phys(input::kS) ? 1 : 0);
        double r = (input::Phys(input::kD) ? 1 : 0) - (input::Phys(input::kA) ? 1 : 0);
        double u = (keys::Down(keys::FlyUp) ? 1 : 0) - (keys::Down(keys::FlyDown) ? 1 : 0);
        double v = speed * (keys::Down(keys::FlyFast) ? boost : 1.0) * dt;
        // a machine keeps its heading (a chase camera would chase it round); Q / E turn it
        if (seat >= 0) facing += float(((input::Phys(input::kE) ? 1 : 0) - (input::Phys(input::kQ) ? 1 : 0)) * 1.6 * dt);
        if (cam) {
            pos.x += (std::sin(yaw) * f + std::cos(yaw) * r) * v;
            pos.z += (-std::cos(yaw) * f + std::sin(yaw) * r) * v;
        }
        pos.y += u * v;
        tp::ClampToMap(pos);
        if (!game::Place(me, pos, facing)) {
            snprintf(note, sizeof note, game::OnMainThread() ? T("the game refused the move") : T("not on the game thread (report this)"));
            on = false; have = false;
        }
    }

    void Shutdown() override { if (on) Stop(); }

    void Draw() override {
        bool want = on;
        char hint[256];
        snprintf(hint, sizeof hint, T("Walk through anything, no gravity. Works in machines too: it flies the machine, %s / %s turn it."),
                 input::ScanName(input::kQ), input::ScanName(input::kE));
        if (ui::Toggle("Fly", &want, hint)) {
            if (want) { on = true; note[0] = 0; } else Stop();
        }
        ui::Toggle("Set me down when I stop", &land);
        ui::Slider("Speed", &speed, 2, 80, "%.0f m/s", true);
        ui::Slider("Fast is", &boost, 1, 10, "%.0f\xC3\x97");
        float sp = 14 * ui::S();
        // the keys in the places of W / A / S / D and Q / E, named in the player's layout (Z / Q / S / D on AZERTY)
        ui::Key(input::ScanName(input::kW)); ImGui::SameLine(0, 2); ui::Key(input::ScanName(input::kA)); ImGui::SameLine(0, 2);
        ui::Key(input::ScanName(input::kS)); ImGui::SameLine(0, 2); ui::KeyHelp(input::ScanName(input::kD), "move");
        ImGui::SameLine(0, sp); ui::KeyHelp(keys::Name(keys::FlyUp), "up");
        ImGui::SameLine(0, sp); ui::KeyHelp(keys::Name(keys::FlyDown), "down");
        ImGui::SameLine(0, sp); ui::KeyHelp(keys::Name(keys::FlyFast), "fast");
        ui::Key(input::ScanName(input::kQ)); ImGui::SameLine(0, 2); ui::KeyHelp(input::ScanName(input::kE), "turn the machine you are flying");
        if (on && have) ui::Note("flying at %.0f, %.0f, %.0f", pos.x, pos.y, pos.z);
        if (note[0]) ui::Warn("%s", note);
    }
};

REGISTER_FEATURE(Fly);
