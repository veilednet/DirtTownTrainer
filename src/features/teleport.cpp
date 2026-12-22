// Teleport: to the crosshair, forward, to typed coordinates, and to saved spots.
#include "teleport.h"
#include "../feature.h"
#include "../lang.h"
#include "../input.h"
#include "../keys.h"
#include "../paths.h"
#include "../settings.h"
#include "../ui.h"
#include "imgui.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace tp {
    namespace {
        std::vector<game::Vec3> g_back;                  // where each teleport started, newest last
        long long g_backSite = 0;                        // the site those are on
        // B().site_path: session std::string, the site's .toml (".../sites/valley/valley.toml")
    }

    long long SiteKey() {
        uintptr_t p = 0; size_t len = 0; char path[512];
        if (!game::Session() || !game::Read(game::SitePath(), p) || !game::Read(game::SitePath() + 8, len) || len < 6 || len >= sizeof path
            || !game::CopyIn(p, path, len)) return 0;
        path[len] = 0;
        if (strcmp(path + len - 5, ".toml")) return 0;
        const char* name = path;
        for (const char* c = path; *c; ++c) if (*c == '/' || *c == '\\') name = c + 1;
        unsigned long long h = 1469598103934665603ull;                // FNV-1a of the file's name: the same site, every launch
        for (const char* c = name; *c; ++c) { h ^= (unsigned char)(*c >= 'A' && *c <= 'Z' ? *c + 32 : *c); h *= 1099511628211ull; }
        long long k = (long long)(h >> 1);
        return k ? k : 1;
    }
    bool SpotHere(const Spot& s) { return s.site == 0 || s.site == SiteKey(); }
    bool GoToSpot(const Spot& s, const char** why) {
        float g; bool under = game::GroundHeight(s.p.x, s.p.z, g) && s.p.y < g + 0.3;   // the ground was raised since
        return Player(s.p, under, why);
    }

    std::vector<Spot>& Spots() { static std::vector<Spot> s; return s; }

    void Pretty(const char* raw, char* out, size_t n) {
        if (!n) return;
        // a mod machine: the name its mod gives it ("hooklift_d379_2" -> "Long-hood dump truck 2"), from the loader
        using MdFn = int (*)(const char*, char*, unsigned);
        static MdFn md = nullptr; static bool looked = false;
        if (!looked) {
            looked = true;
            wchar_t p[MAX_PATH];
            DWORD k = GetModuleFileNameW(nullptr, p, MAX_PATH);
            wchar_t* s = k && k < MAX_PATH ? wcsrchr(p, L'\\') : nullptr;
            if (s && size_t(s + 1 - p) + 12 < MAX_PATH) {
                wcscpy_s(s + 1, MAX_PATH - size_t(s + 1 - p), L"version.dll");
                if (HMODULE m = GetModuleHandleW(p)) md = reinterpret_cast<MdFn>(GetProcAddress(m, "ModLoaderMachineDisplay"));
            }
        }
        if (md && md(raw, out, unsigned(n))) return;
        if (!strncmp(raw, "delivered_", 10)) raw += 10;
        // the class's word in the player's language ("excavator_2" -> "Pelle hydraulique 2"), the number kept
        char base[48]; size_t b = 0;
        while (raw[b] && raw[b] != '_' && !(raw[b] >= '0' && raw[b] <= '9') && b + 1 < sizeof base) { base[b] = raw[b]; ++b; }
        base[b] = 0;
        const char* word = b ? T(base) : base;
        if (word != base) {
            const char* rest = raw + b;
            while (*rest == '_') ++rest;
            snprintf(out, n, *rest ? "%s %s" : "%s", word, rest);
            for (char* c = out; *c; ++c) if (*c == '_') *c = ' ';
            wchar_t w[64];                                              // a capital first letter, in any alphabet
            int wn = MultiByteToWideChar(CP_UTF8, 0, out, -1, w, 64);
            if (wn > 1) { CharUpperBuffW(w, 1); WideCharToMultiByte(CP_UTF8, 0, w, -1, out, int(n), nullptr, nullptr); }
            return;
        }
        size_t i = 0;
        for (; raw[i] && i + 1 < n; ++i) out[i] = raw[i] == '_' ? ' ' : raw[i];
        out[i] = 0;
        if (out[0] >= 'a' && out[0] <= 'z') out[0] -= 32;
    }

    bool HasBack() { return !g_back.empty() && SiteKey() == g_backSite; }

    bool ClampToMap(game::Vec3& p, double inset) {
        double x0, z0, x1, z1;
        if (!game::MapRect(x0, z0, x1, z1)) return true;
        p.x = p.x < x0 + inset ? x0 + inset : p.x > x1 - inset ? x1 - inset : p.x;
        p.z = p.z < z0 + inset ? z0 + inset : p.z > z1 - inset ? z1 - inset : p.z;
        return true;
    }

    bool PlayerPos(game::Vec3& p) {
        int seat = game::Seat();
        if (seat >= 0) return game::MachinePos(seat, p);
        uintptr_t w = game::Walker();
        double v[3];
        if (!w || !game::CopyIn(w + game::B().w_pos, v, sizeof v)) return false;
        p = { v[0], v[1], v[2] };
        return true;
    }

    float PlayerYaw() {
        float y = 0;
        if (uintptr_t w = game::Walker()) game::ReadAt(w + game::B().w_yaw, y);
        return std::isfinite(y) ? y : 0.0f;
    }

    bool Player(game::Vec3 p, bool ground, const char** why) {
        const char* dummy; if (!why) why = &dummy;
        if (!game::Session()) { *why = "not in a site"; return false; }
        if (!game::Ready()) { *why = "this game build is not the one the trainer knows"; return false; }
        if (!game::OnMainThread()) { *why = "not on the game thread (report this)"; return false; }
        int seat = game::Seat();
        ClampToMap(p);
        if (ground) {
            float g;
            if (game::GroundHeight(p.x, p.z, g)) p.y = g + 1.0;                    // the height field is bare terrain: drop in from a metre up
        }
        size_t idx = seat >= 0 ? size_t(seat) : game::PlayerMachine();
        game::Vec3 from; bool haveFrom = PlayerPos(from);
        if (!game::Place(idx, p, PlayerYaw())) { *why = "the game refused"; return false; }
        long long site = SiteKey();
        if (site != g_backSite) { g_back.clear(); g_backSite = site; }   // another site's places mean nothing here
        if (haveFrom) {
            double dx = from.x - p.x, dz = from.z - p.z;
            if (dx * dx + dz * dz > 4.0) {
                g_back.push_back(from);
                if (g_back.size() > 20) g_back.erase(g_back.begin());
            }
        }
        *why = "";
        return true;
    }

    bool Back(const char** why) {
        const char* dummy; if (!why) why = &dummy;
        if (SiteKey() != g_backSite) { g_back.clear(); g_backSite = SiteKey(); }
        if (g_back.empty()) { *why = "nowhere to go back to"; return false; }
        game::Vec3 p = g_back.back();
        g_back.pop_back();
        size_t left = g_back.size();
        if (!Player(p, false, why)) { g_back.push_back(p); return false; }
        if (g_back.size() > left) g_back.pop_back();      // the jump back is not itself something to undo
        return true;
    }

    bool Crosshair(game::Vec3& hit) {
        game::Vec3 c; float yaw, pitch;
        if (!game::Camera(c, yaw, pitch)) return false;
        double dx = std::sin(yaw) * std::cos(pitch), dy = std::sin(pitch), dz = -std::cos(yaw) * std::cos(pitch);
        float g;
        double prev = 0;
        for (double t = 1.0; t < 1500.0; t += 0.5 + t * 0.01) {
            double x = c.x + dx * t, y = c.y + dy * t, z = c.z + dz * t;
            if (!game::GroundHeight(x, z, g)) return false;
            if (y <= g) {                                // crossed: refine between prev and t
                double a = prev, b = t;
                for (int i = 0; i < 20; ++i) {
                    double m = (a + b) / 2;
                    game::GroundHeight(c.x + dx * m, c.z + dz * m, g);
                    (c.y + dy * m <= g ? b : a) = m;
                }
                hit = { c.x + dx * b, 0, c.z + dz * b };
                game::GroundHeight(hit.x, hit.z, g); hit.y = g;
                return true;
            }
            prev = t;
        }
        return false;
    }
}

