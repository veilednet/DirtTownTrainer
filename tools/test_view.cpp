// The camera's view in the play loop's stack: only one of the two slots holds it, the other can hold a pointer to
// something that looks like a view (issue 6, the numbers are the ones read there on 8bc760ee0dcf).
//   cl /std:c++20 /EHsc /I src /DDT_PREVIEW tools\test_view.cpp src\game.cpp src\log.cpp src\paths.cpp user32.lib shell32.lib
#include "../src/build.cpp"
#include "view_slot.h"
#include <cstdio>
#include <iterator>
#include <vector>
namespace {
    int bad = 0;
    void Want(const char* id, const char* what, bool ok) { if (!ok) { printf("FAIL %s: %s\n", id, what); ++bad; } }
    void Run(const char* id, uintptr_t loopSession, uintptr_t loopView, uintptr_t inSession, bool odd) {
        std::vector<unsigned char> mem(0x80000);
        const uintptr_t lo = (reinterpret_cast<uintptr_t>(mem.data()) + 63) & ~uintptr_t(31), hi = reinterpret_cast<uintptr_t>(mem.data()) + mem.size();
        const uintptr_t rsp = lo + 0x4000 + (odd ? 16 : 0), session = (rsp + loopSession) & ~uintptr_t(31);
        const uintptr_t wrong = odd ? rsp - 16 : rsp + 16;                                       // the other rsp Find tries
        auto view = [](uintptr_t at, double x, float yaw, float pitch, float fov) {
            double p[3] = { x, 2, 3 }; float a[3] = { yaw, pitch, fov };
            memcpy(reinterpret_cast<void*>(at), p, sizeof p); memcpy(reinterpret_cast<void*>(at + 0x20), a, sizeof a);
        };
        auto put = [](uintptr_t at, uintptr_t v) { memcpy(reinterpret_cast<void*>(at), &v, sizeof v); };
        auto in = [&](uintptr_t p) { return p >= lo && p < hi; };
        auto copy = [&](uintptr_t from, void* to, size_t n) { if (from < lo || from + n > hi) return false; memcpy(to, reinterpret_cast<void*>(from), n); return true; };
        const uintptr_t real = session + inSession, junk = session - 0x18B30;
        view(real, 1, -0.152f, -0.236f, 55); view(junk, 9, 1.437f, 0, 1.436f);
        put(rsp + loopView, real); put(wrong + loopView, junk);
        view_slot::View v{};
        Want(id, "the view is found", view_slot::Find(session, loopSession, loopView, inSession, in, copy, v) && v.pos[0] == 1 && v.yaw == -0.152f && v.pitch == -0.236f && v.fov == 55);
        view(junk, 9, 1.437f, 0, 70);                                                            // junk with a normal fov
        v = {};
        Want(id, "junk with a normal fov is skipped", view_slot::Find(session, loopSession, loopView, inSession, in, copy, v) && v.fov == 55);
        put(rsp + loopView, junk);
        Want(id, "only junk: no camera", !view_slot::Find(session, loopSession, loopView, inSession, in, copy, v));
        put(rsp + loopView, real); view(real, 1, NAN, 0, 55);
        Want(id, "a view that is no number: no camera", !view_slot::Find(session, loopSession, loopView, inSession, in, copy, v));
        view(real, 1, 0, 0, 55); put(wrong + loopView, 0);
        Want(id, "a build without the place still finds it", view_slot::Find(session, loopSession, loopView, 0, in, copy, v) && v.pos[0] == 1);
    }
}
int main() {
    int n = 0;
    for (const auto& b : kBuilds) {
        if (!b.view) { printf("%s: place of the view not known\n", b.id); continue; }
        Want(b.id, "the view is on a 32 byte step", b.view % 32 == 0);
        for (bool odd : { false, true }) Run(b.id, b.loop_session, b.loop_view, b.view, odd);
        ++n;
    }
    if (!bad) printf("PASS the camera's view on %d builds\n", n);
    return bad != 0;
}
