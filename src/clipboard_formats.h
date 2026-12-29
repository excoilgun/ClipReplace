#pragma once

namespace triplecopy {

// Standard transferable Windows text formats; CF_LOCALE describes CF_TEXT.
// Every other format can carry document structure, styling, images, objects,
// file references, or application/private metadata. Never discard it.
constexpr bool IsClipboardTextFormat(unsigned format) {
    return format == 1 || format == 7 || format == 13;
}

struct ClipboardFormatScan {
    bool hasText = false;
    bool hasOther = false;

    constexpr void Add(unsigned format) {
        if (IsClipboardTextFormat(format)) hasText = true;
        else if (format != 16) hasOther = true;
    }

    constexpr bool CanRewrite() const { return hasText && !hasOther; }
};

}  // namespace triplecopy
