// Machines: every machine on the site, where it is, go to it or bring it to you.
#include "teleport.h"
#include "../feature.h"
#include "../lang.h"
#include "../input.h"
#include "../keys.h"
#include "../log.h"
#include "../ui.h"
#include "imgui.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

struct Machines : Feature {
    char note[256] = "";
    int lastSeat = -1;                 // the machine you last sat in

    const char* Name() override { return "Machines"; }
    const char* Key() override { return keys::Note(keys::BackToMachine); }

    // the card's note line and a pop-up, the pop-up with a capital
    void Say(const char* fmt, const char* what) {
        snprintf(note, sizeof note, T(fmt), T(what));
        char t[256]; snprintf(t, sizeof t, "%s", note);
        if (t[0] >= 'a' && t[0] <= 'z') t[0] -= 32;
        ui::Toast("%s", t);
    }

    void Tick() override {
        if (!game::Session()) { lastSeat = -1; return; }
        int seat = game::Seat();
        if (seat >= 0) lastSeat = seat;
        static int logged = -2;                          // the log notes every get in / out
        if (seat != logged) {
            logged = seat;
            char name[64] = "on foot"; if (seat >= 0) game::MachineName(size_t(seat), name, sizeof name);
            Log("seat: %d (%s)", seat, name);
        }
        if (keys::Pressed(keys::BackToMachine)) BackToMachine();
    }

    // stand beside the machine you last drove
    void BackToMachine() {
        if (game::Seat() >= 0) { ui::Toast("You are in it"); return; }
        game::Vec3 p;
        if (lastSeat < 0 || !game::Machine(size_t(lastSeat)) || !game::MachinePos(size_t(lastSeat), p) || !OnSite(p)) {
            ui::Toast("No machine driven yet this visit"); return;
        }
        char raw[64] = "", name[64] = "machine";
        if (game::MachineName(size_t(lastSeat), raw, sizeof raw)) tp::Pretty(raw, name, sizeof name);
        const char* why = "";
        game::Vec3 t = p; t.x += 4.0;
        bool ok = tp::Player(t, true, &why);
        if (ok) Say("back at the %s", name); else Say("could not go back: %s", why);
    }

    // the class name as the game knows it ("excavator", "pipe", "forward_station"...)
    static bool Class(size_t i, char* out, size_t n) { return game::MachineClass(i, out, n); }

    static bool IsVehicle(const char* cls) {
        static const char* v[] = { "excavator", "large_loader", "medium_loader", "dozer", "compactor", "hauler", "truck",
                                   "hooklift", "tractor", "bandvagn", "dirtbike", "snowmobile", "feeder", "wheeled_crusher", "screener" };
        for (auto* c : v) if (!strcmp(cls, c)) return true;
        return false;
    }

    // stowed machines of yours that the game will bring out of the depot (checked once a second)
    char stowed[16][24]{}; int nStowed = 0; ULONGLONG lastDepot = 0;
    void CheckDepot() {
        if (GetTickCount64() - lastDepot < 1000) return;
        lastDepot = GetTickCount64();
        static const char* v[] = { "excavator", "large_loader", "medium_loader", "dozer", "compactor", "hauler", "truck",
                                   "hooklift", "tractor", "bandvagn", "dirtbike", "snowmobile", "feeder", "wheeled_crusher", "screener" };
        nStowed = 0;
        for (auto* c : v) if (nStowed < 16 && !game::CanBringOut(c)) strcpy_s(stowed[nStowed++], c);
    }

    void BringOut(const char* cls, game::Vec3 me) {
        char nice[96]; tp::Pretty(cls, nice, sizeof nice);
        const char* why = game::CanBringOut(cls);
        int i = why ? -1 : game::BringOut(cls);
        if (i < 0) { Say(why ? "could not bring it out: %s" : "%s", why ? why : "the game did not bring it out"); return; }
        Log("depot: %s brought out as machine %d", cls, i);
        lastDepot = 0;
        game::Vec3 c; float yaw = 0, pitch = 0; game::Camera(c, yaw, pitch);
        game::Vec3 t{ me.x + std::sin(yaw) * 12.0, me.y, me.z - std::cos(yaw) * 12.0 };
        tp::ClampToMap(t);
        float g; if (game::GroundHeight(t.x, t.z, g)) t.y = g + 1.5;
        bool placed = game::Place(size_t(i), t, yaw + 3.14159265f);
        Say(placed ? "%s brought out in front of you" : "%s brought out at the station", nice);
    }

