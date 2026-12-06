// The builds of Dirt Town the trainer knows, and where each keeps what the trainer uses.
//
// Steam has two branches of Dirt Town 0.1.0 with different code: the public one (32f1c090b71d) and the
// staging beta (6681a977bee2). Their session differs by a few fields here and there, so every place that
// differs is in the table below, one column per build. At start the trainer reads which build the game is
// (the build id it prints for --version), picks that column, and checks each game routine's first 16 bytes
// before it is ever called. A build that is in neither column leaves the trainer off.
//
// How the staging column was found: each routine of the public build was looked for in the staging code
// by its instructions (addresses masked out), and each session field by lining up the code around every
// instruction that reads it (tools: scratchpad memscan\sigmap.py, offmap.py, fdiff.py).
#pragma once
#include <cstdint>

namespace game {
    // a routine of dirttown.exe and its first 16 bytes. Bit i of `loose` lets byte i differ: an address in the
    // code that another mod may point somewhere else (the Spawn Menu kit gives the shop's kind list more rows).
    struct Code { uintptr_t rva; unsigned char head[16]; unsigned short loose = 0; };

    struct Build {
        const char* id;                 // what `dirttown --version` prints after the version
        const char* branch;             // the Steam branch it ships on
        // routines
        Code place_at, ground_height, can_spawn, spawn, truck_leaves;
        Code catalogue, ship_list, kind_index, tree_insert;             // the shop
        Code lay_snow, cell_at, put_cell, set_season;                   // weather and snow
        // the play loop: session = align32(rsp + loop_session); [rsp + loop_view] is the camera's view
        uintptr_t loop_session, loop_view;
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
    };

    const Build& B();                   // the game's build (the public one's table until it is known)
    bool Known();                       // the game is one of the builds in the table
    const char* BuildName();            // "public 32f1c090b71d", "staging 6681a977bee2", or what was found
    uintptr_t Fn(const Code& c);        // the routine's address, 0 when its code is not what the table says
}
