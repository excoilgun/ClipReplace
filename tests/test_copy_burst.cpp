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
            assert(b.thirdDown);
            assert(b.ReleaseThird(1000 + delay + 2 + 1, 600));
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
    for (const bool single : {false, true}) {
        for (const unsigned hold : {100u, 600u, 10000u}) {
            for (const unsigned gap : {150u, 230u, 3000u}) {
                for (const unsigned duration : {hold - 1, hold, hold + 1, hold * 3}) {
                    CopyBurst b;
                    b.Press(100, gap);
                    assert(!b.ReleaseThird(101, hold));
                    b.Press(100 + gap, gap);
                    assert(!b.ReleaseThird(100 + gap + 1, hold));
                    assert(b.Action(single) == CopyAction::Bypass);
                    const auto third = 100 + gap * 2;
                    b.Press(third, gap);
                    assert(b.thirdDown);
                    // A stale debounce is blocked by thirdDown even if its
                    // ordinary deadline passed while the key was held.
                    assert(b.thirdDown && b.SettleRemaining(third + gap + 40, gap + 40) == 0);
                    assert(b.ReleaseThird(third + duration, hold));
                    assert(!b.thirdDown);
                    const auto expected = duration >= hold
                        ? CopyAction::AlnumCleanup : CopyAction::FullCleanup;
                    assert(b.Action(single) == expected);
                    assert(IsCleanup(expected) && triplecopy::IsFullCleanup(expected));
                    assert(!b.ReleaseThird(third + duration + 1, hold));
                    if (duration >= hold) {
                        assert(b.SettleRemaining(third + duration, gap + 40) >= 60);
                        assert(b.SettleRemaining(third + duration + gap + 100, gap + 40) == 0);
                    }
                    b.Clear();
                    assert(!b.thirdDown && !b.longThird && b.Action(single) == CopyAction::None);
                }
                // A timer reaching the threshold promotes before release,
                // and later keyup cannot downgrade or double-trigger it.
                {
                    CopyBurst active;
                    active.Press(100, gap);
                    active.Press(101, gap);
                    active.Press(102, gap);
                    assert(active.thirdDown);
                    assert(active.HoldRemaining(102 + hold - 1, hold) == 1);
                    assert(!active.PromoteThird(102 + hold - 1, hold));
                    assert(active.Action(single) == CopyAction::FullCleanup);
                    assert(active.HoldRemaining(102 + hold, hold) == 0);
                    assert(active.PromoteThird(102 + hold, hold));
                    assert(active.thirdDown);
                    assert(active.Action(single) == CopyAction::AlnumCleanup);
                    assert(!active.PromoteThird(102 + hold + 100, hold));
                    assert(active.ReleaseThird(102 + hold + 100, hold));
                    assert(active.Action(single) == CopyAction::AlnumCleanup);
                    active.Clear();
                    assert(!active.thirdDown && !active.longThird);
                }
                // Holding the first/second/fourth press never qualifies.
                CopyBurst b;
                b.Press(100, gap);
                assert(!b.ReleaseThird(100 + hold, hold));
                b.Clear();
                b.Press(100, gap); b.Press(101, gap);
                assert(!b.ReleaseThird(101 + hold, hold));
                b.Clear();
                b.Press(100, gap); b.Press(101, gap); b.Press(102, gap);
                b.ReleaseThird(103, hold);
                b.Press(104, gap);
                assert(!b.ReleaseThird(104 + hold, hold));
                assert(b.Action(single) == CopyAction::FullCleanup);
            }
        }
    }
    std::puts("Copy burst tests passed (both modes, interval and long-press boundaries).");
}
