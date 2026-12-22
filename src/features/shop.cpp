// Shop: every machine for sale at the forward station, as a switch.
//
// The station's shop lists an item when two of the game's tables agree:
//   the catalogue  (data/shop.toml, B().catalogue returns it): a vector of { name, tagline, price },
//   the ship list  (data/ship.toml, B().ship_list): a map of the items this build of the game ships.
// The game ships the dozer, excavator, hauler and so on but leaves them out of the catalogue, so the shop
// never offers them. The switch adds catalogue entries for them, in memory: no data file is replaced, so a
// game update that changes shop.toml keeps working, and switching it off takes the offers out again at once.
// What you already bought is not in either table (it is in your account), so it stays on the board.
//
// Cut machines (tractor, snowmobile, trailers ...) have their settings in the game's pack but no model. When
// a mod supplies the model files (mods/<mod>/override/machines/<name>.mesh, served by the mod loader) they
// are entered in the ship list at start, so ones you own load in any case, and the switch offers them too.
//
// Both tables are the game's own libstdc++ containers. Everything put into them is allocated with the
// game's allocator (ucrtbase malloc), so the game can free it at exit like its own.
#include "../feature.h"
#include "../lang.h"
#include "../game.h"
#include "../log.h"
#include "../paths.h"
#include "../settings.h"
#include "../ui.h"
#include "imgui.h"
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>

namespace {
    struct GStr { char* p; size_t len; union { char buf[16]; size_t cap; }; };          // libstdc++ std::string
    struct Item { GStr name, tagline; float price; unsigned pad; };                      // a catalogue row
    struct GVec {                                                                         // `e` and `cap` by the build: build.h, ListEnd
        uintptr_t b, e, cap;
        uintptr_t End(size_t item) const { return game::ListEnd(b, e, item); }
        void Set(uintptr_t first, uintptr_t end, uintptr_t full, size_t item) { b = first; e = game::ListWord(first, end, item); cap = game::ListWord(first, full, item); }
    };
    struct Node { int color; int pad; Node* parent; Node* left; Node* right; GStr key; GVec files; };   // a ship-list entry
    static_assert(sizeof(GStr) == 0x20 && sizeof(Item) == 0x48 && sizeof(Node) == 0x58, "the game's layouts");

    // the game's routines (build.h has each build's address):
    //   B().catalogue    vector<Item>* ()
    //   B().ship_list    Ship* (): +0x20 the map's header node, +0x40 its count
    //   B().kind_index   int (const { size_t len; const char* p; }*): the station's board draws an item from the
    //                    game's built-in list of kinds (name, title, heading), and a name that is not on it stops
    //                    the game. This returns a kind's place on the list, -1 for none.
    //   B().tree_insert  std::_Rb_tree_insert_and_rebalance(bool left, node, parent, header&)
    template <class F> F Call(const game::Code& c) { return reinterpret_cast<F>(game::Fn(c)); }

