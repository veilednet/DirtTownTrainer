// Access to Dirt Town's session object from inside the game process.
// Dirt Town 0.1.0 (32f1c090b71d). The session is a local of the play loop (dirttown.exe+0x790490):
// session = align32(rsp + 0x1B0CF), on the main thread's stack. Its depth there depends on how
// the site was entered, so it is found by a signature scan of that stack, not a fixed offset.
#pragma once
#include <cstdint>
#include <cstddef>

namespace game {
    namespace off {
        constexpr uintptr_t crew_pay = 0x2BA0;         // std::vector<float>, world.toml [pay] crew
        constexpr uintptr_t respawn_fee = 0x2BB8;      // float, world.toml [respawn] fee
        constexpr uintptr_t map_blocks = 0x2B18;       // int x0, z0, nx, nz (in blocks)
        constexpr uintptr_t block_m = 0x38DC;          // float, metres per block
        constexpr uintptr_t balance = 0x111E8;         // double, dollars
        constexpr uintptr_t total_sales = 0x111F8;     // double, every load's payout added up
        constexpr uintptr_t recovery_paid = 0x11200;   // double
        constexpr uintptr_t recovery_list = 0x11208;   // std::vector<double>
        constexpr uintptr_t walker_base = 0x14B90;     // size_t, machine number of player 0's walker
        constexpr uintptr_t machines = 0x14C60;        // std::vector<Machine*>, by machine number
        constexpr uintptr_t local_player = 0x15134;    // int
        constexpr uintptr_t controlled = 0x1506C;      // int, machine the local player drives (their walker on foot)

        // Machine (vtable at +0): +0x08 std::string name; vtable[22] position (dvec4, hidden return)
        constexpr uintptr_t m_name = 0x08;
        constexpr int vt_position = 22;
        // Walker (the player on foot), a Machine
        constexpr uintptr_t w_pos = 0xE60;             // dvec4
        constexpr uintptr_t w_vel = 0xE80;             // vec4
        constexpr uintptr_t w_yaw = 0xEB0;             // float, radians
        constexpr uintptr_t w_seat = 0xF20;            // int machine number it sits in, -1 on foot
        constexpr uintptr_t w_config = 0x14E0;         // AvatarConfig* (avatar.toml)
        // AvatarConfig
        constexpr uintptr_t a_walk = 0x0C, a_accel = 0x10, a_run = 0x14, a_sprint = 0x18, a_jump = 0x28;
        constexpr uintptr_t a_swim = 0x4C;
        // camera view (play loop local, pointer at frame + 0x418): dvec3 pos, +0x20 yaw, +0x24 pitch, +0x28 fov
    }

    void Update();                 // once per frame: finds / re-validates the session
    uintptr_t Session();           // 0 when not found (menus, or layout changed)
    const char* Status();
    uintptr_t Exe();                                   // where dirttown.exe is loaded
    bool Prolog(uintptr_t rva, const unsigned char* bytes16);   // does the game's code there start with these 16 bytes?
    bool OnMainThread();           // the thread whose stack holds the session (the game's sim thread)

    // SEH-guarded raw access; Read/Write take a session offset, ReadAt/WriteAt an absolute address
    bool CopyIn(uintptr_t addr, void* dst, size_t n);
    bool CopyOut(uintptr_t addr, const void* src, size_t n);
    template <class T> bool ReadAt(uintptr_t addr, T& v) { return addr && CopyIn(addr, &v, sizeof v); }
    template <class T> bool WriteAt(uintptr_t addr, const T& v) { return addr && CopyOut(addr, &v, sizeof v); }
    template <class T> bool Read(uintptr_t offset, T& v) { return Session() && ReadAt(Session() + offset, v); }
    template <class T> bool Write(uintptr_t offset, const T& v) { return Session() && WriteAt(Session() + offset, v); }
    inline bool ReadDouble(uintptr_t offset, double& v) { return Read(offset, v); }
    inline bool WriteDouble(uintptr_t offset, double v) { return Write(offset, v); }

    struct Vec3 { double x = 0, y = 0, z = 0; };

    // machines
    size_t MachineCount();
    uintptr_t Machine(size_t i);                       // 0 for an empty slot
    bool MachineName(size_t i, char* out, size_t n);
    bool MachinePos(size_t i, Vec3& p);                // via the class's own position getter
    size_t PlayerMachine();                            // this player's walker's machine number
    uintptr_t Walker();
    int Seat();                                        // machine number the player sits in, -1 on foot

    // world
    bool GroundHeight(double x, double z, float& y);   // terrain surface (dirttown.exe+0xC4FB90)
    bool MapRect(double& x0, double& z0, double& x1, double& z1);
    bool Camera(Vec3& pos, float& yaw, float& pitch, float* fovDeg = nullptr);  // forward = (sin y cos p, sin p, -cos y cos p)

    // the site's own machines (its roster, session + 0x15690: a map from machine number to the site's row)
    bool SiteSpot(size_t machine, Vec3& p, float& yawRad);   // where the site put it: x, z and heading (y is left alone)
    int Owner(size_t machine);                         // the player it belongs to (session + 0x15138), -1 when unknown

    // the load-out's trucks (session + 0x14ED0: one record of 0xF0 bytes each, truck number at +0x40, its tipper at +0x44)
    int LoadoutTrucks(int trucks[], int tippers[], int max);
    // the game's own "truck leaves": sells what its tipper holds, takes truck and tipper off the site;
    // the load-out then puts the pair down again at the road's start, tipper on the hook
    bool LoadoutSendOut(size_t truck);

    // actions (main thread only: they run game code that touches physics)
    // PlaceMachineAt (dirttown.exe+0xE81E90): what spawning, deliveries and summons use
    bool Place(size_t machine, const Vec3& p, float yaw);

    // the game's class of each machine
    bool MachineClass(size_t i, char* out, size_t n);  // "excavator", "rock_bucket"... (session + 0x14C78)

    // the depot: machines you own that are not on the map (what the station's "bring out" does)
    const char* CanBringOut(const char* cls);         // null when one of yours of that class is stowed
    int BringOut(const char* cls);                     // spawns it at the station, returns its number, -1 on failure
    bool Ready();
    bool PreviewMode();                                // tools\preview.exe draws the menu without the game                                      // the game functions match this build
}
