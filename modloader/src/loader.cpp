// Dirt Town Mod Loader
//
// A proxy version.dll: Windows loads it from the game folder in place of the system one, it forwards
// every version.dll function to the real one, and it lets mods replace any of the
// game's data files (the ones packed in data.pack) with loose files:
//
//     <game>/mods/<mod name>/override/<path inside data>     e.g. mods/cedar_creek/override/props.toml
//
// and it loads every mod's own code: <game>/mods/<mod name>/*.dll           e.g. mods/trainer/dt_trainer.dll
//
// How: every data file the game reads goes through one function (dirttown.exe 0.1.0: +0x12d0480),
// bool ReadFile(const std::string& path, Out* out). For a path under the data folder it reads the pack;
// for any other path it reads the disk. The hook swaps in the override's absolute path when a mod has
// one, so the game's own reader loads it and nothing about the game's memory layout is assumed beyond
// the libstdc++ string the path arrives in. The function is found by its bytes, not a fixed address.
//
// mods/modloader.log lists the mods found, every override served and (once each) every data file
// the game asked for.
#include <windows.h>
#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace fs = std::filesystem;

// ------------------------------------------------------------------ the real version.dll
// Every export of the system version.dll is forwarded: other modules in the process (Steam's client
// among them) import it by name and get this one.
static HMODULE g_real;
#define VFN(name) static FARPROC p_##name;
#define VERSION_FUNCS(X) X(GetFileVersionInfoA) X(GetFileVersionInfoByHandle) X(GetFileVersionInfoExA)     X(GetFileVersionInfoExW) X(GetFileVersionInfoSizeA) X(GetFileVersionInfoSizeExA) X(GetFileVersionInfoSizeExW)     X(GetFileVersionInfoSizeW) X(GetFileVersionInfoW) X(VerFindFileA) X(VerFindFileW) X(VerInstallFileA)     X(VerInstallFileW) X(VerLanguageNameA) X(VerLanguageNameW) X(VerQueryValueA) X(VerQueryValueW)
VERSION_FUNCS(VFN)

static void LoadReal() {
    wchar_t sys[MAX_PATH];
    GetSystemDirectoryW(sys, MAX_PATH);
    std::wstring p = std::wstring(sys) + L"\\version.dll";
    g_real = LoadLibraryW(p.c_str());
    if (!g_real) return;
#define VGET(name) p_##name = GetProcAddress(g_real, #name);
    VERSION_FUNCS(VGET)
}

#define FWD(ret, name, params, args) extern "C" ret WINAPI proxy_##name params {     return p_##name ? ((ret(WINAPI*)params)p_##name) args : (ret)0; }
typedef const char* CSTR; typedef const wchar_t* CWSTR;
FWD(BOOL, GetFileVersionInfoA, (CSTR a, DWORD b, DWORD c, LPVOID d), (a, b, c, d))
FWD(BOOL, GetFileVersionInfoW, (CWSTR a, DWORD b, DWORD c, LPVOID d), (a, b, c, d))
FWD(BOOL, GetFileVersionInfoByHandle, (DWORD a, HANDLE b, LPVOID c, DWORD d), (a, b, c, d))
FWD(BOOL, GetFileVersionInfoExA, (DWORD a, CSTR b, DWORD c, DWORD d, LPVOID e), (a, b, c, d, e))
FWD(BOOL, GetFileVersionInfoExW, (DWORD a, CWSTR b, DWORD c, DWORD d, LPVOID e), (a, b, c, d, e))
FWD(DWORD, GetFileVersionInfoSizeA, (CSTR a, LPDWORD b), (a, b))
FWD(DWORD, GetFileVersionInfoSizeW, (CWSTR a, LPDWORD b), (a, b))
FWD(DWORD, GetFileVersionInfoSizeExA, (DWORD a, CSTR b, LPDWORD c), (a, b, c))
FWD(DWORD, GetFileVersionInfoSizeExW, (DWORD a, CWSTR b, LPDWORD c), (a, b, c))
FWD(DWORD, VerFindFileA, (DWORD a, LPSTR b, LPSTR c, LPSTR d, LPSTR e, PUINT f, LPSTR g, PUINT h), (a, b, c, d, e, f, g, h))
FWD(DWORD, VerFindFileW, (DWORD a, LPWSTR b, LPWSTR c, LPWSTR d, LPWSTR e, PUINT f, LPWSTR g, PUINT h), (a, b, c, d, e, f, g, h))
FWD(DWORD, VerInstallFileA, (DWORD a, LPSTR b, LPSTR c, LPSTR d, LPSTR e, LPSTR f, LPSTR g, PUINT h), (a, b, c, d, e, f, g, h))
FWD(DWORD, VerInstallFileW, (DWORD a, LPWSTR b, LPWSTR c, LPWSTR d, LPWSTR e, LPWSTR f, LPWSTR g, PUINT h), (a, b, c, d, e, f, g, h))
FWD(DWORD, VerLanguageNameA, (DWORD a, LPSTR b, DWORD c), (a, b, c))
FWD(DWORD, VerLanguageNameW, (DWORD a, LPWSTR b, DWORD c), (a, b, c))
FWD(BOOL, VerQueryValueA, (LPCVOID a, CSTR b, LPVOID* c, PUINT d), (a, b, c, d))
FWD(BOOL, VerQueryValueW, (LPCVOID a, CWSTR b, LPVOID* c, PUINT d), (a, b, c, d))