    // The site's own working gear: the load-out's feeder, its two trucks and their tippers. The game locks
    // them ("The load-out runs itself") and sells your ore through them, so this card never moves them.
    // Machines you bought are named "delivered_...", so they are not caught by this.
    static bool Fixture(const char* name) {
        static const char* fixed[] = { "feeder", "hooklift", "hooklift_2", "hooklift_tipper", "hooklift_2_tipper" };
        for (auto* f : fixed) if (!strcmp(name, f)) return true;
        return false;
    }
    static bool Fixture(size_t i) { char name[64]; return game::MachineName(i, name, sizeof name) && Fixture(name); }
    // another player's machine (in someone's multiplayer game): yours to look at, not to move
    static bool Theirs(size_t i) { int me = 0, who = game::Owner(i); game::Read(game::B().local_player, me); return who >= 0 && who != me; }

    // Where the site put its feeder. Valley's is known from its site file (valley.toml: feeder at
    // x 297.367 z 205.411 yaw -90) and the game's own log ("feeder anchored at (297.37, 31.21, 205.41)");
    // any other site is read from the roster in memory.
    static bool FeederHome(size_t i, game::Vec3& p, float& yaw, const char** from) {
        double x0, z0, x1, z1;
        if (game::MapRect(x0, z0, x1, z1) && std::fabs(x0 + 224) < 1 && std::fabs(z0 + 648) < 1 && std::fabs(x1 - 456) < 1 && std::fabs(z1 - 280) < 1) {
            p.x = 297.367; p.y = 31.21; p.z = 205.411; yaw = -1.5707963f; *from = "Valley's site file";
            return true;
        }
        float g = 0;
        if (!game::SiteSpot(i, p, yaw) || !game::GroundHeight(p.x, p.z, g)) return false;
        p.y = g + 0.71; *from = "the site's roster";
        return true;
    }

    void FeederBack(size_t i) {
        game::Vec3 home{}; float yaw = 0; const char* from = "";
        if (!Fixture(i) || !FeederHome(i, home, yaw, &from)) { Say("%s", "this site's spot for the feeder is not known"); return; }
        bool ok = game::Place(i, home, yaw);
        Log("feeder: put back at %.2f %.2f %.2f heading %.0f deg (%s): %s", home.x, home.y, home.z, yaw * 57.29578f, from, ok ? "placed" : "refused");
        Say("%s", ok ? "feeder back where the site put it: save, then load the site again" : "the game refused to move the feeder");
    }

    // every vehicle in a row in front of you, 10 m apart
    void LineUp(game::Vec3 me) {
        game::Vec3 c; float yaw = 0, pitch = 0; game::Camera(c, yaw, pitch);
        double fx = std::sin(yaw), fz = -std::cos(yaw), rx = std::cos(yaw), rz = std::sin(yaw);
        size_t self = game::PlayerMachine(); int seat = game::Seat();
        std::vector<size_t> list;
        for (size_t i = 0, n = game::MachineCount(); i < n; ++i) {
            char cls[32]; game::Vec3 p;
            if (i == self || int(i) == seat || !game::Machine(i) || !Class(i, cls, sizeof cls) || !IsVehicle(cls) || Fixture(i) || Theirs(i)) continue;
            if (!game::MachinePos(i, p) || !OnSite(p)) continue;
            list.push_back(i);
        }
        int moved = 0;
        for (size_t k = 0; k < list.size(); ++k) {
            double side = (double(k) - (list.size() - 1) / 2.0) * 10.0;
            game::Vec3 t{ me.x + fx * 18 + rx * side, me.y, me.z + fz * 18 + rz * side };
            tp::ClampToMap(t);
            float g; if (game::GroundHeight(t.x, t.z, g)) t.y = g + 1.5;
            if (game::Place(list[k], t, yaw + 3.14159265f)) ++moved;      // facing you
        }
        char what[32]; snprintf(what, sizeof what, "%d", moved);
        Say(moved ? "%s machines lined up in front of you" : "no machines to line up%s", moved ? what : "");
    }
    const char* Tab() override { return "World"; }
    int Order() override { return 20; }

