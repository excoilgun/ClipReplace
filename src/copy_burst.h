#pragma once

#include <cstdint>

namespace triplecopy {

enum class CopyAction { None, SingleCleanup, Bypass, FullCleanup, AlnumCleanup };

// A burst counts distinct key presses, not key-repeat events. A third press
// still upgrades an unfinished two-press bypass to the usual full cleanup.
struct CopyBurst {
    int count = 0;
    std::uint64_t lastTick = 0;
    std::uint64_t thirdTick = 0;
    std::uint64_t thirdReleasedTick = 0;
    bool thirdDown = false;
    bool longThird = false;

    bool Press(std::uint64_t now, unsigned interval) {
        const bool continued = count > 0 && now - lastTick <= interval;
        if (!continued) {
            Clear();
            count = 1;
        } else if (count < 3) {
            ++count;
            if (count == 3) {
                thirdDown = true;
                thirdTick = now;
            }
        }
        lastTick = now;
        return continued;
    }

    // Only the third distinct press qualifies; key repeat never calls Press.
    // The independent hold timer can promote it while the chord is still
    // down. Release also checks the deadline in case the timer was delayed.
    unsigned HoldRemaining(std::uint64_t now, unsigned holdMs) const {
        if (!thirdDown || longThird) return 0;
        const auto elapsed = now - thirdTick;
        return elapsed < holdMs ? holdMs - static_cast<unsigned>(elapsed) : 0;
    }

    bool PromoteThird(std::uint64_t now, unsigned holdMs) {
        if (!thirdDown || longThird || now - thirdTick < holdMs) return false;
        longThird = true;
        return true;
    }

    // Releasing C or the last Ctrl ends the hold; latch a qualifying hold
    // so delayed clipboard work cannot fall back to ordinary full cleanup.
    bool ReleaseThird(std::uint64_t now, unsigned holdMs) {
        if (!thirdDown) return false;
        longThird = longThird || now - thirdTick >= holdMs;
        thirdReleasedTick = now;
        thirdDown = false;
        return true;
    }

    CopyAction Action(bool singlePress) const {
        if (count >= 3) return longThird ? CopyAction::AlnumCleanup : CopyAction::FullCleanup;
        if (count == 2) return CopyAction::Bypass;
        if (count == 1 && singlePress) return CopyAction::SingleCleanup;
        return CopyAction::None;
    }

    unsigned SettleRemaining(std::uint64_t now, unsigned delay) const {
        const auto elapsed = now - lastTick;
        const unsigned normal = count > 0 && elapsed < delay
            ? delay - static_cast<unsigned>(elapsed) : 0;
        // A long hold may have caused many queued copy repeats in the source
        // application. Give those a short opportunity to settle after keyup.
        constexpr unsigned releaseSlackMs = 60;
        const auto sinceRelease = now - thirdReleasedTick;
        const unsigned afterHold = longThird && sinceRelease < releaseSlackMs
            ? releaseSlackMs - static_cast<unsigned>(sinceRelease) : 0;
        return normal > afterHold ? normal : afterHold;
    }

    void Clear() {
        count = 0;
        lastTick = thirdTick = thirdReleasedTick = 0;
        thirdDown = longThird = false;
    }
};

constexpr bool IsCleanup(CopyAction action) {
    return action == CopyAction::SingleCleanup || action == CopyAction::FullCleanup ||
           action == CopyAction::AlnumCleanup;
}

constexpr bool IsFullCleanup(CopyAction action) {
    return action == CopyAction::FullCleanup || action == CopyAction::AlnumCleanup;
}

}  // namespace triplecopy
