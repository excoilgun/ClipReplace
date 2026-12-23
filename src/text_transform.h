#pragma once

#include <string>
#include <utility>
#include <vector>

namespace triplecopy {

// User-defined single-character replacements, applied before the built-in rules.
using Replacements = std::vector<std::pair<wchar_t, std::wstring>>;

// Cleans copied text:
//   0. Custom replacements (optional), applied first
//   1. Portuguese / Spanish (and other Latin) accented letters -> plain ASCII letters
//   2. Full-width characters / punctuation -> half-width equivalents
//   3. Runs of spaces -> a single space (optional)
//   4. Leading / trailing spaces removed on each line (optional)
std::wstring TransformText(const std::wstring& input, bool collapseSpaces, bool trimSpaces,
                           const Replacements& replacements = {});

}  // namespace triplecopy
