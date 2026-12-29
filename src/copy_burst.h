#pragma once

#include <cstdint>

namespace triplecopy {

enum class CopyAction { None, SingleCleanup, Bypass, FullCleanup };

// A burst counts distinct key presses, not key-repeat events. A third press
// still upgrades an unfinished two-press bypass to the usual full cleanup.
struct CopyBurst {
    int count = 0;
    std::uint64_t lastTick = 0;

    bool Press(std::uint64_t now, unsigned interval) {
        const bool continued = count > 0 && now - lastTick <= interval;
        if (!continued) count = 1;
        else if (count < 3) ++count;
        lastTick = now;
        return continued;
    }

    CopyAction Action(bool singlePress) const {
        if (count >= 3) return CopyAction::FullCleanup;
        if (count == 2) return CopyAction::Bypass;
        if (count == 1 && singlePress) return CopyAction::SingleCleanup;
        return CopyAction::None;
    }

    unsigned SettleRemaining(std::uint64_t now, unsigned delay) const {
        const auto elapsed = now - lastTick;
        return count > 0 && elapsed < delay ? delay - static_cast<unsigned>(elapsed) : 0;
    }

    void Clear() { count = 0; }
};

constexpr bool IsCleanup(CopyAction action) {
    return action == CopyAction::SingleCleanup || action == CopyAction::FullCleanup;
}

}  // namespace triplecopy
