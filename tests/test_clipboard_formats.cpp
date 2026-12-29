#include "../src/clipboard_formats.h"
#include "../src/copy_burst.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

using triplecopy::ClipboardFormatScan;
using triplecopy::CopyAction;
using triplecopy::CopyBurst;
using triplecopy::IsCleanup;

static bool canRewrite(std::initializer_list<unsigned> formats) {
    ClipboardFormatScan scan;
    for (auto fmt : formats) scan.Add(fmt);
    return scan.CanRewrite();
}

int main() {
    assert(canRewrite({13}));
    assert(canRewrite({1, 7, 13, 16}));
    assert(canRewrite({16, 1}));
    assert(canRewrite({7}));
    assert(!canRewrite({}));
    assert(!canRewrite({16}));
    // Standard bitmap, DIB, metafile, file-drop, enhanced metafile and DIBV5,
    // as well as registered CF_HTML, RTF, Excel BIFF/OOXML and private formats.
    for (const unsigned rich : {2u, 3u, 8u, 14u, 15u, 17u, 0xC000u, 0xC001u, 0xC002u, 0x0200u}) {
        assert(!canRewrite({rich}));
        assert(!canRewrite({13, rich, 16}));
        assert(!canRewrite({rich, 1, 7, 13, 16}));
        for (const bool single : {false, true}) {
            CopyBurst burst;
            for (unsigned presses = 1; presses <= 4; ++presses) {
                burst.Press(100 * presses, 230);
                const auto action = burst.Action(single);
                assert(!(IsCleanup(action) && canRewrite({13, rich})));
                if (presses == 2) assert(action == CopyAction::Bypass);
                if (presses >= 3) assert(action == CopyAction::FullCleanup);
            }
        }
    }
    std::puts("Clipboard format protection tests passed.");
}
