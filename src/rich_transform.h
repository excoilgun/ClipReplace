#pragma once
#include "text_transform.h"
#include <string>

namespace triplecopy {
// Verify both representations of an Excel copy, independently of cell text.
bool IsSingleExcelCellHtml(const std::string& input);
bool IsSingleExcelCellText(const std::wstring& input);
// Extract one verified logical cell; allow only span-covered blank TSV fields.
bool ExtractSingleExcelCellText(const std::string& html, const std::wstring& text,
                                std::wstring& cellText);
// Return false for unsupported or malformed data; callers must leave it intact.
bool RewriteHtmlClipboard(const std::string& input, const TransformOptions& opts,
                          const Replacements& replacements, std::string& output);
bool RewriteRtfClipboard(const std::string& input, const TransformOptions& opts,
                         const Replacements& replacements, std::string& output);
}  // namespace triplecopy
