#include "game.h"
#include "log.h"
#include <windows.h>
#include <tlhelp32.h>
#include <winternl.h>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
    uintptr_t g_session = 0;
    char g_status[160] = "not attached";
    ULONGLONG g_lastSearch = 0;
    DWORD g_mainTid = 0;
    uintptr_t g_stackLo = 0, g_stackHi = 0;            // main thread stack, committed part
    uintptr_t g_exe = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));

    namespace rva {
        constexpr uintptr_t place_at = 0xE81E90;
        constexpr uintptr_t ground = 0xC4FB90;
        constexpr uintptr_t classes = 0x14C78;         // session: vector<const string*>, class per machine
        constexpr uintptr_t can_spawn = 0xC877F0;      // const char*(session, int player, const string& cls)
        constexpr uintptr_t spawn = 0xFD65D0;          // int(session, const string& cls): out of the depot
    }

    // libstdc++ std::string and std::vector<std::string>, as the game's code expects them
    struct GStr { const char* p; size_t len; union { char buf[16]; size_t cap; }; };
    const unsigned char kCanSpawnProlog[] = { 0x48, 0x83, 0xEC, 0x48, 0x49, 0x89, 0xCB, 0x41, 0x89, 0xD1, 0x49, 0x83, 0x78, 0x08, 0x0F, 0x74 };
    const unsigned char kSpawnProlog[] = { 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x55, 0x57, 0x56, 0x53, 0x48, 0x81, 0xEC, 0x10, 0x01, 0x00 };
    using CanSpawnFn = const char*(*)(void* session, int player, const GStr* cls);
    using SpawnFn = int(*)(void* session, const GStr* cls);

    // does the game's code at this rva start with these 16 bytes? Guarded: after a game update the
    // address may not even be mapped, and that must switch the action off, not crash the game.
    bool Same(uintptr_t at, const unsigned char* bytes) {
        __try { return !memcmp(reinterpret_cast<const void*>(g_exe + at), bytes, 16); }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    // a string the game can read (short names only: they fit the in-place buffer)
    bool MakeStr(GStr& s, const char* text) {
        size_t len = strlen(text);
        if (len >= 16) return false;
        s = {}; s.len = len; memcpy(s.buf, text, len + 1); s.p = s.buf;
        return true;
    }

    bool SpawnReady() {
        static int ok = -1;
        if (ok < 0) ok = Same(rva::can_spawn, kCanSpawnProlog) && Same(rva::spawn, kSpawnProlog);
        return ok == 1;
    }

    const unsigned char kPlaceProlog[] = { 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x55, 0x57, 0x56, 0x53, 0x48, 0x81, 0xEC, 0x78 };
    const unsigned char kGroundProlog[] = { 0xC5, 0xE0, 0x57, 0xDB, 0x44, 0x8B, 0x81, 0x18, 0x2B, 0x00, 0x00, 0xC5, 0xFA, 0x10, 0xA1, 0xDC };

    using PlaceFn = void(*)(void* session, size_t machine, const double* pos, float yaw, void* opt);
    using GroundFn = float(*)(void* session, float x, float z);
    using PosFn = void*(*)(double* out, void* machine);

    using NtQIT = LONG(NTAPI*)(HANDLE, int, PVOID, ULONG, PULONG);
    struct TBI { LONG ExitStatus; PVOID Teb; CLIENT_ID Cid; ULONG_PTR Affinity; LONG Prio, BasePrio; };

    // the earliest-created thread is the game's main thread
    bool FindMainThread() {
        static auto q = reinterpret_cast<NtQIT>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationThread"));
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if (snap == INVALID_HANDLE_VALUE) return false;
        THREADENTRY32 te{ sizeof(te) };
        ULONGLONG best = ~0ull;
        const DWORD pid = GetCurrentProcessId();
        for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
            if (te.th32OwnerProcessID != pid) continue;
            HANDLE th = OpenThread(THREAD_QUERY_INFORMATION, FALSE, te.th32ThreadID);
            if (!th) continue;
            FILETIME c, e, k, u;
            TBI tbi{};
            if (GetThreadTimes(th, &c, &e, &k, &u) && q && q(th, 0, &tbi, sizeof(tbi), nullptr) == 0 && tbi.Teb) {
                ULONGLONG created = (ULONGLONG(c.dwHighDateTime) << 32) | c.dwLowDateTime;
                if (created < best) {
                    auto tib = reinterpret_cast<NT_TIB*>(tbi.Teb);
                    best = created; g_mainTid = te.th32ThreadID;
                    g_stackHi = reinterpret_cast<uintptr_t>(tib->StackBase);
                    g_stackLo = reinterpret_cast<uintptr_t>(tib->StackLimit);
                }
            }
            CloseHandle(th);
        }
        CloseHandle(snap);
        return g_mainTid != 0;
    }

    bool Vec(uintptr_t at, uintptr_t& b, uintptr_t& e) {
        b = *reinterpret_cast<uintptr_t*>(at); e = *reinterpret_cast<uintptr_t*>(at + 8);
        return b <= e && (b != 0 || e == 0);
    }

    // everything a live session has; strong enough to pick it out of a 1 MB stack
    bool Sane(uintptr_t s) {
        __try {
            uintptr_t b, e;
            if (!Vec(s + game::off::machines, b, e) || !b || (e - b) % 8 || e - b > 8 * 1024) return false;
            size_t n = (e - b) / 8;
            size_t wb = *reinterpret_cast<size_t*>(s + game::off::walker_base);
            int lp = *reinterpret_cast<int*>(s + game::off::local_player);
            if (lp < 0 || lp > 15 || wb + lp >= n) return false;
            if (!Vec(s + game::off::crew_pay, b, e) || !b || e == b || (e - b) % 4 || e - b > 64) return false;
            if (!Vec(s + game::off::recovery_list, b, e) || (e - b) % 8) return false;
            double bal = *reinterpret_cast<double*>(s + game::off::balance);
            if (!std::isfinite(bal) || std::fabs(bal) > 1e12) return false;
            uintptr_t w = reinterpret_cast<uintptr_t*>(*reinterpret_cast<uintptr_t*>(s + game::off::machines))[wb + lp];
            if (!w) return false;
            const char* name = *reinterpret_cast<const char**>(w + game::off::m_name);
            size_t len = *reinterpret_cast<size_t*>(w + game::off::m_name + 8);
            return len >= 6 && len < 16 && !memcmp(name, "walker", 6);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

    uintptr_t Scan() {
        if (!g_stackHi || !g_stackLo) return 0;
        const uintptr_t need = 0x16600;                // the session's size, roughly
        for (uintptr_t s = (g_stackHi - need) & ~uintptr_t(31); s >= g_stackLo; s -= 32)
            if (Sane(s)) return s;
        return 0;
    }

    bool InStack(uintptr_t p) { return p >= g_stackLo && p < g_stackHi; }
}

namespace game {
    void Update() {
        if (g_session && Sane(g_session)) return;
        ULONGLONG now = GetTickCount64();
        if (g_session) {                               // the site is gone: every feature sees "no site" for a while
            g_session = 0;                             // before the next one is looked for, so nothing of the old one
            g_lastSearch = now;                        // is carried into it
            snprintf(g_status, sizeof g_status, "no site loaded");
            return;
        }
        if (now - g_lastSearch < 1000) return;         // stack scan is not free; retry once a second
        g_lastSearch = now;
        if (!FindMainThread()) { snprintf(g_status, sizeof g_status, "main thread not found"); return; }
        uintptr_t s = Scan();
        if (!s) { snprintf(g_status, sizeof g_status, "no site loaded"); return; }
        // a game build other than the one the trainer was made for keeps its figures in other places: writing
        // to the old ones could break the site, so the trainer leaves the game alone until it is updated
        if (!Ready()) {
            snprintf(g_status, sizeof g_status, "this game build is not the one the trainer knows: the trainer stays off");
            static bool told = false;
            if (!told) { told = true; Log("%s", g_status); }
            return;
        }
        g_session = s;
        snprintf(g_status, sizeof g_status, "session at stack top - 0x%llX", static_cast<unsigned long long>(g_stackHi - s));
    }

    uintptr_t Session() { return g_session; }
#ifdef DT_PREVIEW
    void PreviewSession(uintptr_t s) { g_session = s; }   // tools\preview.cpp: a stand-in session
    bool PreviewMode() { return true; }
#else
    bool PreviewMode() { return false; }
#endif
    const char* Status() { return g_status; }
    uintptr_t Exe() { return g_exe; }
    bool Prolog(uintptr_t rva, const unsigned char* bytes16) { return Same(rva, bytes16); }
    bool OnMainThread() { return g_mainTid && GetCurrentThreadId() == g_mainTid; }

    bool CopyIn(uintptr_t addr, void* dst, size_t n) {
        __try { memcpy(dst, reinterpret_cast<const void*>(addr), n); return true; }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    bool CopyOut(uintptr_t addr, const void* src, size_t n) {
        __try { memcpy(reinterpret_cast<void*>(addr), src, n); return true; }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    bool Ready() {
        static int ok = -1;
        if (ok < 0) ok = Same(rva::place_at, kPlaceProlog) && Same(rva::ground, kGroundProlog);
        return ok == 1;
    }

    size_t MachineCount() {
        uintptr_t be[2];
        if (!Read(off::machines, be) || be[1] < be[0]) return 0;
        return (be[1] - be[0]) / 8;
    }

    uintptr_t Machine(size_t i) {
        uintptr_t b, m = 0;
        if (i >= MachineCount() || !Read(off::machines, b)) return 0;
        ReadAt(b + i * 8, m);
        return m;
    }

    bool MachineName(size_t i, char* out, size_t n) {
        uintptr_t m = Machine(i), p; size_t len;
        if (!m || !ReadAt(m + off::m_name, p) || !ReadAt(m + off::m_name + 8, len) || len >= n) return false;
        if (!CopyIn(p, out, len)) return false;
        out[len] = 0;
        return true;
    }

    bool MachinePos(size_t i, Vec3& p) {
        uintptr_t m = Machine(i);
        if (!m) return false;
        __try {
            auto vt = *reinterpret_cast<PosFn**>(m);
            alignas(32) double v[4];
            vt[off::vt_position](v, reinterpret_cast<void*>(m));
            if (!std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2])) return false;
            p = { v[0], v[1], v[2] };
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

    size_t PlayerMachine() {
        size_t wb = 0; int lp = 0;
        Read(off::walker_base, wb); Read(off::local_player, lp);
        return wb + lp;
    }

    uintptr_t Walker() { return Session() ? Machine(PlayerMachine()) : 0; }

    int Seat() {
        // session + 0x1506C: the machine the local player controls (their walker on foot); the game's
        // own code reads it. The walker's seat field is the fallback.
        int s = -1;
        if (Read(off::controlled, s) && s >= 0 && static_cast<size_t>(s) < MachineCount() && Machine(s)) {
            if (static_cast<size_t>(s) == PlayerMachine()) return -1;
            return s;
        }
        uintptr_t w = Walker();
        if (!w || !ReadAt(w + off::w_seat, s) || s < 0 || static_cast<size_t>(s) >= MachineCount() || !Machine(s)) return -1;
        return s;
    }

    bool GroundHeight(double x, double z, float& y) {
#ifdef DT_PREVIEW
        if (Session()) {                               // tools\preview.cpp: rolling made-up hills for the Map page
            double u = x / 640.0, v = z / 640.0;
            y = float(30 + 9 * std::sin(u * 6.1) + 6 * std::cos(v * 5.3 + 1) + 4 * std::sin((u + v) * 11) + 2 * std::cos(u * 23 - v * 17));
            return true;
        }
#endif
        if (!Session() || !Ready()) return false;
        __try {
            y = reinterpret_cast<GroundFn>(g_exe + rva::ground)(reinterpret_cast<void*>(Session()), float(x), float(z));
            return std::isfinite(y);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

    bool MapRect(double& x0, double& z0, double& x1, double& z1) {
        int b[4]; float m;
        if (!Read(off::map_blocks, b) || !Read(off::block_m, m) || !(m > 0)) return false;
        x0 = b[0] * double(m); z0 = b[1] * double(m);
        x1 = (b[0] + b[2]) * double(m); z1 = (b[1] + b[3]) * double(m);
        return x1 > x0 && z1 > z0;
    }

    // The roster is a std::map<size_t, Head>: node +0x10 left, +0x18 right, +0x20 the machine number,
    // +0x28 the site's row. The row holds x at +0x24, z at +0x28 and the heading in degrees at +0x30
    // (what the game's own "built again as the site placed it" reads).
    bool SiteSpot(size_t machine, Vec3& p, float& yawRad) {
        uintptr_t node = 0, row = 0;
        if (!Read(0x15698, node)) return false;
        for (int depth = 0; node && depth < 64; ++depth) {
            size_t key;
            if (!ReadAt(node + 0x20, key)) return false;
            if (key == machine) break;
            if (!ReadAt(node + (machine < key ? 0x10 : 0x18), node)) return false;
        }
        float xz[2], deg;
        if (!node || !ReadAt(node + 0x28, row) || !row || !ReadAt(row + 0x24, xz) || !ReadAt(row + 0x30, deg)) return false;
        double x0, z0, x1, z1;
        if (!std::isfinite(xz[0]) || !std::isfinite(xz[1]) || !std::isfinite(deg) || std::fabs(deg) > 720.0f) return false;
        if (!MapRect(x0, z0, x1, z1) || xz[0] < x0 || xz[0] > x1 || xz[1] < z0 || xz[1] > z1) return false;
        p.x = xz[0]; p.z = xz[1]; yawRad = deg * 0.01745329252f;
        return true;
    }

    namespace {
        constexpr uintptr_t kTruckLeaves = 0xF24FB0;   // void(session, truck record*)
        const unsigned char kLeavesProlog[] = { 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x55, 0x57, 0x56, 0x53, 0x48, 0x81, 0xEC, 0x38 };
        // the records, checked: a whole number of them, at most 8, each naming two live machines
        int TruckRecords(uintptr_t recs[], int max) {
            uintptr_t be[2];
            if (!Read(0x14ED0, be) || be[1] < be[0] || (be[1] - be[0]) % 0xF0 || (be[1] - be[0]) / 0xF0 > 8) return 0;
            int n = 0;
            for (uintptr_t r = be[0]; r < be[1] && n < max; r += 0xF0) {
                int pair[2];
                if (!ReadAt(r + 0x40, pair) || pair[0] < 0 || pair[1] < 0 || pair[0] == pair[1]) continue;
                if (size_t(pair[0]) >= MachineCount() || size_t(pair[1]) >= MachineCount() || !Machine(pair[0]) || !Machine(pair[1])) continue;
                recs[n++] = r;
            }
            return n;
        }
    }

    int LoadoutTrucks(int trucks[], int tippers[], int max) {
        uintptr_t recs[8]; int n = TruckRecords(recs, max < 8 ? max : 8);
        for (int i = 0; i < n; ++i) { int pair[2] = { -1, -1 }; ReadAt(recs[i] + 0x40, pair); trucks[i] = pair[0]; tippers[i] = pair[1]; }
        return n;
    }

    bool LoadoutSendOut(size_t truck) {
        static int ok = -1;
        if (ok < 0) ok = Same(kTruckLeaves, kLeavesProlog);
        if (!Session() || ok != 1 || !OnMainThread()) return false;
        uintptr_t recs[8]; int n = TruckRecords(recs, 8);
        for (int i = 0; i < n; ++i) {
            int t = -1; unsigned char state = 0;
            if (!ReadAt(recs[i] + 0x40, t) || size_t(t) != truck || !ReadAt(recs[i], state) || state == 0) continue;   // 0: already away
            __try {
                reinterpret_cast<void(*)(void*, void*)>(g_exe + kTruckLeaves)(reinterpret_cast<void*>(Session()), reinterpret_cast<void*>(recs[i]));
                return true;
            } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
        }
        return false;
    }

    int Owner(size_t machine) {
        uintptr_t be[2]; int who = -1;
        if (!Read(0x15138, be) || be[1] < be[0] || machine >= (be[1] - be[0]) / 4) return -1;
        return ReadAt(be[0] + machine * 4, who) ? who : -1;
    }

    bool Camera(Vec3& pos, float& yaw, float& pitch, float* fovDeg) {
        if (!Session()) return false;
        static const uintptr_t backs[] = { 0x1B0B0, 0x1B0C0 };                  // the loop's rsp, by alignment
        for (uintptr_t back : backs) {
            uintptr_t view;
            if (!ReadAt(Session() - back + 0x418, view) || view % 8 || !InStack(view)) continue;
            double p[3]; float a[3];
            if (!CopyIn(view, p, sizeof p) || !CopyIn(view + 0x20, a, sizeof a)) continue;
            if (!(a[2] > 1 && a[2] < 179) || !std::isfinite(a[0]) || !std::isfinite(a[1])) continue;
            pos = { p[0], p[1], p[2] }; yaw = a[0]; pitch = a[1];
            if (fovDeg) *fovDeg = a[2];
            return true;
        }
        return false;
    }

    bool Place(size_t machine, const Vec3& p, float yaw) {
        if (!Session() || !Ready() || !OnMainThread() || !Machine(machine)) return false;
        __try {
            alignas(32) double pos[4] = { p.x, p.y, p.z, p.z };
            reinterpret_cast<PlaceFn>(g_exe + rva::place_at)(reinterpret_cast<void*>(Session()), machine, pos, yaw, nullptr);
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

    bool MachineClass(size_t i, char* out, size_t n) {
        uintptr_t be[2], sp, p; size_t len;
        if (!Read(rva::classes, be) || be[1] < be[0] || i >= (be[1] - be[0]) / 8) return false;
        if (!ReadAt(be[0] + i * 8, sp) || !sp || !ReadAt(sp, p) || !ReadAt(sp + 8, len) || len >= n) return false;
        if (!CopyIn(p, out, len)) return false;
        out[len] = 0;
        return true;
    }

    const char* CanBringOut(const char* cls) {
        if (!Session()) return "not in a site";
        if (!SpawnReady()) return "this game build is not the one the trainer knows";
        if (!OnMainThread()) return "not on the game thread";
        GStr s; if (!MakeStr(s, cls)) return "name too long";
        int player = 0; Read(off::local_player, player);
        __try { return reinterpret_cast<CanSpawnFn>(g_exe + rva::can_spawn)(reinterpret_cast<void*>(Session()), player, &s); }
        __except (EXCEPTION_EXECUTE_HANDLER) { return "the game raised an error"; }
    }

    int BringOut(const char* cls) {
        if (CanBringOut(cls)) return -1;
        GStr s; if (!MakeStr(s, cls)) return -1;
        __try { return reinterpret_cast<SpawnFn>(g_exe + rva::spawn)(reinterpret_cast<void*>(Session()), &s); }
        __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    }
}
