// Fallen trees: takes every felled tree and log off the site at once.
// The session keeps every tree of the site, standing or not, in one std::vector (B().trees), B().tree_size bytes a tree
// (0x2E0, and 0x300 with everything below +0x20 later from c0b48cb517ec on):
//   +0x00 int species, +0xE0 byte standing (0 once it has gone over), +0xE1 byte a log (its crown shed, or a cut
//   piece), +0x144 byte awake in the physics, +0x2C4 int its physics body (-1: none)
// B().remove_tree (session, index) is the game's own. It runs when a log is crushed to dust, when a charge splinters a
// felled tree, and when a felled tree goes off the map. It takes the body out of the physics, unhooks any chain on it,
// tells the other players, and erases the tree from the vector (the ones after it move down one, so this goes from
// the back).
#include "../feature.h"
#include "../lang.h"
#include "../game.h"
#include "../log.h"
#include "../ui.h"
#include "imgui.h"
#include <windows.h>
#include <cstdio>

namespace {
    // how big a tree is and where its flags sit in this build
    uintptr_t Size() { return game::B().tree_size; }
    uintptr_t Standing() { return 0xE0 + game::B().tree_shift; }      // the log flag is the next byte
    constexpr size_t kMaxTrees = 200000;

    // the vector's start and how many trees it holds; false when it does not look like one
    bool List(uintptr_t& begin, size_t& n) {
        const uintptr_t kTree = Size();
        uintptr_t be[2];
        if (!game::ReadList(game::B().trees, kTree, be)) return false;
        const uintptr_t b = be[0], e = be[1];
        if (b == e) { begin = 0; n = 0; return true; }
        if (!b || (e - b) / kTree > kMaxTrees) return false;
        begin = b; n = (e - b) / kTree;
        return true;
    }

    struct Count { int standing = 0, felled = 0, logs = 0; };
    bool Tally(Count& c) {
        const uintptr_t kTree = Size(), kStanding = Standing();
        uintptr_t b; size_t n;
        if (!List(b, n)) return false;
        for (size_t i = 0; i < n; ++i) {
            unsigned char f[2];
            if (!game::CopyIn(b + i * kTree + kStanding, f, 2)) return false;
            if (f[0]) ++c.standing; else if (f[1]) ++c.logs; else ++c.felled;
        }
        return true;
    }

    // every tree that is down, through the game's own routine; how many went, -1 when the game faulted
    int ClearFallen(uintptr_t session, uintptr_t fn) {
        using Remove = void (*)(uintptr_t, size_t);
        using RemoveFor = void (*)(uintptr_t, size_t, int);
        const bool reason = game::B().tree_reason;
        const uintptr_t kTree = Size(), kStanding = Standing();
        const uintptr_t at = session + game::B().trees;
        int gone = 0;
        __try {
            auto end = [&] { return game::ListEnd(*reinterpret_cast<uintptr_t*>(at), *reinterpret_cast<uintptr_t*>(at + 8), kTree); };
            size_t i = (end() - *reinterpret_cast<uintptr_t*>(at)) / kTree;
            while (i-- > 0) {
                const uintptr_t b = *reinterpret_cast<uintptr_t*>(at), e = end();
                if (i >= (e - b) / kTree) continue;
                if (*reinterpret_cast<unsigned char*>(b + i * kTree + kStanding)) continue;
                if (reason) reinterpret_cast<RemoveFor>(fn)(session, i, 0);        // 0: crushed
                else reinterpret_cast<Remove>(fn)(session, i);
                ++gone;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
        return gone;
    }
}

struct Trees : Feature {
    bool pending = false;
    char note[256] = "";

    const char* Name() override { return "Fallen trees"; }
    const char* Page() override { return "Trees"; }
    const char* Tab() override { return "World"; }
    int Order() override { return 19; }

    // in someone else's game the host decides what is on the site
    static bool Guest() {
        unsigned char net = 0; int me = 0;
        return game::Read(game::B().networked, net) && game::Read(game::B().local_player, me) && net && me != 0;
    }

    void Clear() {
        pending = false;
        Count before;
        const uintptr_t fn = game::Fn(game::B().remove_tree);
        if (!fn || !Tally(before)) { snprintf(note, sizeof note, T("this game version keeps its trees somewhere else")); return; }
        const int down = before.felled + before.logs;
        if (!down) { snprintf(note, sizeof note, T("nothing to clear: no tree on the site is down")); return; }
        const int gone = ClearFallen(game::Session(), fn);
        if (gone < 0) { snprintf(note, sizeof note, "%s", T("the game faulted while taking the trees away")); Log("trees: clearing faulted"); return; }
        Count after; Tally(after);
        if (gone == 1) snprintf(note, sizeof note, "%s", T("took 1 fallen tree off the site"));
        else snprintf(note, sizeof note, T("took %d fallen trees and logs off the site"), gone);
        if (gone == 1) ui::Toast("Cleared 1 fallen tree"); else ui::Toast("Cleared %d fallen trees", gone);
        Log("trees: cleared %d (%d felled, %d logs); %d standing, %d down left", gone, before.felled, before.logs,
            after.standing, after.felled + after.logs);
    }

    // the game's code has to run on its own thread: the menu is drawn there, but a press while it is not waits a frame
    void Tick() override {
        if (!pending) return;
        if (!game::Session()) { pending = false; return; }
        if (game::OnMainThread()) Clear();
    }

    void Draw() override {
        if (!game::Session()) { ui::Hint("Load into a site to use this."); return; }
        Count c;
        const bool known = game::Fn(game::B().remove_tree) && Tally(c);
        if (!known) { ui::Warn("This game version keeps its trees somewhere else."); return; }

        ui::Sub("Trees on this site");
        char v[32];
        snprintf(v, sizeof v, "%d", c.standing); ui::Stat("Standing", v);
        snprintf(v, sizeof v, "%d", c.felled); ui::Stat("Fallen", v);
        snprintf(v, sizeof v, "%d", c.logs); ui::Stat("Logs", v);

        ui::Sub("Clear the fallen ones");
        const bool guest = Guest();
        const int down = c.felled + c.logs;
        ImGui::BeginDisabled(guest || down == 0 || pending);
        ui::Row("Every tree that is down", ui::ButtonWidth("Clear them all"));
        if (ui::Button("Clear them all")) {
            pending = true;
            if (game::OnMainThread()) Clear();
        }
        ImGui::EndDisabled();
        if (guest) ui::Hint("The host decides what is on the site in multiplayer.");
        else ui::Hint("Takes every tree that has gone over off the site at once: knocked down, pushed over, run into, "
                      "felled or cut into logs. Standing trees stay. The game takes them away as it does when "
                      "a machine crushes a log to dust.");
        if (note[0]) ui::Note("%s", note);
    }
};

REGISTER_FEATURE(Trees);