namespace {
    std::wstring SpotsFile() { return paths::Data(L"spots.txt"); }
}

struct Teleport : Feature {
    float forward = 25.0f;
    double target[3] = { 0, 0, 0 };
    bool targetGround = true;
    std::vector<tp::Spot>& spots = tp::Spots();
    char spotName[48] = "";
    char note[256] = "";
    bool loaded = false;

    const char* Name() override { return "Teleport"; }
    const char* Tab() override { return "Move"; }
    int Order() override { return 10; }
    const char* Key() override { return keys::Note(keys::Teleport); }

    void Note(bool ok, const char* what, const char* why) {
        what = T(what); why = T(why);
        snprintf(note, sizeof note, ok ? "%s" : T("%s failed: %s"), what, why);
        if (ok) { char t[256]; snprintf(t, sizeof t, "%s", what); if (t[0] >= 'a' && t[0] <= 'z') t[0] -= 32; ui::Toast("%s", t); }
        else ui::Toast("%s", note);
    }

    void LoadSettings() override { forward = settings::F("tp.forward", 25.0f, 5.0f, 300.0f); targetGround = settings::B("tp.ground", true); }
    void SaveSettings() override { settings::Set("tp.forward", forward); settings::Set("tp.ground", targetGround); }

    void GoBack() { const char* why = ""; bool ok = tp::Back(&why); Note(ok, "went back", why); }

