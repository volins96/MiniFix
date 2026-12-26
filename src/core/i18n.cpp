// SPDX-License-Identifier: GPL-3.0-only
#include "i18n.h"

#include <cmath>
#include <cstdio>

namespace mf {

static const char* const kTexts[][4] = {
#define X(name, en, tr, es, ru) {en, tr, es, ru},
#include "strings.inc"
#undef X
};

const char* text(Str id, Lang lang) {
    int l = static_cast<int>(lang);
    if (l < 0 || l >= static_cast<int>(Lang::Count)) l = 0;
    return kTexts[static_cast<int>(id)][l];
}

std::string formatNumber(double value, int decimals, Lang lang) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.*f", decimals, value);
    std::string s = buf;
    if (decimals > 0) {
        while (!s.empty() && s.back() == '0') s.pop_back();
        if (!s.empty() && (s.back() == '.' || s.back() == ',')) s.pop_back();
    }
    for (char& c : s)
        if (c == '.' || c == ',') c = lang == Lang::English ? '.' : ',';
    return s;
}

bool parseNumber(const std::string& in, double& out) {
    double whole = 0, scale = 0;
    bool digits = false;
    for (char c : in) {
        if (c >= '0' && c <= '9') {
            digits = true;
            if (scale > 0) {
                whole += (c - '0') * scale;
                scale /= 10;
            } else {
                whole = whole * 10 + (c - '0');
            }
        } else if ((c == '.' || c == ',') && scale == 0) {
            scale = 0.1;
        } else if (c != ' ') {
            return false;
        }
    }
    if (digits) out = whole;
    return digits;
}

std::string formatClock(double seconds) {
    long long t = seconds > 0 ? static_cast<long long>(std::floor(seconds)) : 0;
    char buf[48];
    if (t >= 3600)
        std::snprintf(buf, sizeof buf, "%lld:%02lld:%02lld", t / 3600, t / 60 % 60, t % 60);
    else
        std::snprintf(buf, sizeof buf, "%02lld:%02lld", t / 60, t % 60);
    return buf;
}

std::string fill(std::string text, const std::string& value) {
    size_t i = text.find("%s");
    return i == std::string::npos ? text : text.replace(i, 2, value);
}

}  // namespace mf
