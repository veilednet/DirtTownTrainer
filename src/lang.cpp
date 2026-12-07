#include "lang.h"
#include "lang_data.h"
#include "log.h"
#include "pack.h"
#include "ui.h"
#include "imgui.h"
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>

namespace {
    const lang_data::Table* g_table = nullptr;          // null: English
    std::unordered_map<std::string_view, int> g_index;  // English text -> its row
    std::unordered_map<std::string, std::string> g_ids; // "label##id" -> "translated##id"

    // ---------------------------------------------------------------- which language the game shows
    // Steam's names for its languages, as the game maps them (its table next to "language %.*s: %s")
    const struct { const char* steam; const char* code; } kSteam[] = {
        { "bulgarian", "bg" }, { "schinese", "zh-cn" }, { "tchinese", "zh-tw" }, { "czech", "cs" }, { "danish", "da" },
        { "dutch", "nl" }, { "english", "en" }, { "finnish", "fi" }, { "french", "fr" }, { "german", "de" }, { "greek", "el" },
        { "hungarian", "hu" }, { "indonesian", "id" }, { "italian", "it" }, { "japanese", "ja" }, { "koreana", "ko" },
        { "korean", "ko" }, { "malay", "ms" }, { "norwegian", "no" }, { "polish", "pl" }, { "portuguese", "pt" },
        { "brazilian", "pt-br" }, { "romanian", "ro" }, { "russian", "ru" }, { "spanish", "es" }, { "latam", "es-419" },
        { "swedish", "sv" }, { "thai", "th" }, { "turkish", "tr" }, { "ukrainian", "uk" }, { "vietnamese", "vi" },
    };

    std::string Lower(std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }

    const lang_data::Table* Find(const std::string& code) {
        if (code.empty() || code == "en") return nullptr;
        for (int i = 0; i < lang_data::kTableCount; ++i) if (code == lang_data::kTables[i].code) return &lang_data::kTables[i];
        return nullptr;
    }
    bool Known(const std::string& code) { return code == "en" || Find(code); }

    // the game's settings file: %APPDATA%\Dirt Town\<Steam id>\settings.machine.toml, the newest if several
    std::wstring SettingsFile(FILETIME* when) {
        wchar_t app[MAX_PATH];
        if (!GetEnvironmentVariableW(L"APPDATA", app, MAX_PATH)) return L"";
        std::wstring root = std::wstring(app) + L"\\Dirt Town\\", best;
        FILETIME bestT{};
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileW((root + L"*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) return L"";
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
            std::wstring p = root + fd.cFileName + L"\\settings.machine.toml";
            WIN32_FILE_ATTRIBUTE_DATA a;
            if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &a)) continue;
            if (best.empty() || CompareFileTime(&a.ftLastWriteTime, &bestT) > 0) { best = p; bestT = a.ftLastWriteTime; }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
        if (when) *when = bestT;
        return best;
    }

    // language = "fr" in the settings; "" when it is not set
    std::string FromSettings(const std::wstring& file) {
        FILE* f = file.empty() ? nullptr : _wfopen(file.c_str(), L"rb");
        if (!f) return "";
        char line[256]; std::string v;
        while (fgets(line, sizeof line, f)) {
            if (line[0] == '[') break;                                   // the top-level keys come first
            const char* p = line;
            if (strncmp(p, "language", 8)) continue;
            p += 8; while (*p == ' ' || *p == '\t') ++p;
            if (*p != '=') continue;
            ++p; while (*p == ' ' || *p == '\t') ++p;
            char q = *p;
            if (q != '"' && q != '\'') continue;
            const char* e = strchr(p + 1, q);
            if (e) v.assign(p + 1, e);
            break;
        }
        fclose(f);
        return Lower(v);
    }

    // the language Steam runs the game in (the game's own fallback when its settings name none)
    const char* SteamLanguage() {
        HMODULE s = GetModuleHandleW(L"steam_api64.dll");
        if (!s) return nullptr;
        using Apps = void* (*)();
        using Lang = const char* (*)(void*);
        auto apps = reinterpret_cast<Apps>(GetProcAddress(s, "SteamAPI_SteamApps_v008"));
        auto lang = reinterpret_cast<Lang>(GetProcAddress(s, "SteamAPI_ISteamApps_GetCurrentGameLanguage"));
        if (!apps || !lang) return nullptr;
        __try { void* a = apps(); return a ? lang(a) : nullptr; } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
    }
    std::string FromSteam() {
        const char* name = SteamLanguage();
        if (!name) return "";
        for (auto& m : kSteam) if (!strcmp(name, m.steam)) return m.code;
        return "";
    }