    static bool OnSite(const game::Vec3& p) { return std::fabs(p.x) + std::fabs(p.z) > 0.01 && std::fabs(p.x) < 1e5 && std::fabs(p.z) < 1e5; }

    void Draw() override {
        if (!game::Session()) { ui::Hint("Load into a site to use this."); return; }
        game::Vec3 me; bool haveMe = tp::PlayerPos(me);
        size_t self = game::PlayerMachine();
        int seat = game::Seat();
        float k = ui::S(), gap = 5 * k, half = float(int((ImGui::GetContentRegionAvail().x - gap) / 2));
        ImGui::BeginDisabled(lastSeat < 0 || seat >= 0);
        if (ui::Button("Back to my machine", ImVec2(half, 0))) BackToMachine();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip(T("%s: stand beside the machine you last drove."), keys::Vk(keys::BackToMachine) ? keys::Name(keys::BackToMachine) : T("Back to my machine"));
        ImGui::EndDisabled();
        ImGui::SameLine(0, gap);
        if (ui::Button("Line up all here", ImVec2(-1, 0)) && haveMe) LineUp(me);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("Every vehicle on the site in a row in front of you, facing you."));
        ImGui::Dummy(ImVec2(0, 2 * k));
        size_t n = game::MachineCount();
        int feederOff = -1;
        // as tall as its rows, so the whole list is read without scrolling; a list longer than the screen scrolls
        int rows = 0;
        for (size_t i = 0; i < n; ++i) {
            char nm[64];
            if (game::Machine(i) && game::MachineName(i, nm, sizeof nm) && (i == self || strncmp(nm, "walker", 6))) ++rows;
        }
        float rowH = ImGui::GetFrameHeight() + ImGui::GetStyle().CellPadding.y * 2;
        float room = ImGui::GetIO().DisplaySize.y * 0.9f - 330 * k;
        float tableH = rowH * (rows < 3 ? 3 : rows) + ImGui::GetTextLineHeightWithSpacing() + 6 * k;
        if (tableH > room) tableH = room > rowH * 4 ? room : rowH * 4;
        if (ImGui::BeginTable("##machines", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersInnerH,
                              ImVec2(0, tableH))) {
            ImGui::TableSetupColumn(T("MACHINE"), ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn(T("WHERE"));
            ImGui::TableSetupColumn(T("AWAY"));
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 118 * k);
            ImGui::TableSetupScrollFreeze(0, 1);
            {
                ui::Font f(ui::fine, ui::kSmall);
                ImGui::PushStyleColor(ImGuiCol_Text, ui::kMuted);
                ImGui::TableHeadersRow();
                ImGui::PopStyleColor();
            }
            for (size_t i = 0; i < n; ++i) {
                if (!game::Machine(i)) continue;
                char name[64];
                if (!game::MachineName(i, name, sizeof name)) continue;
                if (i != self && !strncmp(name, "walker", 6)) continue;      // other players' slots
                game::Vec3 p;
                bool on = game::MachinePos(i, p) && OnSite(p);
                ImGui::PushID(int(i));
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                char nice[96]; tp::Pretty(name, nice, sizeof nice);
                if (i == self) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(ui::kRed), T("you"));
                else if (int(i) == seat) { ui::Font f(ui::bold, ui::kLabel); ImGui::Text(T("%s (driving)"), nice); }
                else ImGui::TextUnformatted(nice);
                {
                    ui::Font f(ui::mono, ui::kMono);
                    ImGui::TableNextColumn();
                    if (on) ImGui::Text("%.0f, %.0f", p.x, p.z); else ImGui::TextDisabled(T("stowed"));
                    ImGui::TableNextColumn();
                    if (on && haveMe) ImGui::Text("%.0f m", std::sqrt((p.x - me.x) * (p.x - me.x) + (p.z - me.z) * (p.z - me.z)));
                }
                ImGui::TableNextColumn();
                if (on && i != self && int(i) != seat) {
                    if (ui::SmallButton("Go")) {
                        const char* why; game::Vec3 t = p; t.x += 4.0;
                        bool ok = tp::Player(t, true, &why);
                        snprintf(note, sizeof note, ok ? T("went to %s") : T("go failed: %s"), ok ? nice : why);
                    }
                    ImGui::SameLine(0, gap);
                    if (Fixture(name)) { ui::Dim("site's"); if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("The site's own load-out. The trainer never moves it.")); }
                    else if (Theirs(i)) { ui::Dim("theirs"); if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("Another player's machine. The trainer does not move it.")); }
                    else if (ui::SmallButton("Bring") && haveMe) Bring(i, nice, me);
                }
                if (on && !strcmp(name, "feeder")) {                       // off its spot: offer to put it back
                    game::Vec3 home{}; float hy = 0; const char* from = "";
                    if (FeederHome(i, home, hy, &from) && std::hypot(p.x - home.x, p.z - home.z) > 0.25) feederOff = int(i);
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        // a load-out truck whose tipper is not on its hook (it rides 1.9 m from the truck's centre) never loads
        int trucks[8], tippers[8];
        for (int j = 0, nt = game::LoadoutTrucks(trucks, tippers, 8); j < nt; ++j) {
            game::Vec3 a, b; char raw[64], nice[96], text[192];
            if (!game::MachinePos(trucks[j], a) || !game::MachinePos(tippers[j], b) || !game::MachineName(trucks[j], raw, sizeof raw) || !Fixture(raw)) continue;
            if (std::hypot(a.x - b.x, a.z - b.z) < 4.0) continue;
            tp::Pretty(raw, nice, sizeof nice);
            ui::Warn("%s has lost its tipper.", nice);
            snprintf(text, sizeof text, T("Send %s round again##%d"), nice, j);
            if (ui::Button(text, ImVec2(-1, 0))) {
                bool ok = game::LoadoutSendOut(size_t(trucks[j]));
                Log("loadout: %s (machine %d, tipper %d) sent out by the game's own leave: %s", raw, trucks[j], tippers[j], ok ? "done" : "refused");
                Say(ok ? "%s sent off the site: it comes back with its tipper" : "the game refused to send %s out", nice);
            }
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("The game's own way: the truck and its tipper leave the site, then come back down the road as a pair."));
        }
        if (feederOff >= 0) {
            ui::Warn("The load-out's feeder is not where the site put it.");
            if (ui::Button("Put the feeder back", ImVec2(-1, 0))) FeederBack(size_t(feederOff));
            if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("Sets it on its pad, facing the way the site built it. Then save and load the site again: the game sets its trucks out afresh."));
        }
        CheckDepot();
        if (nStowed) {
            ui::Sub("In the depot");
            for (int j = 0; j < nStowed; ++j) {
                if (j % 2) ImGui::SameLine(0, gap);
                char nice[96], text[192]; tp::Pretty(stowed[j], nice, sizeof nice);
                snprintf(text, sizeof text, T("Bring out: %s##%d"), nice, j);
                if (ui::Button(text, ImVec2(j % 2 ? -1.0f : half, 0)) && haveMe) BringOut(stowed[j], me);
            }
            ui::Hint("Your machines that are stowed. They arrive 12 m in front of you.");
        }
        ui::Hint("Go takes you beside it. Bring puts it 8 m in front of you. The site's load-out (feeder, trucks, tippers) is never moved.");
        if (note[0]) ui::Note("%s", note);
    }

    void Bring(size_t i, const char* name, game::Vec3 me) {
        if (Fixture(i)) { Say("the %s is the site's own and stays where it is", name); return; }
        if (Theirs(i)) { Say("the %s is another player's", name); return; }
        game::Vec3 c; float yaw = 0, pitch = 0;
        game::Camera(c, yaw, pitch);
        game::Vec3 t{ me.x + std::sin(yaw) * 8.0, me.y, me.z - std::cos(yaw) * 8.0 };
        tp::ClampToMap(t);
        float g; if (game::GroundHeight(t.x, t.z, g)) t.y = g + 1.0;
        bool ok = game::Place(i, t, tp::PlayerYaw());
        snprintf(note, sizeof note, ok ? T("brought %s") : T("bring %s failed"), name);
    }
};

REGISTER_FEATURE(Machines);
