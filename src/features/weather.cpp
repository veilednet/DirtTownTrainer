// Weather and time of day. The session keeps the weather it is simulating in plain fields that the game's
// own tuning window edits in place (offsets of the public build; build.h has each build's weather block):
//   +0x804 snowfall, m/h      +0x80C air temperature, C      +0x860 rain, mm/h
//   +0x864 ground wetness 0..1   +0x884 season (0 summer, 1 fall, 2 winter, 3 spring)
// Its weather tick (+0xC6BCE0) lets rain spells come and go, so "hold" writes our figures every frame.
// A season is chosen with the game's own routine (+0xC6B670), the one a site's [weather] uses.
// The sky's clock is in the look settings at session + 0x253A8: +0x71C mode (0 the site's hour,
// 1 held at +0x720, 2 a day/night cycle of +0x724 minutes).
#include "../feature.h"
#include "../lang.h"
#include "../game.h"
#include "../settings.h"
#include "../ui.h"
#include "imgui.h"
#include <windows.h>
#include <cmath>
#include <cstdio>

namespace sky { extern bool melting; }       // Sky is melting the snow: it holds the air warm meanwhile

namespace {
    // where the session keeps them depends on the game's build (build.h): the weather block and the look settings
    uintptr_t Snow() { return game::B().weather + 0x04; }
    uintptr_t Temp() { return game::B().weather + 0x0C; }
    uintptr_t Rain() { return game::B().rain ? game::B().rain : game::B().weather + 0x60; }
    uintptr_t Wet() { return Rain() + 0x04; }
    uintptr_t Season() { return Rain() + game::B().rain_season; }
    uintptr_t Mode() { return game::B().look + game::B().look_shift + 0x71C; }
    uintptr_t Held() { return game::B().look + game::B().look_shift + 0x720; }
    uintptr_t Cycle() { return game::B().look + game::B().look_shift + 0x724; }

    bool Fin(float v, float lo, float hi) { return std::isfinite(v) && v >= lo && v <= hi; }

    bool CallSetSeason(uintptr_t session, unsigned char season) {
        uintptr_t fn = game::Fn(game::B().set_season);
        if (!fn) return false;
        __try {
            reinterpret_cast<void (*)(uintptr_t, unsigned char)>(fn)(session, season);
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }
}

struct Weather : Feature {
    bool hold = false;                       // write rain, snow and temperature every frame
    float rain = 0, snow = 0, temp = 15;
    int clock = 0;                           // 0 the site's, 1 held hour, 2 cycle
    float hour = 12, dayMin = 24;
    bool clockMine = false;                  // the clock is set here, not by the site (a kept setting)
    bool clockTouched = false;               // this site's own clock is noted in orig*, ours is written over it
    int origMode = 0; float origHeld = 12, origCycle = 24;
    uintptr_t seen = 0;                      // the session those originals belong to
    char note[256] = "";

    const char* Name() override { return "Weather & time"; }
    const char* Page() override { return "Weather"; }
    const char* Tab() override { return "World"; }
    int Order() override { return 15; }

    bool Badge(char* b, size_t n) override {
        if (!hold && !clockMine) return false;
        snprintf(b, n, hold && clockMine ? T("WEATHER+CLOCK") : hold ? T("WEATHER") : T("CLOCK"));
        return true;
    }

    // the live figures look like weather (a moved layout would not)
    bool Live(float& r, float& s, float& t, float& w, unsigned char& season) {
        return game::Read(Rain(), r) && game::Read(Snow(), s) && game::Read(Temp(), t) && game::Read(Wet(), w) && game::Read(Season(), season)
            && Fin(r, 0, 1000) && Fin(s, 0, 20) && Fin(t, -90, 90) && Fin(w, 0, 1) && season <= 3;
    }
    bool Sky(int& mode, float& held, float& cycle) {
        return game::Read(Mode(), mode) && game::Read(Held(), held) && game::Read(Cycle(), cycle)
            && mode >= 0 && mode <= 2 && Fin(held, 0, 24) && Fin(cycle, 0.01f, 100000);
    }
    // in someone else's game the host decides the weather
    bool Guest() {
        unsigned char net = 0; int me = 0;
        return game::Read(game::B().networked, net) && game::Read(game::B().local_player, me) && net && me != 0;
    }

    void GameWeatherBack() {                 // let the game pick the season's weather again
        float r, s, t, w; unsigned char season;
        if (!Live(r, s, t, w, season) || !game::OnMainThread() || !game::Fn(game::B().set_season)) return;
        CallSetSeason(game::Session(), season);
    }
    void LoadSettings() override {
        hold = settings::B("weather.hold", false);
        rain = settings::F("weather.rain", 0); snow = settings::F("weather.snow", 0); temp = settings::F("weather.temp", 15);
        clockMine = settings::B("clock.mine", false);
        clock = int(settings::F("clock.mode", 0)); hour = settings::F("clock.hour", 12); dayMin = settings::F("clock.day", 24);
        if (!Fin(rain, 0, 100) || !Fin(snow, 0, 1) || !Fin(temp, -40, 40)) { hold = false; rain = snow = 0; temp = 15; }
        if (clock < 0 || clock > 2 || !Fin(hour, 0, 24) || !Fin(dayMin, 1, 120)) { clockMine = false; clock = 0; hour = 12; dayMin = 24; }
    }
    void SaveSettings() override {
        settings::Set("weather.hold", hold);
        if (hold) { settings::Set("weather.rain", rain); settings::Set("weather.snow", snow); settings::Set("weather.temp", temp); }
        settings::Set("clock.mine", clockMine);
        if (clockMine) { settings::Set("clock.mode", float(clock)); settings::Set("clock.hour", hour); settings::Set("clock.day", dayMin); }
    }