// ------------------------------------------------------------------ log
static std::mutex g_mx;
static FILE* g_log;
static void Log(const char* fmt, ...) {
    if (!g_log) return;
    va_list a; va_start(a, fmt);
    vfprintf(g_log, fmt, a); fputc('\n', g_log); fflush(g_log);
    va_end(a);
}

// ------------------------------------------------------------------ overrides
static fs::path g_game;                                   // folder of dirttown.exe
static std::map<std::string, std::string> g_over;         // "props.toml" -> absolute path (utf-8)
static std::set<std::string> g_seen;

static std::string U8(const fs::path& p) { auto u = p.generic_u8string(); return std::string(u.begin(), u.end()); }
static std::string Lower(std::string s) { for (auto& c : s) { c = (char)tolower((unsigned char)c); if (c == '\\') c = '/'; } return s; }

static void ScanMods() {
    fs::path mods = g_game / "mods";
    std::error_code ec;
    std::vector<fs::path> dirs;
    for (auto& e : fs::directory_iterator(mods, ec)) if (e.is_directory()) dirs.push_back(e.path());
    std::sort(dirs.begin(), dirs.end());                  // later names win a tie
    for (auto& d : dirs) {
        fs::path ov = d / "override";
        if (!fs::is_directory(ov, ec)) continue;
        int n = 0;
        for (auto& f : fs::recursive_directory_iterator(ov, ec)) {
            if (!f.is_regular_file()) continue;
            std::string rel = Lower(U8(fs::relative(f.path(), ov)));
            g_over[rel] = U8(f.path());
            n++;
        }
        Log("mod %s: %d override file(s)", U8(d.filename()).c_str(), n);
    }
    for (auto& [k, v] : g_over) Log("  %s <- %s", k.c_str(), v.c_str());
}

// Sites a mod ships (mods/<mod>/sites/<site>/<site>.toml) are copied into every player profile's sites
// folder (%APPDATA%/Dirt Town/<steam id>/sites/<site>/) when missing there or older than the mod's copy,
// so a site from Nexus shows in the game's site list with no manual copying. A copy the player saved from
// the editor since is newer, so it is kept; a replaced copy is kept as <file>.bak.
static void InstallSites() {
    wchar_t* ad = nullptr; size_t n = 0;
    if (_wdupenv_s(&ad, &n, L"APPDATA") || !ad) return;
    fs::path root = fs::path(ad) / L"Dirt Town";
    free(ad);
    std::error_code ec;
    std::vector<fs::path> profiles;
    for (auto& e : fs::directory_iterator(root, ec))
        if (e.is_directory() && fs::is_directory(e.path() / "sites", ec)) profiles.push_back(e.path() / "sites");
    if (profiles.empty()) { Log("sites: no player profile under %s yet (start the game once)", U8(root).c_str()); return; }
    for (auto& d : fs::directory_iterator(g_game / "mods", ec)) {
        fs::path src = d.path() / "sites";
        if (!d.is_directory() || !fs::is_directory(src, ec)) continue;
        for (auto& site : fs::directory_iterator(src, ec)) {
            if (!site.is_directory()) continue;
            for (auto& f : fs::directory_iterator(site.path(), ec)) {
                if (!f.is_regular_file()) continue;
                for (auto& prof : profiles) {
                    fs::path dst = prof / site.path().filename() / f.path().filename();
                    std::error_code e2;
                    bool have = fs::exists(dst, e2);
                    if (have && fs::last_write_time(dst, e2) >= fs::last_write_time(f.path(), e2)) continue;
                    fs::create_directories(dst.parent_path(), e2);
                    if (have) fs::copy_file(dst, fs::path(dst) += ".bak", fs::copy_options::overwrite_existing, e2);
                    fs::copy_file(f.path(), dst, fs::copy_options::overwrite_existing, e2);
                    Log("sites: %s %s -> %s%s", have ? "updated" : "installed", U8(f.path().filename()).c_str(),
                        U8(dst).c_str(), e2 ? " (FAILED)" : "");
                }
            }
        }
    }
}

// ------------------------------------------------------------------ code mods
// A mod may ship code: every mods/<mod>/*.dll (the mod folder itself, not its subfolders) is loaded into
// the game at start. They load on a thread of their own, after the game's own DLLs are in.
static DWORD WINAPI LoadPlugins(LPVOID) {
    std::error_code ec;
    std::vector<fs::path> dlls;
    for (auto& d : fs::directory_iterator(g_game / "mods", ec)) {
        if (!d.is_directory()) continue;
        for (auto& f : fs::directory_iterator(d.path(), ec))
            if (f.is_regular_file() && Lower(U8(f.path().extension())) == ".dll") dlls.push_back(f.path());
    }
    std::sort(dlls.begin(), dlls.end());
    for (auto& p : dlls) {
        HMODULE m = LoadLibraryW(p.c_str());
        DWORD err = m ? 0 : GetLastError();
        std::lock_guard<std::mutex> lk(g_mx);
        if (m) Log("code mod loaded: %s", U8(p).c_str());
        else Log("code mod FAILED to load (error %lu): %s", err, U8(p).c_str());
    }
    return 0;
}