    // Windows' display languages in order ("fr-FR", "pt-BR"): the first one the game has
    std::string FromWindows() {
        ULONG n = 0, len = 0;
        if (!GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &n, nullptr, &len) || !len) return "";
        std::wstring buf(len, 0);
        if (!GetUserPreferredUILanguages(MUI_LANGUAGE_NAME, &n, buf.data(), &len)) return "";
        for (const wchar_t* p = buf.c_str(); *p; p += wcslen(p) + 1) {
            char a[32]; WideCharToMultiByte(CP_UTF8, 0, p, -1, a, sizeof a, nullptr, nullptr);
            std::string full = Lower(a), primary = full.substr(0, full.find('-'));
            if (Known(full)) return full;
            if (primary == "zh") return full.find("tw") != std::string::npos || full.find("hk") != std::string::npos || full.find("hant") != std::string::npos ? "zh-tw" : "zh-cn";
            if (primary == "es" && full != "es-es" && full != "es") return Find("es-419") ? "es-419" : "es";
            if (primary == "pt") return full == "pt-br" ? "pt-br" : "pt";
            if (Known(primary)) return primary;
        }
        return "";
    }

    std::string Detect(const std::wstring& file) {
#ifdef DT_PREVIEW
        char forced[16];                                             // tools/preview.exe: DT_LANG=fr draws the pages in French
        if (GetEnvironmentVariableA("DT_LANG", forced, sizeof forced)) return Lower(forced);
#endif
        std::string c = FromSettings(file);
        if (!c.empty() && c != "auto" && c != "none") return Known(c) ? c : "en";
        c = FromSteam();
        if (!c.empty()) return Known(c) ? c : "en";
        c = FromWindows();
        return c.empty() ? "en" : c;
    }

    void Use(const lang_data::Table* t) {
        if (t == g_table && !g_index.empty()) return;
        g_table = t;
        g_ids.clear();
        if (g_index.empty()) for (int i = 0; i < lang_data::kEnCount; ++i) g_index.emplace(lang_data::kEn[i], i);
    }

    // ---------------------------------------------------------------- fonts for Japanese, Korean, Chinese
    struct FontLoad { std::string name, data; std::atomic<int> state{ 0 }; };   // 0 idle, 1 reading, 2 ready, 3 failed
    FontLoad g_font;
    std::string g_merged;                               // the font already merged into the menu's faces

    void MergeFont() {
        if (g_font.state.load() != 2) return;
        g_font.state = 0;
        ImFont* faces[] = { ui::label, ui::fine, ui::bold, ui::caps, ui::black, ui::mono, ui::monoBold };
        static std::string keep[4]; static int kept = 0;                // the atlas reads the bytes in place
        std::string& data = keep[kept++ & 3];
        data = std::move(g_font.data);
        ImGuiIO& io = ImGui::GetIO();
        int n = 0;
        for (ImFont* f : faces) {
            if (!f) continue;
            ImFontConfig cfg; cfg.MergeMode = true; cfg.DstFont = f; cfg.FontDataOwnedByAtlas = false;
            cfg.OversampleH = 1; cfg.SizePixels = f->LegacySize;
            if (io.Fonts->AddFontFromMemoryTTF(data.data(), int(data.size()), f->LegacySize, &cfg)) ++n;
        }
        g_merged = g_font.name;
        Log("lang: %s merged into %d faces (%zu KB)", g_merged.c_str(), n, data.size() / 1024);
    }

    void WantFont(const char* name) {
        if (!name || g_merged == name || g_font.state.load() != 0) return;
        if (g_font.name == name && g_font.state.load() == 3) return;
        g_font.name = name; g_font.state = 1;
        std::thread([] {
            std::string d;
            bool ok = pack::Read(g_font.name.c_str(), d);
            if (ok) g_font.data = std::move(d);
            else Log("lang: %s could not be read from data.pack", g_font.name.c_str());
            g_font.state = ok ? 2 : 3;
        }).detach();
    }
}

namespace lang {
    const char* Code() { return g_table ? g_table->code : "en"; }
    bool FontLoading() { int st = g_font.state.load(); return st == 1 || st == 2; }
    const char* Name() { return g_table ? g_table->name : "English"; }

    const char* T(const char* en) {
        if (!g_table || !en || !en[0]) return en;
        const char* id = strstr(en, "##");
        if (!id) {
            auto it = g_index.find(std::string_view(en));
            if (it == g_index.end()) return en;
            const char* to = g_table->to[it->second];
            return to ? to : en;
        }
        auto c = g_ids.find(en);
        if (c != g_ids.end()) return c->second.c_str();
        std::string_view vis(en, size_t(id - en));
        std::string out;
        auto it = vis.empty() ? g_index.end() : g_index.find(vis);
        const char* to = it == g_index.end() ? nullptr : g_table->to[it->second];
        out = to ? std::string(to) + id : std::string(en);
        return g_ids.emplace(en, std::move(out)).first->second.c_str();
    }

    void Tick() {
        static ULONGLONG next = 0;
        static FILETIME seen{};
        static std::wstring file;
        static bool first = true;
        ULONGLONG now = GetTickCount64();
        if (first || now >= next) {
            next = now + 1000;
            FILETIME t{};
            std::wstring f = SettingsFile(&t);
            if (first || f != file || CompareFileTime(&t, &seen) != 0) {
                file = f; seen = t;
                std::string code = Detect(f);
                const lang_data::Table* tb = Find(code);
                if (first || tb != g_table) Log("lang: %s (%s)", tb ? tb->code : "en", tb ? tb->name : "English");
                Use(tb);
                first = false;
            }
        }
        if (g_table) WantFont(g_table->font);
        MergeFont();
    }
}
