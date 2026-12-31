#pragma once
// Where the play loop keeps the camera's view. No game or Windows calls in here: tools/test_view.cpp runs it alone.
#include <cmath>
#include <cstdint>
#include <cstring>

namespace view_slot {
    struct View { double pos[3]; float yaw, pitch, fov; };

    // session = align32(rsp + loopSession) and rsp is 16-aligned, so rsp is one of two places and only one of them has
    // the view's pointer in its slot. The other slot can hold a pointer to something else on the stack that looks like
    // a view (issue 6: a "fov" of 1.436), so the pointer must be session + inSession, where this build keeps the view.
    // inSession 0: not known, take the first that looks like a view.
    template <class InStack, class Copy>
    bool Find(uintptr_t session, uintptr_t loopSession, uintptr_t loopView, uintptr_t inSession, InStack inStack, Copy copy, View& out) {
        const uintptr_t backs[] = { loopSession & ~uintptr_t(31), ((16 + loopSession) & ~uintptr_t(31)) - 16 };
        for (uintptr_t back : backs) {
            uintptr_t view = 0;
            if (!copy(session - back + loopView, &view, sizeof view) || view % 8 || !inStack(view)) continue;
            if (inSession && view != session + inSession) continue;
            double p[3]; float a[3];
            if (!copy(view, p, sizeof p) || !copy(view + 0x20, a, sizeof a)) continue;
            if (!(a[2] > 1 && a[2] < 179) || !std::isfinite(a[0]) || !std::isfinite(a[1])) continue;
            memcpy(out.pos, p, sizeof p); out.yaw = a[0]; out.pitch = a[1]; out.fov = a[2];
            return true;
        }
        return false;
    }
}