    // What the switch offers. `mesh` is set for the cut machines: the model file a mod has to supply.
    struct Offer { const char* name; float price; const char* tagline; const char* mesh; bool needsToml; };
    const Offer kOffers[] = {
        { "excavator", 135000, "A tracked excavator: digs, loads and wears every bucket and tool the station sells.", nullptr, false },
        { "dozer", 120000, "A crawler dozer for pushing a fill out, cutting a grade and shifting what will not be carried.", nullptr, false },
        { "large_loader", 145000, "A big wheel loader: fills a hauler in a few buckets and carries a stockpile across the site.", nullptr, false },
        { "hauler", 150000, "An articulated hauler that takes a full load of spoil or ore over ground a truck would not.", nullptr, false },
        { "truck", 38000, "A work truck for the road and the tracks: tows, carries and gets you there.", nullptr, false },
        { "hooklift", 115000, "A hooklift truck: pulls a body up onto its back, hauls it and tips it.", nullptr, false },
        { "tipper", 16000, "A tipping body for the hooklift, for spoil, stone and ore.", nullptr, false },
        { "dirtbike", 6500, "A light dirt bike for getting round the site quickly.", nullptr, false },
        { "wheeled_crusher", 95000, "A towed crusher: boulders and blasted rock in, stone you can sell out.", nullptr, false },
        { "feeder", 110000, "A hopper and belt that loads what you tip into it onto a truck.", nullptr, false },
        // cut from this build: settings in the game's pack, models only from a mod
        { "medium_loader", 85000, "A mid-size wheel loader that takes a bucket, forks, a flipper or a plow.", "medium_loader", false },
        { "tractor", 45000, "A farm tractor with a front loader and a hitch for the trailers.", "tractor", false },
        { "snowmobile", 12000, "A light tracked sled for deep snow and steep ground.", "snowmobile", false },
        { "truck_plow", 6500, "A plow blade for the front of the truck.", "truck_plow", false },
        { "bale_trailer", 9500, "A flat trailer for the tractor: pallets, pipes and whatever is bulky.", "bale_trailer", false },
        { "flatrack", 11000, "A flat body for the hooklift, to carry a machine or a stack of gear.", "flatrack", false },
        { "flipper", 18500, "A wide folding-wing bucket for the medium loader, for snow and light bulk.", "flipper", true },
    };
    constexpr int kOfferCount = int(sizeof kOffers / sizeof kOffers[0]);

    using MallocFn = void* (*)(size_t);
    MallocFn GameMalloc() {
        static MallocFn fn = reinterpret_cast<MallocFn>(GetProcAddress(GetModuleHandleA("ucrtbase.dll"), "malloc"));
        return fn;
    }
    // a string the game owns: in place up to 15 letters, else on the game's heap
    bool MakeStr(GStr& s, const char* text) {
        size_t len = strlen(text);
        s.len = len;
        if (len < 16) { s.p = s.buf; memcpy(s.buf, text, len + 1); return true; }
        s.p = static_cast<char*>(GameMalloc()(len + 1));
        if (!s.p) return false;
        memcpy(s.p, text, len + 1); s.cap = len;
        return true;
    }
    bool Is(const GStr& s, const char* text) { size_t n = strlen(text); return s.len == n && s.p && !memcmp(s.p, text, n); }
    int Compare(const char* a, size_t an, const char* b, size_t bn) {                    // std::less<std::string>
        int c = memcmp(a, b, an < bn ? an : bn);
        return c ? c : (an < bn ? -1 : an > bn ? 1 : 0);
    }

    // was the file there when the game started? The mod loader lists its overrides once, at start, so a
    // file copied in while the game runs is not served until the next start.
    bool ThereAtStart(const std::wstring& path) {
        WIN32_FILE_ATTRIBUTE_DATA fa; FILETIME made, gone, kernel, user;
        if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &fa)) return false;
        if (!GetProcessTimes(GetCurrentProcess(), &made, &gone, &kernel, &user)) return true;
        return CompareFileTime(&fa.ftCreationTime, &made) < 0;
    }

    // the sub-folders of `dir` (no dot folders), each with a trailing backslash
    std::vector<std::wstring> SubDirs(const std::wstring& dir) {
        std::vector<std::wstring> out;
        WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW((dir + L"*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) return out;
        do {
            if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && fd.cFileName[0] != L'.')
                out.push_back(dir + fd.cFileName + L"\\");
        } while (FindNextFileW(h, &fd));
        FindClose(h);
        return out;
    }

    // <game>\mods\<mod>\override\machines\<file>: does any mod supply it? (wide paths: any game folder works)
    // A mod installed as a zip is in the loader's unpacked copy, <game>\mods\.unpacked\<zip>\mods\<mod>\, which the
    // loader fills at start before it lists the overrides, so there only being there counts.
    bool ModHasMachineFile(const char* file) {
        static const std::wstring mods = paths::GameDir() + L"mods\\";
        std::wstring rel = L"override\\machines\\" + std::wstring(file, file + strlen(file));   // plain ASCII names
        for (const auto& d : SubDirs(mods))
            if (ThereAtStart(d + rel)) return true;
        for (const auto& z : SubDirs(mods + L".unpacked\\"))
            for (const auto& d : SubDirs(z + L"mods\\"))
                if (GetFileAttributesW((d + rel).c_str()) != INVALID_FILE_ATTRIBUTES) return true;
        return false;
    }
}