    // the forward station is where loads are sold; nearly every trip starts or ends there
    void ToStation() {
        const char* why = "no forward station on this site";
        bool ok = false;
        for (size_t i = 0, n = game::MachineCount(); i < n && !ok; ++i) {
            char raw[64]; game::Vec3 m;
            if (!game::MachineName(i, raw, sizeof raw) || !strstr(raw, "station") || !game::MachinePos(i, m)) continue;
            game::Vec3 c; float yaw, pitch;
            double a = game::Camera(c, yaw, pitch) ? yaw : 0.0;
            m.x -= std::sin(a) * 12; m.z += std::cos(a) * 12;          // stand 12 m in front of it, looking at it
            ok = tp::Player(m, true, &why);
        }
        Note(ok, "teleported to the station", why);
    }

    void Load() {
        loaded = true;
        spots.clear();
        if (FILE* f = paths::Read(SpotsFile())) {
            char line[256];
            while (fgets(line, sizeof line, f)) {                   // "S <site> x y z name", or (older) "x y z name"
                double x, y, z; char name[128] = ""; long long site = 0;
                if (line[0] == 'S' && sscanf(line, "S %lld %lf %lf %lf %127[^\n]", &site, &x, &y, &z, name) >= 4) spots.push_back({ name, { x, y, z }, site });
                else if (sscanf(line, "%lf %lf %lf %127[^\n]", &x, &y, &z, name) >= 3) spots.push_back({ name, { x, y, z }, 0 });
            }
            fclose(f);
        }
    }

    void Save() {
        if (FILE* f = paths::Write(SpotsFile())) {
            for (auto& s : spots) fprintf(f, "S %lld %.3f %.3f %.3f %s\n", s.site, s.p.x, s.p.y, s.p.z, s.name.c_str());
            paths::Commit(f, SpotsFile());
        }
    }

    void ToCrosshair() {
        game::Vec3 hit; const char* why = "no ground in view";
        bool ok = tp::Crosshair(hit) && tp::Player(hit, true, &why);
        Note(ok, "teleported to the crosshair", why);
    }

    void Forward(double d) {
        game::Vec3 p, c; float yaw, pitch; const char* why = "no position";
        bool ok = false;
        if (tp::PlayerPos(p) && game::Camera(c, yaw, pitch)) {
            p.x += std::sin(yaw) * d; p.z -= std::cos(yaw) * d;
            ok = tp::Player(p, true, &why);
        }
        Note(ok, "moved forward", why);
    }

    void Tick() override {
        if (!loaded) Load();
        if (!game::Session()) return;
        if (keys::Pressed(keys::Teleport)) ToCrosshair();
        if (keys::Pressed(keys::Jump)) Forward(forward);
        if (keys::Pressed(keys::Back)) GoBack();
    }

