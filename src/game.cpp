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

    // The game's routines used here (build.h has each build's address and first 16 bytes; game::Fn
    // checks them, so after a game update the call is switched off instead of crashing the game):
    //   B().can_spawn  const char*(session, int player, const string& cls): why not, or null
    //   B().spawn      int(session, const string& cls): out of the depot
    //   B().classes    session: vector<const string*>, the class of each machine

    // libstdc++ std::string and std::vector<std::string>, as the game's code expects them
    struct GStr { const char* p; size_t len; union { char buf[16]; size_t cap; }; };
    using CanSpawnFn = const char*(*)(void* session, int player, const GStr* cls);
    using SpawnFn = int(*)(void* session, const GStr* cls);

    // a string the game can read (short names only: they fit the in-place buffer)
    bool MakeStr(GStr& s, const char* text) {
        size_t len = strlen(text);
        if (len >= 16) return false;
        s = {}; s.len = len; memcpy(s.buf, text, len + 1); s.p = s.buf;
        return true;
    }

    bool SpawnReady() { return game::Fn(game::B().can_spawn) && game::Fn(game::B().spawn); }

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

    bool Vec(uintptr_t at, uintptr_t& b, uintptr_t& e) {                  // lists of 8-byte items
        b = *reinterpret_cast<uintptr_t*>(at); e = game::ListEnd(b, *reinterpret_cast<uintptr_t*>(at + 8), 8);
        return b <= e && (b != 0 || e == 0);
    }

    // everything a live session has; strong enough to pick it out of a 1 MB stack
    bool Sane(uintptr_t s) {
        __try {
            uintptr_t b, e;
            const game::Build& L = game::B();
            if (!Vec(s + L.machines, b, e) || !b || (e - b) % 8 || e - b > 8 * 1024) return false;
            size_t n = (e - b) / 8;
            size_t wb = *reinterpret_cast<size_t*>(s + L.walker_base);
            int lp = *reinterpret_cast<int*>(s + L.local_player);
            if (lp < 0 || lp > 15 || wb + lp >= n) return false;
            // (the crew pay vector is not checked here: its place is found later, see CrewPay)
            const uintptr_t list = game::At(s, L.recovery_list), account = game::At(s, L.balance);
            if (!list || !account || !Vec(list, b, e) || (e - b) % 8) return false;
            double bal = *reinterpret_cast<double*>(account);
            if (!std::isfinite(bal) || std::fabs(bal) > 1e12) return false;
            uintptr_t w = reinterpret_cast<uintptr_t*>(*reinterpret_cast<uintptr_t*>(s + L.machines))[wb + lp];
            if (!w) return false;
            const char* name = *reinterpret_cast<const char**>(w + game::off::m_name);
            size_t len = *reinterpret_cast<size_t*>(w + game::off::m_name + 8);
            return len >= 6 && len < 16 && !memcmp(name, "walker", 6);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

    // every 8 bytes: where the session sits moves from one game start to the next (by 0x20 here, but
    // that is not promised on every PC), so a coarser step can miss it for a whole game
    uintptr_t Scan(uintptr_t lo, uintptr_t hi) {
        const uintptr_t need = 0x16A00;                // past the session's figures the scan checks
        if (!hi || !lo || hi - lo <= need) return 0;
        for (uintptr_t s = (hi - need) & ~uintptr_t(7); s >= lo; s -= 8)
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
        // a game build the trainer does not know keeps its figures in other places: writing to the known
        // ones could break the site, so the trainer leaves the game alone until it is updated
        if (!Ready()) {
            snprintf(g_status, sizeof g_status, "this game build is not one the trainer knows: the trainer stays off");
            static bool told = false;
            if (!told) { told = true; Log("%s (%s)", g_status, BuildName()); }
            return;
        }
        // this runs in the game's Present, on the game's own thread: its stack is looked at first. The
        // earliest-made thread is the fallback (on some setups, Proton among them, thread times can't pick it)
        auto tib = reinterpret_cast<NT_TIB*>(NtCurrentTeb());
        uintptr_t hereLo = reinterpret_cast<uintptr_t>(tib->StackLimit), hereHi = reinterpret_cast<uintptr_t>(tib->StackBase);
        uintptr_t s = Scan(hereLo, hereHi);
        if (s) { g_mainTid = GetCurrentThreadId(); g_stackLo = hereLo; g_stackHi = hereHi; }
        else if (FindMainThread() && g_mainTid != GetCurrentThreadId()) s = Scan(g_stackLo, g_stackHi);
        if (!s) {
            snprintf(g_status, sizeof g_status, "no site loaded");
            static ULONGLONG lastNote = 0;             // for a player's log: what was looked at, once a minute
            if (now - lastNote >= 60000) {
                lastNote = now;
                Log("no site found: drawing thread %lu stack %p..%p, earliest thread %lu stack %p..%p",
                    GetCurrentThreadId(), reinterpret_cast<void*>(hereLo), reinterpret_cast<void*>(hereHi),
                    g_mainTid, reinterpret_cast<void*>(g_stackLo), reinterpret_cast<void*>(g_stackHi));
            }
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
    bool OnMainThread() { return g_mainTid && GetCurrentThreadId() == g_mainTid; }

    bool CopyIn(uintptr_t addr, void* dst, size_t n) {
        __try { memcpy(dst, reinterpret_cast<const void*>(addr), n); return true; }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    bool CopyOut(uintptr_t addr, const void* src, size_t n) {
        __try { memcpy(reinterpret_cast<void*>(addr), src, n); return true; }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    uintptr_t At(uintptr_t session, uintptr_t offset) {
        if (!(offset & kVia)) return session + offset;
        uintptr_t p = 0;
        if (!CopyIn(session + ViaPointer(offset), &p, sizeof p) || p < 0x10000 || p > 0x7FFFFFFF0000ull || p % 8) return 0;
        return p + ViaField(offset);
    }

    bool Ready() { return Known(); }

    bool ReadList(uintptr_t offset, size_t item, uintptr_t be[2]) {
        if (!Read(offset, *reinterpret_cast<uintptr_t(*)[2]>(be))) return false;
        be[1] = ListEnd(be[0], be[1], item);
        return be[1] >= be[0] && (be[1] - be[0]) % item == 0;
    }

    size_t MachineCount() {
        uintptr_t be[2];
        if (!ReadList(B().machines, 8, be)) return 0;
        return (be[1] - be[0]) / 8;
    }

    uintptr_t Machine(size_t i) {
        uintptr_t b, m = 0;
        if (i >= MachineCount() || !Read(B().machines, b)) return 0;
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
            vt[B().vt_position](v, reinterpret_cast<void*>(m));
            if (!std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2])) return false;
            p = { v[0], v[1], v[2] };
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

    size_t PlayerMachine() {
        size_t wb = 0; int lp = 0;
        Read(B().walker_base, wb); Read(B().local_player, lp);
        return wb + lp;
    }

    uintptr_t Walker() { return Session() ? Machine(PlayerMachine()) : 0; }

    // [seat] came and went in the avatar config between builds, and took the fields behind it 8 bytes along. Told by the
    // most chains a site holds: a whole number at its own place, and no number anyone would set 8 bytes off it.
    uintptr_t AvatarBack() {
        const uintptr_t w = Walker(), at = B().chain_cap; uintptr_t c = 0; int here = 0, before = 0;
        auto cap = [](int v) { return v >= 0 && v <= 100000000; };
        if (!w || !at || !ReadAt(w + B().w_config, c) || !ReadAt(c + at, here) || cap(here)) return 0;
        return ReadAt(c + at - 8, before) && cap(before) ? 8 : 0;
    }

    // read from the game's own avatar.toml reader in every build but the first public one, which is not at hand any more
    uintptr_t SwimSpeed() {
        const char* id = B().id;
        if (!strcmp(id, "32f1c090b71d")) return 0;
        return !strcmp(id, "9b728dc85f75") || !strcmp(id, "d688fe6ae923") || !strcmp(id, "6567e33bb70c") ? 0xB58 : 0xB68;
    }

    int Seat() {
        // B().controlled: the machine the local player controls (their walker on foot); the game's
        // own code reads it. The walker's seat field is the fallback.
        int s = -1;
        if (Read(B().controlled, s) && s >= 0 && static_cast<size_t>(s) < MachineCount() && Machine(s)) {
            if (static_cast<size_t>(s) == PlayerMachine()) return -1;
            return s;
        }
        uintptr_t w = Walker();
        if (!w || !ReadAt(w + B().w_seat, s) || s < 0 || static_cast<size_t>(s) >= MachineCount() || !Machine(s)) return -1;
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
        uintptr_t fn = Fn(B().ground_height);
        if (!Session() || !fn) return false;
        __try {
            y = reinterpret_cast<GroundFn>(fn)(reinterpret_cast<void*>(Session()), float(x), float(z));
            return std::isfinite(y);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

    bool MapRect(double& x0, double& z0, double& x1, double& z1) {
        int b[4]; float m;
        if (!Read(B().map_blocks, b) || !Read(B().block_m, m) || !(m > 0)) return false;
        x0 = b[0] * double(m); z0 = b[1] * double(m);
        x1 = (b[0] + b[2]) * double(m); z1 = (b[1] + b[3]) * double(m);
        return x1 > x0 && z1 > z0;
    }

    // The roster is a std::map<size_t, Head>: node +0x10 left, +0x18 right, +0x20 the machine number,
    // +0x28 the site's row. The row holds x, z and the heading in degrees (build.h row_x, row_yaw)
    // (what the game's own "built again as the site placed it" reads).
    bool SiteSpot(size_t machine, Vec3& p, float& yawRad) {
        uintptr_t node = 0, row = 0;
        if (!Read(B().roster, node)) return false;
        for (int depth = 0; node && depth < 64; ++depth) {
            size_t key;
            if (!ReadAt(node + 0x20, key)) return false;
            if (key == machine) break;
            if (!ReadAt(node + (machine < key ? 0x10 : 0x18), node)) return false;
        }
        float xz[2], deg;
        if (!node || !ReadAt(node + 0x28, row) || !row || !ReadAt(row + B().row_x(), xz) || !ReadAt(row + B().row_yaw(), deg)) return false;
        double x0, z0, x1, z1;
        if (!std::isfinite(xz[0]) || !std::isfinite(xz[1]) || !std::isfinite(deg) || std::fabs(deg) > 720.0f) return false;
        if (!MapRect(x0, z0, x1, z1) || xz[0] < x0 || xz[0] > x1 || xz[1] < z0 || xz[1] > z1) return false;
        p.x = xz[0]; p.z = xz[1]; yawRad = deg * 0.01745329252f;
        return true;
    }

    namespace {
        // the records, checked: a whole number of them, at most 8, each naming two live machines
        int TruckRecords(uintptr_t recs[], int max) {
            uintptr_t be[2];
            if (!ReadList(B().loadout_trucks, 0xF0, be) || (be[1] - be[0]) / 0xF0 > 8) return 0;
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
        uintptr_t fn = Fn(B().truck_leaves);                      // void(session, truck record*)
        if (!Session() || !fn || !OnMainThread()) return false;
        uintptr_t recs[8]; int n = TruckRecords(recs, 8);
        for (int i = 0; i < n; ++i) {
            int t = -1; unsigned char state = 0;
            if (!ReadAt(recs[i] + 0x40, t) || size_t(t) != truck || !ReadAt(recs[i], state) || state == 0) continue;   // 0: already away
            __try {
                reinterpret_cast<void(*)(void*, void*)>(fn)(reinterpret_cast<void*>(Session()), reinterpret_cast<void*>(recs[i]));
                return true;
            } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
        }
        return false;
    }

    // multiplayer: the session flag, and this game's player number (0 is the host). Changes to the site's money,
    // shop, prices, belts and sell trucks made on a guest's game would be its alone: those pages are off for guests.
    bool Online() { unsigned char net = 0; return Read(B().networked, net) && net; }
    bool Guest() { int me = 0; return Online() && Read(B().local_player, me) && me != 0; }
    int Owner(size_t machine) {
        uintptr_t be[2]; int who = -1;
        if (!ReadList(B().owners, 4, be) || machine >= (be[1] - be[0]) / 4) return -1;
        return ReadAt(be[0] + machine * 4, who) ? who : -1;
    }

    bool Camera(Vec3& pos, float& yaw, float& pitch, float* fovDeg) {
        if (!Session()) return false;
        // session = align32(rsp + loop_session) and rsp is 16-aligned: rsp is session - back for one of these
        const uintptr_t L = B().loop_session;
        const uintptr_t backs[] = { (L & ~uintptr_t(31)), ((16 + L) & ~uintptr_t(31)) - 16 };
        for (uintptr_t back : backs) {
            uintptr_t view;
            if (!ReadAt(Session() - back + B().loop_view, view) || view % 8 || !InStack(view)) continue;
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
        uintptr_t fn = Fn(B().place_at);
        if (!Session() || !fn || !OnMainThread() || !Machine(machine)) return false;
        __try {
            alignas(32) double pos[4] = { p.x, p.y, p.z, p.z };
            reinterpret_cast<PlaceFn>(fn)(reinterpret_cast<void*>(Session()), machine, pos, yaw, nullptr);
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

    bool MachineClass(size_t i, char* out, size_t n) {
        uintptr_t be[2], sp, p; size_t len;
        if (!ReadList(B().classes, 8, be) || i >= (be[1] - be[0]) / 8) return false;
        if (!ReadAt(be[0] + i * 8, sp) || !sp || !ReadAt(sp, p)) return false;
        if (B().row_text()) {                          // letter by letter: the text's end can be the end of its page
            for (len = 0; len < n; ++len) {
                if (!ReadAt(p + len, out[len])) return false;
                if (!out[len]) return len > 0;
            }
            out[0] = 0;
            return false;
        }
        if (!ReadAt(sp + 8, len) || len >= n) return false;
        if (!CopyIn(p, out, len)) return false;
        out[len] = 0;
        return true;
    }

    const char* CanBringOut(const char* cls) {
        if (!Session()) return "not in a site";
        if (!SpawnReady()) return "this game build is not the one the trainer knows";
        if (!OnMainThread()) return "not on the game thread";
        GStr s; if (!MakeStr(s, cls)) return "name too long";
        int player = 0; Read(B().local_player, player);
        __try { return reinterpret_cast<CanSpawnFn>(Fn(B().can_spawn))(reinterpret_cast<void*>(Session()), player, &s); }
        __except (EXCEPTION_EXECUTE_HANDLER) { return "the game raised an error"; }
    }

    int BringOut(const char* cls) {
        if (CanBringOut(cls)) return -1;
        GStr s; if (!MakeStr(s, cls)) return -1;
        __try { return reinterpret_cast<SpawnFn>(Fn(B().spawn))(reinterpret_cast<void*>(Session()), &s); }
        __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
    }
}

// Fields whose place the port tools could not pin down for every build: each is looked for at its table offset and
// 0x20 either side (the steps the session moved by between 0.2.0 builds), checked by what it must hold, once per site.
// A field that is in none of them reads as 0, and the page that uses it says it is not available.
namespace {
    struct Found { uintptr_t session = 0, crew = 0, path = 0, blast = 0; };
    Found g_found;

    bool CrewOk(uintptr_t at) {
        uintptr_t be[2];
        if (!game::ReadList(at, 4, be) || !be[0] || be[1] == be[0] || be[1] - be[0] > 64) return false;
        for (uintptr_t p = be[0]; p < be[1]; p += 4) {
            float f; if (!game::ReadAt(p, f) || !std::isfinite(f) || f < 0 || f > 1e6f) return false;
        }
        return true;
    }
    bool PathOk(uintptr_t at) {
        uintptr_t p = 0; size_t len = 0; char tail[5];
        return game::Read(at, p) && game::Read(at + 8, len) && len >= 6 && len < 512 && game::CopyIn(p + len - 5, tail, 5) &&
               !memcmp(tail, ".toml", 5);
    }
    bool BlastOk(uintptr_t at) {
        float r, t; return game::Read(at, r) && game::Read(at + 4, t) && r > 0.2f && r < 100 && t > 0.5f && t < 500;
    }
    uintptr_t Pick(uintptr_t base, bool (*ok)(uintptr_t)) {
        // nearest first: the table value, then 8-byte steps up to 0x40 either way (fields shift unevenly between builds)
        const uintptr_t tries[] = { base, base + 8, base - 8, base + 0x10, base - 0x10, base + 0x18, base - 0x18, base + 0x20, base - 0x20,
                                    base + 0x28, base - 0x28, base + 0x30, base - 0x30, base + 0x38, base - 0x38, base + 0x40, base - 0x40 };
        for (uintptr_t t : tries) if (ok(t)) return t;
        return 0;
    }
    void Refresh() {
        const uintptr_t s = game::Session();
        if (!s) { g_found = Found{}; return; }
        if (g_found.session == s && g_found.crew && g_found.path && g_found.blast) return;
        if (g_found.session != s) g_found = Found{};
        g_found.session = s;
        const game::Build& b = game::B();
        if (!g_found.crew && (g_found.crew = Pick(b.crew_pay, CrewOk)) && g_found.crew != b.crew_pay)
            Log("crew pay found at +0x%llX (table: +0x%llX)", (unsigned long long)g_found.crew, (unsigned long long)b.crew_pay);
        if (!g_found.path && (g_found.path = Pick(b.site_path, PathOk)) && g_found.path != b.site_path)
            Log("site path found at +0x%llX (table: +0x%llX)", (unsigned long long)g_found.path, (unsigned long long)b.site_path);
        if (!g_found.blast && (g_found.blast = Pick(b.blast, BlastOk)) && g_found.blast != b.blast)
            Log("blast found at +0x%llX (table: +0x%llX)", (unsigned long long)g_found.blast, (unsigned long long)b.blast);
    }
}

namespace game {
    uintptr_t CrewPay() { Refresh(); return g_found.crew; }
    // the respawn fee sits 0x18 after the crew pay vector in every build
    uintptr_t RespawnFee() { Refresh(); return g_found.crew ? g_found.crew + (B().respawn_fee - B().crew_pay) : 0; }
    uintptr_t SitePath() { Refresh(); return g_found.path; }
    uintptr_t Blast() { Refresh(); return g_found.blast; }
}
