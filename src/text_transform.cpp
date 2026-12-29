#include "text_transform.h"

#include <unordered_map>

namespace triplecopy {
namespace {

struct Emitter {
    std::wstring& out;
    bool collapse;
    bool lastWasSpace = false;
    std::vector<std::size_t>* origins = nullptr;
    std::size_t origin = 0;

    void ch(wchar_t c) {
        if (collapse && c == L' ' && lastWasSpace) return;
        out.push_back(c);
        if (origins) origins->push_back(origin);
        lastWasSpace = (c == L' ');
    }

    void str(const wchar_t* s) {
        while (*s) ch(*s++);
    }
};

bool IsAccentChar(wchar_t c) {
    if (c == 0x00AA || c == 0x00BA) return true;
    if (c >= 0x00C0 && c <= 0x017F) return c != 0x00D7 && c != 0x00F7;
    return false;
}

bool IsFullwidthOrPunct(wchar_t c) {
    if (c == 0x00A0 || c == 0x00A1 || c == 0x00AB || c == 0x00BB || c == 0x00BF) return true;
    if (c >= 0x2010 && c <= 0x203A) return true;
    if (c == 0x2212) return true;
    if (c >= 0x3000 && c <= 0x3017) return true;
    if (c >= 0xFF01 && c <= 0xFF5E) return true;
    if (c >= 0xFFE0 && c <= 0xFFE5) return true;
    return false;
}

}  // namespace

std::wstring TransformTextMapped(const std::wstring& input, const TransformOptions& opts,
                                 const Replacements& replacements, std::vector<std::size_t>* origins) {
    std::wstring out;
    out.reserve(input.size());
    if (origins) origins->clear();
    Emitter e{out, opts.collapseSpaces, false, origins, 0};

    std::unordered_map<wchar_t, const std::wstring*> custom;
    if (opts.custom && !replacements.empty()) {
        custom.reserve(replacements.size());
        for (const auto& kv : replacements) custom[kv.first] = &kv.second;
    }

    for (size_t i = 0; i < input.size(); ++i) {
        const wchar_t c = input[i];
        e.origin = i;

        // UTF-8 BOM decoded as U+FEFF at the very start.
        if (i == 0 && c == 0xFEFF) continue;

        // Combining diacritical marks (decomposed accents): just drop them.
        if (c >= 0x0300 && c <= 0x036F) {
            if (opts.accents) continue;
            e.ch(c);
            continue;
        }

        // Custom mapping takes precedence over the built-in rules.
        if (!custom.empty()) {
            const auto it = custom.find(c);
            if (it != custom.end()) {
                e.str(it->second->c_str());
                continue;
            }
        }

        // Full-width ASCII variants: U+FF01..U+FF5E -> U+0021..U+007E.
        if (c >= 0xFF01 && c <= 0xFF5E) {
            e.ch(opts.fullwidth ? static_cast<wchar_t>(c - 0xFEE0) : c);
            continue;
        }

        // Leave characters belonging to a disabled rule untouched.
        if (!opts.accents && IsAccentChar(c)) {
            e.ch(c);
            continue;
        }
        if (!opts.fullwidth && IsFullwidthOrPunct(c)) {
            e.ch(c);
            continue;
        }

        switch (c) {
            // ---- Latin-1 Supplement: Portuguese / Spanish letters ----
            case 0x00A0: e.ch(L' '); break;               // no-break space
            case 0x00AA: e.ch(L'a'); break;               // feminine ordinal
            case 0x00BA: e.ch(L'o'); break;               // masculine ordinal
            case 0x00A1: e.ch(L'!'); break;               // inverted exclamation mark
            case 0x00BF: e.ch(L'?'); break;               // inverted question mark
            case 0x00AB: case 0x00BB: e.ch(L'"'); break;  // guillemets

            case 0x00C0: case 0x00C1: case 0x00C2: case 0x00C3:
            case 0x00C4: case 0x00C5: e.ch(L'A'); break;
            case 0x00E0: case 0x00E1: case 0x00E2: case 0x00E3:
            case 0x00E4: case 0x00E5: e.ch(L'a'); break;

            case 0x00C6: e.str(L"AE"); break;
            case 0x00E6: e.str(L"ae"); break;

            case 0x00C7: e.ch(L'C'); break;
            case 0x00E7: e.ch(L'c'); break;

            case 0x00C8: case 0x00C9: case 0x00CA: case 0x00CB: e.ch(L'E'); break;
            case 0x00E8: case 0x00E9: case 0x00EA: case 0x00EB: e.ch(L'e'); break;

            case 0x00CC: case 0x00CD: case 0x00CE: case 0x00CF: e.ch(L'I'); break;
            case 0x00EC: case 0x00ED: case 0x00EE: case 0x00EF: e.ch(L'i'); break;

            case 0x00D0: e.ch(L'D'); break;
            case 0x00F0: e.ch(L'd'); break;

            case 0x00D1: e.ch(L'N'); break;
            case 0x00F1: e.ch(L'n'); break;

            case 0x00D2: case 0x00D3: case 0x00D4: case 0x00D5:
            case 0x00D6: case 0x00D8: e.ch(L'O'); break;
            case 0x00F2: case 0x00F3: case 0x00F4: case 0x00F5:
            case 0x00F6: case 0x00F8: e.ch(L'o'); break;

            case 0x00D9: case 0x00DA: case 0x00DB: case 0x00DC: e.ch(L'U'); break;
            case 0x00F9: case 0x00FA: case 0x00FB: case 0x00FC: e.ch(L'u'); break;

            case 0x00DD: e.ch(L'Y'); break;
            case 0x00FD: case 0x00FF: e.ch(L'y'); break;

            case 0x00DE: e.str(L"TH"); break;
            case 0x00FE: e.str(L"th"); break;
            case 0x00DF: e.str(L"ss"); break;             // sharp s

            // ---- Latin Extended-A ----
            case 0x0100: case 0x0101: case 0x0102: case 0x0103:
            case 0x0104: case 0x0105: e.ch((c & 1) ? L'a' : L'A'); break;
            case 0x0106: case 0x0107: case 0x0108: case 0x0109:
            case 0x010A: case 0x010B: case 0x010C: case 0x010D:
                e.ch((c & 1) ? L'c' : L'C'); break;
            case 0x010E: case 0x010F: case 0x0110: case 0x0111:
                e.ch((c & 1) ? L'd' : L'D'); break;
            case 0x0112: case 0x0113: case 0x0114: case 0x0115:
            case 0x0116: case 0x0117: case 0x0118: case 0x0119:
            case 0x011A: case 0x011B: e.ch((c & 1) ? L'e' : L'E'); break;
            case 0x011C: case 0x011D: case 0x011E: case 0x011F:
            case 0x0120: case 0x0121: case 0x0122: case 0x0123:
                e.ch((c & 1) ? L'g' : L'G'); break;
            case 0x0124: case 0x0125: case 0x0126: case 0x0127:
                e.ch((c & 1) ? L'h' : L'H'); break;
            case 0x0128: case 0x0129: case 0x012A: case 0x012B:
            case 0x012C: case 0x012D: case 0x012E: case 0x012F:
                e.ch((c & 1) ? L'i' : L'I'); break;
            case 0x0130: e.ch(L'I'); break;               // dotted capital I
            case 0x0131: e.ch(L'i'); break;               // dotless i
            case 0x0132: e.str(L"IJ"); break;
            case 0x0133: e.str(L"ij"); break;
            case 0x0134: case 0x0135: e.ch((c & 1) ? L'j' : L'J'); break;
            case 0x0136: case 0x0137: e.ch((c & 1) ? L'k' : L'K'); break;
            case 0x0138: e.ch(L'k'); break;               // kra
            case 0x0139: case 0x013A: case 0x013B: case 0x013C:
            case 0x013D: case 0x013E: case 0x013F: case 0x0140:
            case 0x0141: case 0x0142: e.ch((c & 1) ? L'L' : L'l'); break;
            case 0x0143: case 0x0144: case 0x0145: case 0x0146:
            case 0x0147: case 0x0148: e.ch((c & 1) ? L'N' : L'n'); break;
            case 0x0149: e.ch(L'n'); break;               // preceded by apostrophe
            case 0x014A: case 0x014B: e.ch((c & 1) ? L'n' : L'N'); break;
            case 0x014C: case 0x014D: case 0x014E: case 0x014F:
            case 0x0150: case 0x0151: e.ch((c & 1) ? L'o' : L'O'); break;
            case 0x0152: e.str(L"OE"); break;
            case 0x0153: e.str(L"oe"); break;
            case 0x0154: case 0x0155: case 0x0156: case 0x0157:
            case 0x0158: case 0x0159: e.ch((c & 1) ? L'r' : L'R'); break;
            case 0x015A: case 0x015B: case 0x015C: case 0x015D:
            case 0x015E: case 0x015F: case 0x0160: case 0x0161:
                e.ch((c & 1) ? L's' : L'S'); break;
            case 0x0162: case 0x0163: case 0x0164: case 0x0165:
            case 0x0166: case 0x0167: e.ch((c & 1) ? L't' : L'T'); break;
            case 0x0168: case 0x0169: case 0x016A: case 0x016B:
            case 0x016C: case 0x016D: case 0x016E: case 0x016F:
            case 0x0170: case 0x0171: case 0x0172: case 0x0173:
                e.ch((c & 1) ? L'u' : L'U'); break;
            case 0x0174: case 0x0175: e.ch((c & 1) ? L'w' : L'W'); break;
            case 0x0176: case 0x0177: case 0x0178: e.ch((c & 1) ? L'y' : L'Y'); break;
            case 0x0179: case 0x017A: case 0x017B: case 0x017C:
            case 0x017D: case 0x017E: e.ch((c & 1) ? L'Z' : L'z'); break;
            case 0x017F: e.ch(L's'); break;

            // ---- Typographic punctuation ----
            case 0x2010: case 0x2011: case 0x2012: case 0x2013:
            case 0x2014: case 0x2015: case 0x2212: e.ch(L'-'); break;
            case 0x2018: case 0x2019: case 0x201A: case 0x201B:
            case 0x2032: case 0x2039: case 0x203A: e.ch(L'\''); break;
            case 0x201C: case 0x201D: case 0x201E: case 0x2033: e.ch(L'"'); break;
            case 0x2026: e.str(L"..."); break;

            // ---- CJK full-width punctuation ----
            case 0x3000: e.ch(L' '); break;
            case 0x3001: e.ch(L','); break;
            case 0x3002: e.ch(L'.'); break;
            case 0x3008: case 0x300A: e.ch(L'<'); break;
            case 0x3009: case 0x300B: e.ch(L'>'); break;
            case 0x300C: case 0x300D: e.ch(L'"'); break;
            case 0x300E: case 0x300F: e.ch(L'\''); break;
            case 0x3010: case 0x3016: e.ch(L'['); break;
            case 0x3011: case 0x3017: e.ch(L']'); break;
            case 0x3014: e.ch(L'('); break;
            case 0x3015: e.ch(L')'); break;

            // ---- Remaining full-width symbols ----
            case 0xFFE0: e.ch(0x00A2); break;             // cent
            case 0xFFE1: e.ch(0x00A3); break;             // pound
            case 0xFFE2: e.ch(0x00AC); break;             // not sign
            case 0xFFE3: e.ch(0x00AF); break;             // macron
            case 0xFFE4: e.ch(0x00A6); break;             // broken bar
            case 0xFFE5: e.ch(0x00A5); break;             // yen

            default:
                e.ch(c);
                break;
        }
    }

    if (opts.trimSpaces) {
        // Trim leading/trailing spaces on every line, keeping line breaks
        // (\r\n, \n or \r) intact.
        std::wstring trimmed;
        std::vector<std::size_t> trimmedOrigins;
        trimmed.reserve(out.size());
        const size_t n = out.size();
        size_t i = 0;
        while (i <= n) {
            size_t lineEnd = i;
            while (lineEnd < n && out[lineEnd] != L'\n' && out[lineEnd] != L'\r') ++lineEnd;
            size_t begin = i;
            while (begin < lineEnd && out[begin] == L' ') ++begin;
            size_t end = lineEnd;
            while (end > begin && out[end - 1] == L' ') --end;
            trimmed.append(out, begin, end - begin);
            if (origins) trimmedOrigins.insert(trimmedOrigins.end(), origins->begin() + begin, origins->begin() + end);
            if (lineEnd >= n) break;
            trimmed.push_back(out[lineEnd]);
            if (origins) trimmedOrigins.push_back((*origins)[lineEnd]);
            if (out[lineEnd] == L'\r' && lineEnd + 1 < n && out[lineEnd + 1] == L'\n') {
                trimmed.push_back(L'\n');
                if (origins) trimmedOrigins.push_back((*origins)[lineEnd + 1]);
                i = lineEnd + 2;
            } else {
                i = lineEnd + 1;
            }
            if (i >= n) break;
        }
        out.swap(trimmed);
        if (origins) origins->swap(trimmedOrigins);
    }

    return out;
}

std::wstring TransformText(const std::wstring& input, const TransformOptions& opts,
                           const Replacements& replacements) {
    return TransformTextMapped(input, opts, replacements, nullptr);
}

std::wstring TransformAlphanumeric(const std::wstring& input) {
    TransformOptions opts;
    opts.custom = false;
    opts.collapseSpaces = false;
    std::wstring out = TransformText(input, opts);
    std::size_t n = 0;
    for (wchar_t c : out) {
        if ((c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z') ||
            (c >= L'0' && c <= L'9')) {
            out[n++] = c;
        }
    }
    out.resize(n);
    return out;
}

}  // namespace triplecopy
