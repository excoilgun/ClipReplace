#pragma once

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace triplecopy {

// User-defined single-character replacements, applied before the built-in rules.
using Replacements = std::vector<std::pair<wchar_t, std::wstring>>;

// Which cleanup steps to apply. Defaults preserve the original full cleanup.
struct TransformOptions {
    bool accents = true;         // Latin accents / ligatures -> plain ASCII
    bool fullwidth = true;       // full-width characters & punctuation -> half-width
    bool collapseSpaces = true;  // runs of spaces -> a single space
    bool trimSpaces = false;     // strip leading / trailing spaces on each line
    bool custom = true;          // apply user-defined replacements
};

// Cleans copied text according to `opts`:
//   0. Custom replacements (optional), applied first
//   1. Portuguese / Spanish (and other Latin) accented letters -> plain ASCII letters
//   2. Full-width characters / punctuation -> half-width equivalents
//   3. Runs of spaces -> a single space (optional)
//   4. Leading / trailing spaces removed on each line (optional)
std::wstring TransformText(const std::wstring& input, const TransformOptions& opts,
                           const Replacements& replacements = {});

// Normalize full-width ASCII and Latin accents, then keep ASCII letters and
// digits only. Custom replacement rules are intentionally not applied.
std::wstring TransformAlphanumeric(const std::wstring& input);

// Optional source position for every output character, used to retain rich-text runs.
std::wstring TransformTextMapped(const std::wstring& input, const TransformOptions& opts,
                                 const Replacements& replacements,
                                 std::vector<std::size_t>* origins);

}  // namespace triplecopy
