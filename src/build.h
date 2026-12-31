// The builds of Dirt Town the trainer knows, and where each keeps what the trainer uses.
//
// Dirt Town 0.1.0 has shipped on Steam in three builds with different code: 32f1c090b71d (the first public
// one), 9b728dc85f75 (staging from its 2026-12-06 update; it was 6681a977bee2 before) and d688fe6ae923 (staging
// from its 2026-12-07 update); 0.2.0 came to staging on 2026-12-08 as 6567e33bb70c. Their session differs by a
// few fields here and there, so every place that
// differs is in the table below, one column per build. At start the trainer reads which build the game is
// (the build id it prints for --version), picks that column, and checks each game routine's first 16 bytes
// before it is ever called. A build that is in no column leaves the trainer off.
//
// How a new column is found: each routine of a known build is looked for in the new code by its
// instructions (addresses masked out), and each field by lining up the code around every instruction that
// reads it (tools: scratchpad memscan\sigmap.py, fuzzy.py, offmap.py, fdiff.py), then checked in a live game.
#pragma once
#include <cstdint>

namespace game {
    // a routine of dirttown.exe and its first 16 bytes. Bit i of `loose` lets byte i differ: an address in the
    // code that another mod may point somewhere else (the Spawn Menu kit gives the shop's kind list more rows).
    struct Code { uintptr_t rva; unsigned char head[16]; unsigned short loose = 0; };

    // A field that sits in an object the session points to (from 778e4f870e24 on: the account, the load-out, the rain):
    // the pointer's place in the session and the field's place in the object, in one session offset. Adding a small
    // number to it moves the field, as with a plain offset. game::At turns either kind into an address.
    constexpr uintptr_t kVia = 0x80000000u;
    constexpr uintptr_t Via(uintptr_t pointer, uintptr_t field) { return kVia | (pointer / 8) << 13 | field; }   // pointer < 0x40000, field < 0x2000
    constexpr uintptr_t ViaPointer(uintptr_t offset) { return (offset & ~kVia) >> 13 << 3; }
    constexpr uintptr_t ViaField(uintptr_t offset) { return offset & 0x1FFF; }
    static_assert(ViaPointer(Via(0x3FFF8, 0x1FFF)) == 0x3FFF8 && ViaField(Via(0x3FFF8, 0x1FFF)) == 0x1FFF);

