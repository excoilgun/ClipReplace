#include "../src/text_transform.h"
#include <cstdio>
#include <string>

using triplecopy::TransformText;

static int failures = 0;

static std::string toUtf8(const std::wstring& w) {
    std::string s;
    for (wchar_t wc : w) {
        unsigned cp = (unsigned)wc;
        if (cp < 0x80) s.push_back((char)cp);
        else if (cp < 0x800) {
            s.push_back((char)(0xC0 | (cp >> 6)));
            s.push_back((char)(0x80 | (cp & 0x3F)));
        } else {
            s.push_back((char)(0xE0 | (cp >> 12)));
            s.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
            s.push_back((char)(0x80 | (cp & 0x3F)));
        }
    }
    return s;
}

static void check(const char* name, const std::wstring& in, const std::wstring& expect,
                  bool collapse = true, bool trim = false) {
    triplecopy::TransformOptions opts;
    opts.collapseSpaces = collapse;
    opts.trimSpaces = trim;
    std::wstring got = TransformText(in, opts);
    if (got != expect) {
        ++failures;
        std::printf("FAIL %s\n  in     : %s\n  got    : %s\n  expect : %s\n", name,
                    toUtf8(in).c_str(), toUtf8(got).c_str(), toUtf8(expect).c_str());
    } else {
        std::printf("ok   %s\n", name);
    }
}

