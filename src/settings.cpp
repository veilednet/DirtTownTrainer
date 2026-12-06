#include "settings.h"
#include "paths.h"
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <string_view>

namespace {
    std::map<std::string, std::string, std::less<>> g_kv;   // less<>: look up by const char* without a copy
    bool g_loaded = false, g_dirty = false;

    const std::wstring& Path() { static const std::wstring p = paths::Data(L"settings.ini"); return p; }

    void Load() {
        if (g_loaded) return;
        g_loaded = true;
        if (FILE* f = paths::Read(Path())) {
            char line[256];
            while (fgets(line, sizeof line, f)) {
                std::string l(line);
                while (!l.empty() && (l.back() == '\n' || l.back() == '\r')) l.pop_back();
                size_t eq = l.find(" = ");
                if (eq != std::string::npos) g_kv[l.substr(0, eq)] = l.substr(eq + 3);
            }
            fclose(f);
        }
    }

    void Put(const char* key, const std::string& v) {
        Load();
        auto it = g_kv.find(std::string_view(key));
        if (it == g_kv.end()) { g_kv.emplace(key, v); g_dirty = true; }
        else if (it->second != v) { it->second = v; g_dirty = true; }
    }
}

namespace settings {
    float F(const char* key, float def) {
        Load();
        auto it = g_kv.find(std::string_view(key));
        return it == g_kv.end() ? def : float(atof(it->second.c_str()));
    }
    float F(const char* key, float def, float lo, float hi) {
        float v = F(key, def);
        return v == v && v >= lo && v <= hi ? v : def;
    }
    double D(const char* key, double def) {
        Load();
        auto it = g_kv.find(std::string_view(key));
        return it == g_kv.end() ? def : atof(it->second.c_str());
    }
    void SetD(const char* key, double v) { char b[40]; snprintf(b, sizeof b, "%.17g", v); Put(key, b); }
    bool B(const char* key, bool def) {
        Load();
        auto it = g_kv.find(std::string_view(key));
        return it == g_kv.end() ? def : it->second == "1";
    }
    void Set(const char* key, float v) { char b[32]; snprintf(b, sizeof b, "%g", v); Put(key, b); }
    void Set(const char* key, bool v) { Put(key, v ? "1" : "0"); }
    void Flush() {
        if (!g_dirty) return;
        if (FILE* f = paths::Write(Path())) {
            fprintf(f, "# Dirt Town trainer settings (written by the trainer)\n");
            for (auto& [k, v] : g_kv) fprintf(f, "%s = %s\n", k.c_str(), v.c_str());
            if (paths::Commit(f, Path())) g_dirty = false;
        }
    }
}
