// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <string>

namespace mf {

enum class Lang { English, Turkish, Spanish, Russian, Count };

enum class Str {
#define X(name, en, tr, es, ru) name,
#include "strings.inc"
#undef X
    Count
};

// UTF-8 text of an interface string in the given language.
const char* text(Str id, Lang lang);

// Number with at most `decimals` digits, using the decimal mark of the language.
std::string formatNumber(double value, int decimals, Lang lang);
// Accepts both "12.5" and "12,5". Returns false when the text is not a number.
bool parseNumber(const std::string& text, double& out);
// 65 -> "01:05", 3700 -> "1:01:40"
std::string formatClock(double seconds);

// Puts the value in the place of "%s".
std::string fill(std::string text, const std::string& value);

}  // namespace mf