    void Draw() override {
        if (!game::Session()) { ui::Hint("Load into a site to use this."); return; }
        game::Vec3 p;
        int seat = game::Seat();
        char seatName[64] = "on foot";
        if (seat >= 0) game::MachineName(seat, seatName, sizeof seatName);
        if (tp::PlayerPos(p)) ui::Hint("You are at %.0f, %.0f, %.0f (%s)%s", p.x, p.y, p.z, seatName,
                                       seat >= 0 ? ". Teleports take the machine with you." : "");

        float gap = 5 * ui::S(), half = float(int((ImGui::GetContentRegionAvail().x - gap) / 2));
        char cross[192]; snprintf(cross, sizeof cross, T("To crosshair (%s)###cross"), keys::Tag(keys::Teleport));
        if (ui::Button(keys::Tidy(cross), ImVec2(half, 0))) ToCrosshair();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip(T("Wherever the middle of your camera view meets the ground."));
        ImGui::SameLine(0, gap);
        char fwd[192]; snprintf(fwd, sizeof fwd, T("Forward %.0f m (%s)###fwd"), forward, keys::Tag(keys::Jump));
        if (ui::Button(keys::Tidy(fwd), ImVec2(-1, 0))) Forward(forward);
        ImGui::BeginDisabled(!tp::HasBack());
        char bk[192]; snprintf(bk, sizeof bk, T("Back (%s)###back"), keys::Tag(keys::Back));
        if (ui::Button(keys::Tidy(bk), ImVec2(half, 0))) GoBack();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) ImGui::SetTooltip(T("Undo the last teleport. Remembers the last 20."));
        ImGui::EndDisabled();
        ImGui::SameLine(0, gap);
        if (ui::Button("Forward station", ImVec2(-1, 0))) ToStation();
        ui::Slider("Forward distance", &forward, 5, 300, "%.0f m", true);

        ui::Sub("Coordinates");
        float hereW = ui::ButtonWidth("Here"), goW = ui::ButtonWidth("Go");
        {
            ui::Font f(ui::mono, ui::kMono);
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - hereW - goW - gap * 2);
            ImGui::InputScalarN("##xyz", ImGuiDataType_Double, target, 3, nullptr, nullptr, "%.1f");
        }
        ImGui::SameLine(0, gap);
        if (ui::Button("Here") && tp::PlayerPos(p)) { target[0] = p.x; target[1] = p.y; target[2] = p.z; }
        ImGui::SameLine(0, gap);
        if (ui::Button("Go")) {
            const char* why; bool ok = tp::Player({ target[0], target[1], target[2] }, targetGround, &why);
            Note(ok, "teleported", why);
        }
        ui::Toggle("Land on the ground, whatever the height", &targetGround);

        ui::Sub("Saved spots");
        float saveW = ui::ButtonWidth("Save here");
        bool enter;
        {
            ui::Font f(ui::mono, ui::kMono);
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - saveW - gap);
            enter = ImGui::InputTextWithHint("##spot", T("name this spot"), spotName, sizeof spotName, ImGuiInputTextFlags_EnterReturnsTrue);
        }
        ImGui::SameLine(0, gap);
        if ((ui::Button("Save here") || enter) && tp::PlayerPos(p)) {
            int here = 0; for (auto& s : spots) here += tp::SpotHere(s);
            char auto_name[48]; snprintf(auto_name, sizeof auto_name, T("Spot %d"), here + 1);
            spots.push_back({ spotName[0] ? spotName : auto_name, p, tp::SiteKey() });
            spotName[0] = 0; Save();
        }
        int shown = 0;
        int remove = -1;
        float goS = ui::ButtonWidth("Go"), delS = ui::ButtonWidth("Remove");
        for (int i = 0; i < int(spots.size()); ++i) {
            if (!tp::SpotHere(spots[i])) continue;                      // each site has its own
            ++shown;
            ImGui::PushID(i);
            char line[192]; snprintf(line, sizeof line, "%s  (%.0f, %.0f)", spots[i].name.c_str(), spots[i].p.x, spots[i].p.z);
            ui::Row(line, goS + gap + delS);
            if (ui::Button("Go")) {
                const char* why; bool ok = tp::GoToSpot(spots[i], &why);
                Note(ok, "teleported", why);
            }
            ImGui::SameLine(0, gap);
            if (ui::Button("Remove")) remove = i;
            ImGui::PopID();
        }
        if (!shown) ui::Hint("No saved spots on this site yet. They are kept between game launches and shown on the map.");
        if (remove >= 0) { spots.erase(spots.begin() + remove); Save(); }
        if (note[0]) ui::Note("%s", note);
    }
};

REGISTER_FEATURE(Teleport);