int main() {
    {
        using triplecopy::TransformAlphanumeric;
        const std::pair<std::wstring, std::wstring> cases[] = {
            {L" IM 28190/26-ABC_12.3\r\n!?", L"IM2819026ABC123"},
            {L"ＡＢＣ１２３  é Ç ß 中文 😀", L"ABC123eCss"},
            {L"MX-12 / $ € . , \t\n", L"MX12"},
            {L"中文\n — \t 😀", L""},
            {L"aBc0123456789XYZ", L"aBc0123456789XYZ"},
            {L"", L""}
        };
        for (const auto& c : cases) {
            const auto got = TransformAlphanumeric(c.first);
            if (got != c.second) {
                ++failures;
                std::printf("FAIL alphanumeric: %s vs %s\n", toUtf8(got).c_str(), toUtf8(c.second).c_str());
            }
        }
        // Exhaustive output alphabet across BMP characters, including
        // surrogate code units for Windows wchar_t.
        std::wstring all;
        for (unsigned c = 1; c <= 0xffff; ++c) all.push_back(static_cast<wchar_t>(c));
        for (wchar_t c : TransformAlphanumeric(all)) {
            if (!((c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z') ||
                  (c >= L'0' && c <= L'9'))) ++failures;
        }
    }

    check("portuguese", L"Olá, você está bem? Ação, coração, pão, mãe, português, não!",
          L"Ola, voce esta bem? Acao, coracao, pao, mae, portugues, nao!");
    check("spanish", L"¡Hola! ¿Qué tal? Niño, pingüino, España, árbol, camión, Perú.",
          L"!Hola! ?Que tal? Nino, pinguino, Espana, arbol, camion, Peru.");
    check("uppercase", L"ÁÉÍÓÚÜÑÇÃÕ ÀÈÌÒÙ ÂÊÎÔÛ ÄËÏÖÜ",
          L"AEIOUUNCAO AEIOU AEIOU AEIOU");
    check("ligatures", L"ß Æ æ Œ œ Ø ø Þ þ Ð ð Ł ł",
          L"ss AE ae OE oe O o TH th D d L l");
    check("ordinals", L"1ª 2º", L"1a 2o");
    check("decomposed", L"a\u0301e\u0302n\u0303c\u0327", L"aenc");
    check("fullwidth", L"ＡＢＣ１２３！？，．；：（）【】《》「」『』　",
          L"ABC123!?,.;:()[]<>\"\"'' ");
    check("cjk-punct", L"你好，世界。测试、括号（内容）【方括号】《书名》",
          L"你好,世界.测试,括号(内容)[方括号]<书名>");
    check("typographic", L"“Hello” ‘x’ — ok… «a»", L"\"Hello\" 'x' - ok... \"a\"");
    check("spaces", L"a    b\u3000\u3000 c   d", L"a b c d");
    check("nbsp", L"a\u00A0\u00A0b", L"a b");
    check("spaces-keep", L"  a   b  ", L" a b ", true, false);
    check("spaces-trim", L"  a   b  ", L"a b", true, true);
    check("no-collapse", L"a   b", L"a   b", false, false);
    check("newlines", L"a  \n  b", L"a \n b");
    check("empty", L"", L"");
    check("spaces-only", L"     ", L" ", true, false);
    check("spaces-only-trim", L"     ", L"", true, true);
    check("newlines-trim", L"  a  \n  b  ", L"a\nb", true, true);
    check("newlines-trim-crlf", L"1811F026PE45148C2  \r\n  1811F026PE45128C2 ",
          L"1811F026PE45148C2\r\n1811F026PE45128C2", true, true);
    check("newlines-trim-blank-lines", L"a  \n\n  b  \n", L"a\n\nb\n", true, true);
    check("newlines-trim-no-collapse", L"  a   b  \n c ", L"a   b\nc", false, true);
    check("newlines-trim-cr", L" a \r b ", L"a\rb", true, true);
    check("emoji", L"\U0001F600  hi", L"\U0001F600 hi");
    check("bom", L"\uFEFFOlá", L"Ola");
    check("mixed", L"  Ｈｅｌｌｏ，　　você   está   bem？！  ", L"Hello, voce esta bem?!", true, true);
    check("latin-ext-a", L"Łódź Ńół Źrebię Ąę", L"Lodz Nol Zrebie Ae");
    check("idempotent", L"Hello, voce esta bem?!", L"Hello, voce esta bem?!");
    check("yen", L"￥100 ￡5 ￠2", L"¥100 £5 ¢2");
    check("quotes-cjk", L"「测试」『测试』", L"\"测试\"'测试'");
    check("fractions/other-letters", L"Ĳsselmeer ĳ Ǆ", L"IJsselmeer ij Ǆ");

    // custom replacements
    {
        triplecopy::Replacements r{{L'€', L"EUR"}, {L'→', L"->"}, {L'×', L""}, {L'á', L"AA"}};
        triplecopy::TransformOptions opts;
        opts.collapseSpaces = true;
        const std::wstring got = TransformText(L"€5 → ok × 2  á  b", opts, r);
        const std::wstring expect = L"EUR5 -> ok 2 AA b";
        if (got != expect) {
            ++failures;
            std::printf("FAIL custom\n  got    : %s\n  expect : %s\n", toUtf8(got).c_str(), toUtf8(expect).c_str());
        } else {
            std::printf("ok   custom\n");
        }
    }
    {
        triplecopy::Replacements r{{L'X', L"a   b"}};
        triplecopy::TransformOptions opts;
        opts.collapseSpaces = true;
        const std::wstring got = TransformText(L"X", opts, r);
        const std::wstring expect = L"a b";
        if (got != expect) {
            ++failures;
            std::printf("FAIL custom-collapse\n  got    : %s\n  expect : %s\n", toUtf8(got).c_str(), toUtf8(expect).c_str());
        } else {
            std::printf("ok   custom-collapse\n");
        }
    }

    // selective cleanup steps
    {
        auto run = [&](const char* name, const std::wstring& in, const std::wstring& expect,
                       triplecopy::TransformOptions opts,
                       const triplecopy::Replacements& r = {}) {
            const std::wstring got = TransformText(in, opts, r);
            if (got != expect) {
                ++failures;
                std::printf("FAIL %s\n  got    : %s\n  expect : %s\n", name,
                            toUtf8(got).c_str(), toUtf8(expect).c_str());
            } else {
                std::printf("ok   %s\n", name);
            }
        };

        triplecopy::TransformOptions trimOnly;
        trimOnly.accents = false;
        trimOnly.fullwidth = false;
        trimOnly.collapseSpaces = false;
        trimOnly.trimSpaces = true;
        trimOnly.custom = false;
        run("only-trim", L"  Olá  \n  ＡＢ  ", L"Olá\nＡＢ", trimOnly);

        triplecopy::TransformOptions accentsOnly;
        accentsOnly.fullwidth = false;
        accentsOnly.collapseSpaces = false;
        accentsOnly.trimSpaces = false;
        accentsOnly.custom = false;
        run("only-accents", L"  Olá ＡＢ  ", L"  Ola ＡＢ  ", accentsOnly);

        triplecopy::TransformOptions fullwidthOnly;
        fullwidthOnly.accents = false;
        fullwidthOnly.collapseSpaces = false;
        fullwidthOnly.trimSpaces = false;
        fullwidthOnly.custom = false;
        run("only-fullwidth", L"Olá ＡＢ　！", L"Olá AB !", fullwidthOnly);

        triplecopy::TransformOptions allOff;
        allOff.accents = false;
        allOff.fullwidth = false;
        allOff.collapseSpaces = false;
        allOff.trimSpaces = false;
        allOff.custom = false;
        run("all-off", L"  Olá   全角  ", L"  Olá   全角  ", allOff);

        triplecopy::TransformOptions noCustom;
        noCustom.collapseSpaces = false;
        noCustom.custom = false;
        const triplecopy::Replacements reps{{L'€', L"EUR"}};
        run("custom-off", L"€5", L"€5", noCustom, reps);
        triplecopy::TransformOptions withCustom;
        withCustom.collapseSpaces = false;
        run("custom-on", L"€5", L"EUR5", withCustom, reps);
    }

    std::printf(failures ? "\n%d FAILURE(S)\n" : "\nALL PASSED\n", failures);
    return failures ? 1 : 0;
}