struct Shop : Feature {
    bool on = false;
    bool usable = true;            // false once the game's code turned out not to be this build's
    bool shipDone = false;         // the cut machines were entered (or found absent), once
    bool added[kOfferCount] = {};  // put on the board by us (not already the game's own offer)
    bool have[kOfferCount] = {};   // the offer can be sold: shipped by the game, or its model is installed
    int nCut = 0;                  // cut machines found
    // the catalogue as we rebuilt it: the game's rows first, ours after them
    uintptr_t ourBuf = 0; size_t nGame = 0, nOurs = 0;
    char note[256] = "";
    // "everything is free": the catalogue's prices at 0, the game's own kept here by row
    bool free_ = false;
    uintptr_t freeBuf = 0; size_t freeN = 0; float freeOrig[256] = {};

    const char* Name() override { return "Shop"; }
    const char* Tab() override { return "Money"; }
    int Order() override { return 30; }
    bool Badge(char* b, size_t n) override { if (!usable || (!on && !free_)) return false; snprintf(b, n, free_ ? (on ? T("SHOP+ FREE") : T("SHOP FREE")) : T("SHOP+")); return true; }
    void Reset() override { on = false; free_ = false; }
    void LoadSettings() override { on = settings::B("shop.all", false); free_ = settings::B("shop.free", false); }
    void SaveSettings() override { settings::Set("shop.all", on); settings::Set("shop.free", free_); }
    void Shutdown() override { bool keep = on, keepFree = free_; on = false; free_ = false; ApplyFree(); Apply(); on = keep; free_ = keepFree; }

    bool CodeMatches() {
        const game::Build& L = game::B();
        return GameMalloc() && game::Fn(L.catalogue) && game::Fn(L.ship_list) && game::Fn(L.tree_insert) && game::Fn(L.kind_index);
    }

