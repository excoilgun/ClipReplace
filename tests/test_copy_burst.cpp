#include "../src/copy_burst.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

using triplecopy::CopyAction;
using triplecopy::CopyBurst;
using triplecopy::IsCleanup;

int main() {
    for (const bool single : {false, true}) {
        for (const unsigned interval : {150u, 230u, 3000u}) {
            const unsigned delay = interval + 40 > 220 ? interval + 40 : 220;
            CopyBurst b;
            assert(b.Action(single) == CopyAction::None);
            assert(!b.Press(100, interval));
            assert(b.Action(single) == (single ? CopyAction::SingleCleanup : CopyAction::None));
            assert(b.Press(100 + interval, interval));
            assert(b.Action(single) == CopyAction::Bypass);
            assert(!IsCleanup(b.Action(single)));
            // Stale first-press debounce cannot settle a newly extended burst.
            assert(b.SettleRemaining(100 + delay, delay) == interval);
            assert(b.SettleRemaining(100 + interval + delay - 1, delay) == 1);
            assert(b.SettleRemaining(100 + interval + delay, delay) == 0);
            // Immediate other-key handling uses the same bypass decision.
            b.Clear();
            assert(b.Action(single) == CopyAction::None);
            assert(!b.Press(1000 + delay, interval));
            assert(b.Action(single) == (single ? CopyAction::SingleCleanup : CopyAction::None));
            assert(b.Press(1000 + delay + 1, interval));
            assert(b.Press(1000 + delay + 2, interval));
            assert(b.Action(single) == CopyAction::FullCleanup);
            assert(IsCleanup(b.Action(single)));
            assert(b.Press(1000 + delay + 3, interval));
            assert(b.Action(single) == CopyAction::FullCleanup);
            // Presses outside the interval start a new normal gesture.
            assert(!b.Press(1000 + delay + 3 + interval + 1, interval));
            assert(b.Action(single) == (single ? CopyAction::SingleCleanup : CopyAction::None));
            b.Clear();
            assert(b.SettleRemaining(11000, delay) == 0);
        }
    }
    std::puts("Copy burst tests passed (both modes, min/default/max intervals).");
}