    void ClockBack() {
        clockMine = false;
        if (!clockTouched) return;
        int m; float h, c;
        if (game::Session() == seen && Sky(m, h, c)) { game::Write(Mode(), origMode); game::Write(Held(), origHeld); game::Write(Cycle(), origCycle); }
        clockTouched = false; clock = origMode;
    }
    void TouchClock() {
        clockMine = true;
        if (clockTouched) return;
        int m; float h, c;
        if (!Sky(m, h, c)) return;
        origMode = m; origHeld = h; origCycle = c; clockTouched = true;
    }

    void Reset() override {
        if (hold) { hold = false; GameWeatherBack(); }
        ClockBack();
    }
    void Shutdown() override { Reset(); }

    void Tick() override {
        uintptr_t s = game::Session();
        if (s != seen) {                     // another site: its sky is its own, nothing of ours is in it
            seen = s; clockTouched = false;
        }
        if (!s || Guest()) return;
        if (clockMine && !clockTouched) TouchClock();          // a kept clock: note this site's own, then ours goes over it
        float r, sn, t, w; unsigned char season;
        if (hold && !sky::melting && Live(r, sn, t, w, season)) {
            if (r != rain) game::Write(Rain(), rain);
            if (sn != snow) game::Write(Snow(), snow);
            if (t != temp) game::Write(Temp(), temp);
        }
        if (clockTouched) {
            int m; float h, c;
            if (Sky(m, h, c)) {
                if (m != clock) game::Write(Mode(), clock);
                if (clock == 1 && h != hour) game::Write(Held(), hour);
                if (clock == 2 && c != dayMin) game::Write(Cycle(), dayMin);
            }
        }
    }

    void Draw() override {
        float r, sn, t, w; unsigned char season;
        if (!game::Session()) { ui::Hint("Load a site to change its weather."); return; }
        if (!Live(r, sn, t, w, season)) { ui::Warn("This game version keeps its weather somewhere else."); return; }
        bool guest = Guest();
        if (guest) ui::Hint("The host controls the weather in multiplayer.");
        ImGui::BeginDisabled(guest);

        bool was = hold;
        ui::Toggle("Set the weather myself", &hold);
        if (hold && !was) { rain = r; snow = sn; temp = t; }
        if (!hold && was) GameWeatherBack();
        if (!hold) { rain = r; snow = sn; temp = t; }          // show what the game is doing

        static const char* presets[] = { "Clear", "Shower", "Downpour", "Snow", "Blizzard" };
        static const float pr[][3] = { { 0, 0, 18 }, { 6, 0, 12 }, { 60, 0, 9 }, { 0, 0.15f, -4 }, { 0, 0.8f, -12 } };
        int sel = -1;
        if (hold) for (int i = 0; i < 5; ++i) if (rain == pr[i][0] && snow == pr[i][1] && temp == pr[i][2]) sel = i;
        int p = ui::Pick("Now", presets, 5, sel);
        if (p >= 0) { hold = true; rain = pr[p][0]; snow = pr[p][1]; temp = pr[p][2]; }

        bool moved = false;
        moved |= ui::Slider("Rain", &rain, 0, 100, "%.0f mm/h");
        moved |= ui::Slider("Snowfall", &snow, 0, 1, "%.2f m/h");
        moved |= ui::Slider("Temperature", &temp, -40, 40, "%.0f \xC2\xB0" "C");
        if (moved) hold = true;                                  // dragging a figure takes the weather over

        float wet = w;
        if (ui::Slider("Ground wetness", &wet, 0, 1, "%.2f")) game::Write(Wet(), wet);

        static const char* seasons[] = { "Summer", "Fall", "Winter", "Spring" };
        int pick = ui::Pick("Season", seasons, 4, season);
        if (pick >= 0 && pick != season) {
            if (!game::Fn(game::B().set_season) || !game::OnMainThread()) snprintf(note, sizeof note, T("the game's season routine has moved in this version"));
            else if (!CallSetSeason(game::Session(), static_cast<unsigned char>(pick))) snprintf(note, sizeof note, T("the game refused the season"));
            else { note[0] = 0; ui::Toast("%s", seasons[pick]); }
        }

        int m; float h, c;
        if (Sky(m, h, c)) {
            ui::Sub("Time of day");
            if (!clockMine) { clock = m; hour = h; dayMin = c; }
            static const char* modes[] = { "Site's", "Hold", "Day & night" };
            int cm = ui::Pick("Clock", modes, 3, clock);
            if (cm == 0 && clockMine) ClockBack();                  // the site's own clock again: ours lets go
            else if (cm > 0 && cm != clock) { TouchClock(); clock = cm; }
            if (clock != 2) {
                if (ui::Slider("Hour", &hour, 0, 24, "%.1f h")) { TouchClock(); clock = 1; }
                static const char* hl[] = { "Dawn", "Noon", "Dusk", "Night" };
                static const float hv[] = { 6.5f, 12, 19.5f, 0 };
                int hs = -1; if (clock == 1) for (int i = 0; i < 4; ++i) if (hour == hv[i]) hs = i;
                int hp = ui::Pick("Set", hl, 4, hs);
                if (hp >= 0) { TouchClock(); clock = 1; hour = hv[hp]; }
            } else if (ui::Slider("A day lasts", &dayMin, 1, 120, "%.0f min", true)) TouchClock();
        }
        ImGui::EndDisabled();
        if (note[0]) ui::Warn("%s", note);
        ui::Hint(hold ? "Your figures are held until you untick the box; then the season's own weather returns."
                      : "Showing the game's own weather. Pick a preset or drag a figure to take over.");
    }
};

REGISTER_FEATURE(Weather);
