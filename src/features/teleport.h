// Shared player teleport, used by Teleport, Map, Machines and Fly.
#pragma once
#include "../game.h"
#include <string>
#include <vector>

namespace tp {
    // Moves whatever the player is in (the machine they sit in, or them on foot).
    // ground: put it on the terrain under (x, z). Kept inside the map. Main thread only.
    bool Player(game::Vec3 p, bool ground, const char** why = nullptr);
    bool PlayerPos(game::Vec3& p);                    // the walker, or the machine sat in
    float PlayerYaw();
    bool Crosshair(game::Vec3& hit);                   // where the camera's centre meets the ground
    bool ClampToMap(game::Vec3& p, double inset = 3.0);
    bool Back(const char** why = nullptr);             // return to where the last teleport started
    bool HasBack();
    struct Spot { std::string name; game::Vec3 p; long long site = 0; };   // site 0: saved before sites were told apart
    long long SiteKey();                               // this site, from its file's name (0 when not in one)
    bool SpotHere(const Spot& s);
    bool GoToSpot(const Spot& s, const char** why);   // exactly there, but never under the ground                      // saved on this site (or on no known site)
    std::vector<Spot>& Spots();                        // the saved spots of the Teleport page (the Map draws them)
    void Pretty(const char* raw, char* out, size_t n);  // "delivered_large_loader_3" -> "Large loader 3"
}