// the part of a game data path after its data folder ("…/Dirt Town/data/props.toml" -> "props.toml")
static bool RelData(const std::string& p, std::string& rel) {
    std::string l = Lower(p);
    size_t i = l.rfind("/data/");
    if (i == std::string::npos) return false;
    rel = l.substr(i + 6);
    return !rel.empty();
}

// ------------------------------------------------------------------ the hook
struct GStr { const char* p; size_t n; union { char buf[16]; size_t cap; }; };   // libstdc++ std::string
using ReadFn = uintptr_t(__fastcall*)(const GStr*, void*);
static ReadFn g_orig;

static uintptr_t __fastcall HkRead(const GStr* path, void* out) {
    std::string p;
    if (path && path->p && path->n < 4096) p.assign(path->p, path->n);
    std::string rel;
    if (!p.empty() && RelData(p, rel)) {
        std::lock_guard<std::mutex> lk(g_mx);
        if (g_seen.insert(rel).second) Log("read %s", rel.c_str());
        auto it = g_over.find(rel);
        if (it != g_over.end()) {
            static thread_local std::string alt;
            alt = it->second;
            GStr s{};
            s.p = alt.c_str(); s.n = alt.size(); s.cap = alt.size();
            uintptr_t r = g_orig(&s, out);
            Log("override %s -> %s (%s)", rel.c_str(), alt.c_str(), (r & 0xff) ? "ok" : "FAILED, the game's copy is used");
            if (r & 0xff) return r;
        }
    }
    return g_orig(path, out);
}

static const uint8_t kSig[] = {
    0x41,0x57,0x41,0x56,0x41,0x55,0x41,0x54,0x55,0x57,0x56,0x53,0x48,0x81,0xec,0x28,0x04,0x00,0x00,
    0x48,0x8d,0xbc,0x24,0x80,0x00,0x00,0x00,0x49,0x89,0xcc,0x48,0x8d,0x74,0x24,0x70,0x48,0x89,0xd3,
    0x48,0x89,0x7c,0x24,0x70,0xc6,0x84,0x24,0x80,0x00 };
static const size_t kStolen = 19;                          // the pushes and the sub rsp: position-free

static uint8_t* FindReader() {
    auto base = (uint8_t*)GetModuleHandleW(nullptr);
    auto dos = (IMAGE_DOS_HEADER*)base;
    auto nt = (IMAGE_NT_HEADERS*)(base + dos->e_lfanew);
    auto sec = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, sec++) {
        if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        uint8_t* s = base + sec->VirtualAddress;
        size_t n = sec->Misc.VirtualSize;
        for (size_t j = 0; j + sizeof kSig <= n; j++)
            if (s[j] == kSig[0] && !memcmp(s + j, kSig, sizeof kSig)) return s + j;
    }
    return nullptr;
}

static void WriteAbsJmp(uint8_t* at, const void* to) {
    at[0] = 0xFF; at[1] = 0x25; *(uint32_t*)(at + 2) = 0; *(const void**)(at + 6) = to;
}

static bool Install() {
    uint8_t* fn = FindReader();
    if (!fn) { Log("the game's file reader was not found: this build of the game is not supported, no overrides"); return false; }
    auto tramp = (uint8_t*)VirtualAlloc(nullptr, 64, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!tramp) return false;
    memcpy(tramp, fn, kStolen);
    WriteAbsJmp(tramp + kStolen, fn + kStolen);
    g_orig = (ReadFn)tramp;
    DWORD old;
    VirtualProtect(fn, kStolen, PAGE_EXECUTE_READWRITE, &old);
    WriteAbsJmp(fn, (void*)&HkRead);
    for (size_t i = 14; i < kStolen; i++) fn[i] = 0x90;
    VirtualProtect(fn, kStolen, old, &old);
    FlushInstructionCache(GetCurrentProcess(), fn, kStolen);
    Log("file reader hooked at dirttown.exe+0x%llx", (unsigned long long)(fn - (uint8_t*)GetModuleHandleW(nullptr)));
    return true;
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID) {
    if (why != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(h);
    LoadReal();
    wchar_t exe[MAX_PATH];
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    g_game = fs::path(exe).parent_path();
    std::error_code ec;
    fs::create_directories(g_game / "mods", ec);
    g_log = _wfopen((g_game / "mods" / "modloader.log").c_str(), L"w");
    Log("Dirt Town Mod Loader 1.2, game folder %s", U8(g_game).c_str());
    ScanMods();
    InstallSites();
    if (!g_over.empty()) Install();
    else Log("no overrides found, nothing hooked");
    if (HANDLE t = CreateThread(nullptr, 0, LoadPlugins, nullptr, 0, nullptr)) CloseHandle(t);
    return TRUE;
}