    struct Build {
        const char* id;                 // what `dirttown --version` prints after the version
        const char* branch;             // the Steam branch it ships on
        // routines
        Code place_at, ground_height, can_spawn, spawn, truck_leaves;
        Code catalogue, ship_list, kind_index, tree_insert;             // the shop
        Code lay_snow, cell_at, put_cell, set_season;                   // weather and snow
        // the play loop: session = align32(rsp + loop_session); [rsp + loop_view] is the camera's view, which is
        // session + view (0: not read for this build)
        uintptr_t loop_session, loop_view, view;
        // session offsets
        uintptr_t map_blocks, crew_pay, respawn_fee, materials, ground, block_m, blast, site_path;
        uintptr_t weather;              // the weather's block: +0 snow waiting to settle, +4 snowfall, +0xC air,
                                        // +0x28 melt rate, +0x60 rain, +0x64 wetness, +0x84 season
        uintptr_t balance, total_sales, recovery_paid, recovery_list, belt;
        uintptr_t walker_base, machines, classes, loadout_trucks, loadout, controlled, local_player, owners, roster;
        uintptr_t networked, guest, tally, snow_thaw, look;
        // inside the blast settings (rock.toml [blast]): each a pair of floats
        uintptr_t blast_crater, blast_launch, blast_spray, blast_soil, blast_rock_soil;
        // inside the avatar config (avatar.toml, the walker's +0x14E0): [chain] max_chains (int, how many tow
        // chains the site holds before the oldest is put away) and snap_kn (float: a tow chain or winch line
        // whose segment pulls more than this many kN snaps). 0: the build's chains have neither
        uintptr_t chain_cap, chain_snap;
        // the walker (the player on foot, a machine): position (dvec4), velocity (vec4), heading (float, radians),
        // the machine number it sits in (-1 on foot) and its AvatarConfig* (avatar.toml)
        uintptr_t w_pos, w_vel, w_yaw, w_seat, w_config;
        // the dirt bike: the bike's tuning pointer, and in the tuning crash_land and hold_dv (the limits a landing or
        // a hit must stay under to keep the rider on), and where its mass, wheelbase, thrust, brake ... power row starts
        uintptr_t bike_tuning, bike_crash, bike_hold, bike_row;
        // the site's trees: the game's own "this felled tree is gone" (session, index), and where the session keeps
        // its std::vector of every tree, standing or felled (0x2E0 bytes a tree in every build)
        Code remove_tree;
        uintptr_t trees;
        // inside the avatar config: [rock_carry] max_kg and reach_m, [explosives] push_s, and the lengths of the
        // explosives raise and place animations (0.2.0 added [seat] exit_room, so these sit 8 bytes later there)
        uintptr_t a_carry, a_reach, a_push_s, a_raise_len, a_place_len;
        // the Machine vtable slot of its position getter (dvec4, hidden return): 22 until 5c25db8fe242 added one before it
        int vt_position = 22;
        // what came in front of the ground's own fields (its size, levels and voxel pool) in this build
        uintptr_t ground_shift = 0;
        // the ground's levels and voxel pool sit this much later than on public 32f1c090b71d, from staging3 a6b08be93651 on.
        // On a port check it against put_cell: it adds [ground + 0x1F8 + shift + this] and [ground + 0x230 + shift + this]
        uintptr_t levels_shift() const { return levels ? levels : vt_position >= 30 ? 0x40 : 0; }
        // how far into a machine the engine and hydraulics pages look for its pointers
        uintptr_t machine_end = 0x1320;
        // how much later the look block's night colours and time of day sit (from 4b79ec0bbdee on), and a material's size
        uintptr_t look_shift = 0, material = 0x170;
        // the game's lists are { first, count, capacity } in this build; { first, end, end of capacity } before it
        bool counted = false;
        // the bike's power from the start of its row, and its third limit, stop_most_ms (speed lost at once; 0: the build has none)
        uintptr_t bike_power = 0x64, bike_stop = 0;
        // where a geared engine's torque, max rpm and min rpm start in a stock machine's drive
        uintptr_t engine_row = 0x60;
        // a tree's size, how much later its flags sit, and whether remove_tree takes a reason (0 crushed, 1 charge, 2 off the map)
        uintptr_t tree_size = 0x2E0, tree_shift = 0;
        bool tree_reason = false;
        // the rain, with the wetness 4 after it, and how far the season sits behind it. 0: in the weather's block at +0x60
        uintptr_t rain = 0, rain_season = 0x24;
        // the air's temperature and the snow's melt rate. 0: in the weather's block at +0xC and +0x28
        uintptr_t air = 0, melt = 0;
        uintptr_t levels = 0;            // levels_shift of a build that has its own (d92831bb5c11), 0: by vt_position
        // a machine's row in the site (B().classes, the roster) starts with a plain text pointer from c0b48cb517ec on, with a
        // std::string before it: everything behind it sits 0x18 earlier. x, z right after it and the heading in degrees
        bool row_text() const { return vt_position >= 31; }
        uintptr_t row_x() const { return row_text() ? 0x0C : 0x24; }
        uintptr_t row_yaw() const { return row_text() ? 0x18 : 0x30; }
        uintptr_t air_at() const { return air ? air : weather + 0x0C; }
        uintptr_t melt_at() const { return melt ? melt : weather + 0x28; }
    };

    const Build& B();                   // the game's build (the public one's table until it is known)
    bool Known();                       // the game is one of the builds in the table
    const char* BuildName();            // "public 32f1c090b71d", "staging d688fe6ae923", or what was found
    // a list as the game keeps it, read as { first, end } in every build: `end` is the list's second word, `item` its item size
    inline uintptr_t ListEnd(uintptr_t first, uintptr_t end, size_t item) {
        if (!B().counted) return end;
        return end > (size_t(1) << 32) ? 0 : first + end * item;      // no list is that long: 0 is before any first
    }
    // and the other way round, for a list the trainer changes
    inline uintptr_t ListWord(uintptr_t first, uintptr_t end, size_t item) { return B().counted ? (end - first) / item : end; }
    uintptr_t Fn(const Code& c);        // the routine's address, 0 when its code is not what the table says
}