    // is the name one of the kinds the station's board can draw?
    static bool Known(const char* name) {
        struct { size_t len; const char* p; } view{ strlen(name), name };
        __try { return Call<int (*)(const void*)>(game::B().kind_index)(&view) >= 0; }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    // the ship list's header node (the map's end()), null when it cannot be read
    static Node* ShipHeader() {
        __try {
            uintptr_t ship = Call<uintptr_t (*)()>(game::B().ship_list)();
            return ship ? reinterpret_cast<Node*>(ship + 0x20) : nullptr;
        } __except (EXCEPTION_EXECUTE_HANDLER) { return nullptr; }
    }
    static bool Shipped(Node* header, const char* name) {
        __try {
            size_t n = strlen(name);
            for (Node* x = header->parent; x;) {
                int c = Compare(name, n, x->key.p, x->key.len);
                if (!c) return true;
                x = c < 0 ? x->left : x->right;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
        return false;
    }
    // enter `name` in the ship list, as the game's own reader does
    static bool Ship(Node* header, const char* name, const char* mesh) {
        __try {
            size_t n = strlen(name);
            Node* parent = header; bool left = true;
            for (Node* x = header->parent; x;) {
                int c = Compare(name, n, x->key.p, x->key.len);
                if (!c) return true;
                parent = x; left = c < 0;
                x = left ? x->left : x->right;
            }
            Node* node = static_cast<Node*>(GameMalloc()(sizeof(Node)));
            GStr* file = static_cast<GStr*>(GameMalloc()(sizeof(GStr)));
            if (!node || !file) return false;
            memset(node, 0, sizeof *node); memset(file, 0, sizeof *file);
            if (!MakeStr(node->key, name) || !MakeStr(*file, mesh)) return false;
            const uintptr_t f = reinterpret_cast<uintptr_t>(file);
            node->files.Set(f, f + sizeof(GStr), f + sizeof(GStr), sizeof(GStr));
            Call<void (*)(bool, Node*, Node*, Node*)>(game::B().tree_insert)(left, node, parent, header);
            ++*reinterpret_cast<size_t*>(reinterpret_cast<uintptr_t>(header) + 0x20);          // the map's count
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    // once, on the game's thread: which offers can be sold, and the cut machines a mod supplies go on the ship list
    void ShipCutMachines() {
        shipDone = true;
        Node* header = ShipHeader();
        if (!header) { usable = false; Log("shop: the ship list could not be read; the shop switch is off"); return; }
        char found[256] = ""; int at = 0;
        for (int i = 0; i < kOfferCount; ++i) {
            const Offer& o = kOffers[i];
            if (!Known(o.name)) { have[i] = false; Log("shop: %s is not a kind this build's board knows; left out", o.name); continue; }
            if (!o.mesh) { have[i] = Shipped(header, o.name); continue; }
            char file[64]; snprintf(file, sizeof file, "%s.mesh", o.mesh);
            bool files = ModHasMachineFile(file);
            if (files && o.needsToml) { snprintf(file, sizeof file, "%s.toml", o.name); files = ModHasMachineFile(file); }
            have[i] = files && Ship(header, o.name, o.mesh);
            if (have[i]) { ++nCut; if (at < int(sizeof found) - 32) at += snprintf(found + at, sizeof found - at, " %s", o.name); }
        }
        if (nCut) Log("shop: %d cut machine(s) with models from a mod entered in the ship list:%s", nCut, found);
        else Log("shop: no mod supplies models for the cut machines; the switch offers the %d the game ships", Count());
    }
    int Count() { int n = 0; for (bool h : have) n += h; return n; }

    // The catalogue with our rows behind the game's. Rebuilt when the game's buffer is not ours (the first
    // time, or after the game read shop.toml again); after that the switch only moves the vector's end.
    void Apply() {
        if (!usable || !shipDone) return;
        __try {
            GVec* v = Call<GVec* (*)()>(game::B().catalogue)();
            if (!v || !v->b) return;
            const uintptr_t vEnd = v->End(sizeof(Item));
            if (vEnd < v->b || (vEnd - v->b) % sizeof(Item) || (vEnd - v->b) / sizeof(Item) > 256) return;
            if (v->b != ourBuf) {
                if (!on) return;                                           // never switched on: the game's table is untouched
                Item* old = reinterpret_cast<Item*>(v->b);
                size_t n = (vEnd - v->b) / sizeof(Item);
                int add[kOfferCount], nAdd = 0;
                for (bool& a : added) a = false;
                for (int i = 0; i < kOfferCount; ++i) {
                    if (!have[i]) continue;
                    bool listed = false;
                    for (size_t j = 0; j < n && !listed; ++j) listed = Is(old[j].name, kOffers[i].name);
                    if (!listed) add[nAdd++] = i;
                }
                Item* buf = static_cast<Item*>(GameMalloc()((n + nAdd) * sizeof(Item)));
                if (!buf) return;
                memcpy(buf, old, n * sizeof(Item));
                if (freeBuf == v->b && freeN >= n) for (size_t j = 0; j < n; ++j) buf[j].price = freeOrig[j];   // not the zeroes of "free"
                freeBuf = 0;
                for (size_t j = 0; j < n; ++j) {                           // short strings point into their own row
                    if (old[j].name.p == old[j].name.buf) buf[j].name.p = buf[j].name.buf;
                    if (old[j].tagline.p == old[j].tagline.buf) buf[j].tagline.p = buf[j].tagline.buf;
                }
                size_t k = 0;
                for (int a = 0; a < nAdd; ++a) {
                    int i = add[a];
                    Item& it = buf[n + k];
                    memset(&it, 0, sizeof it);
                    if (!MakeStr(it.name, kOffers[i].name) || !MakeStr(it.tagline, kOffers[i].tagline)) break;
                    it.price = kOffers[i].price;
                    added[i] = true;
                    ++k;
                }
                // the game's old buffer is left as it is (never freed): its long strings are shared with the copy
                ourBuf = reinterpret_cast<uintptr_t>(buf); nGame = n; nOurs = k;
                v->Set(ourBuf, ourBuf + n * sizeof(Item), ourBuf + (n + k) * sizeof(Item), sizeof(Item));
                Log("shop: catalogue rebuilt, %zu of the game's rows and %zu more", n, k);
            }
            uintptr_t end = ourBuf + (nGame + (on ? nOurs : 0)) * sizeof(Item);
            if (v->End(sizeof(Item)) != end) { v->e = game::ListWord(ourBuf, end, sizeof(Item)); Log("shop: %zu extra offer(s) %s", nOurs, on ? "on the board" : "taken off the board"); }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            usable = false;
            Log("shop: the catalogue could not be changed; the shop switch is off");
        }
    }

    // every row's price at 0 while "free" is on (ours beyond the vector's end too), the game's own back when off
    void ApplyFree() {
        if (!usable) return;
        __try {
            GVec* v = Call<GVec* (*)()>(game::B().catalogue)();
            if (!v || !v->b) return;
            const uintptr_t vEnd = v->End(sizeof(Item));
            if (vEnd < v->b || (vEnd - v->b) % sizeof(Item)) return;
            size_t rows = v->b == ourBuf ? nGame + nOurs : (vEnd - v->b) / sizeof(Item);
            if (rows > 256) return;
            Item* it = reinterpret_cast<Item*>(v->b);
            if (free_) {
                if (freeBuf != v->b || freeN != rows) {                    // another table: note its prices first
                    for (size_t j = 0; j < rows; ++j) freeOrig[j] = it[j].price;
                    freeBuf = v->b; freeN = rows;
                    Log("shop: %zu price(s) set to 0", rows);
                }
                for (size_t j = 0; j < rows; ++j) if (it[j].price != 0) it[j].price = 0;
            } else if (freeBuf) {
                if (freeBuf == v->b && freeN == rows) { for (size_t j = 0; j < rows; ++j) it[j].price = freeOrig[j]; Log("shop: prices back"); }
                freeBuf = 0;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) { usable = false; Log("shop: the prices could not be changed; the shop page is off"); }
    }

    void Tick() override {
        if (!usable) return;
        if (!CodeMatches()) { usable = false; Log("shop: this build of the game has other shop code; the shop switch is off"); return; }
        if (!shipDone) ShipCutMachines();
        if (game::Guest()) return;                     // the host's game keeps the station's board in a session
        Apply();
        ApplyFree();
    }

    void Draw() override {
        if (!usable) { ui::Hint("Not available: this version of the game has different shop code."); return; }
        if (game::Guest()) { ui::Hint("In multiplayer the host's game decides this: it is off while you are a guest."); return; }
        if (ui::Toggle("Sell every machine at the station", &on)) snprintf(note, sizeof note, on ? T("the extra offers are on the station's board") : T("the extra offers are off the board"));
        ui::Toggle("Everything is free", &free_, "Every price on the station's board is $0 while this is on.");
        ui::Hint("Puts the machines the game ships but never sells on the forward station's board, at a price. "
                 "Off, they are gone from the shop again; what you bought stays yours and stays on the board.");
        if (on) {
            ui::Sub("Added to the shop");
            int shown = 0;
            for (int i = 0; i < kOfferCount; ++i) {
                if (!added[i]) continue;
                ++shown;
                char nice[48], money[32];
                snprintf(nice, sizeof nice, "%s", kOffers[i].name);
                for (char* c = nice; *c; ++c) if (*c == '_') *c = ' ';
                ui::Stat(nice, ui::Money(kOffers[i].price, money, sizeof money));
            }
            if (!shown) ui::Dim("Every machine is already on the board.");
        }
        if (nCut) ui::Hint("%d of these are machines cut from the game, with models from a mod you have installed.", nCut);
        else ui::Hint("The tractor, snowmobile, medium loader, trailers and the other cut machines join the list when a mod "
                      "supplies their models (mods\\<mod>\\override\\machines).");
        if (note[0]) ui::Note("%s", note);
    }
};

REGISTER_FEATURE(Shop);
