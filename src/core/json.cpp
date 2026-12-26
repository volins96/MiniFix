// SPDX-License-Identifier: GPL-3.0-only
#include "json.h"

#include <cmath>
#include <cstdio>

namespace mf {

static const Json kNull;

const Json& Json::operator[](const char* key) const {
    for (const auto& m : members_)
        if (m.first == key) return m.second;
    return kNull;
}

static void writeString(std::string& out, const std::string& s) {
    out += '"';
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += static_cast<char>(c);
        } else if (c < 0x20) {
            char buf[8];
            std::snprintf(buf, sizeof buf, "\\u%04x", c);
            out += buf;
        } else {
            out += static_cast<char>(c);
        }
    }
    out += '"';
}

void Json::write(std::string& out, int indent) const {
    auto line = [&](int n) { out += '\n'; out.append(static_cast<size_t>(n) * 2, ' '); };
    switch (type_) {
        case Type::Null: out += "null"; break;
        case Type::Bool: out += bool_ ? "true" : "false"; break;
        case Type::Number: {
            char buf[40];
            if (std::floor(num_) == num_ && std::fabs(num_) < 1e15)
                std::snprintf(buf, sizeof buf, "%.0f", num_);
            else
                std::snprintf(buf, sizeof buf, "%.10g", num_);
            for (char* p = buf; *p; ++p)
                if (*p == ',') *p = '.';
            out += buf;
            break;
        }
        case Type::String: writeString(out, str_); break;
        case Type::Array:
            out += '[';
            for (size_t i = 0; i < items_.size(); ++i) {
                if (i) out += ',';
                line(indent + 1);
                items_[i].write(out, indent + 1);
            }
            if (!items_.empty()) line(indent);
            out += ']';
            break;
        case Type::Object:
            out += '{';
            for (size_t i = 0; i < members_.size(); ++i) {
                if (i) out += ',';
                line(indent + 1);
                writeString(out, members_[i].first);
                out += ": ";
                members_[i].second.write(out, indent + 1);
            }
            if (!members_.empty()) line(indent);
            out += '}';
            break;
    }
}

std::string Json::dump() const {
    std::string out;
    write(out, 0);
    out += '\n';
    return out;
}

namespace {

struct Parser {
    const std::string& s;
    size_t i = 0;
    int depth = 0;

    void space() {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t')) ++i;
    }
    bool word(const char* w) {
        size_t n = std::char_traits<char>::length(w);
        if (s.compare(i, n, w) != 0) return false;
        i += n;
        return true;
    }
    static void utf8(std::string& o, unsigned c) {
        if (c < 0x80) {
            o += static_cast<char>(c);
        } else if (c < 0x800) {
            o += static_cast<char>(0xC0 | c >> 6);
            o += static_cast<char>(0x80 | (c & 63));
        } else if (c < 0x10000) {
            o += static_cast<char>(0xE0 | c >> 12);
            o += static_cast<char>(0x80 | (c >> 6 & 63));
            o += static_cast<char>(0x80 | (c & 63));
        } else {
            o += static_cast<char>(0xF0 | c >> 18);
            o += static_cast<char>(0x80 | (c >> 12 & 63));
            o += static_cast<char>(0x80 | (c >> 6 & 63));
            o += static_cast<char>(0x80 | (c & 63));
        }
    }
    bool hex4(unsigned& v) {
        if (i + 4 > s.size()) return false;
        v = 0;
        for (int k = 0; k < 4; ++k) {
            char c = s[i++];
            v <<= 4;
            if (c >= '0' && c <= '9') v |= static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f') v |= static_cast<unsigned>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v |= static_cast<unsigned>(c - 'A' + 10);
            else return false;
        }
        return true;
    }
    bool string(std::string& o) {
        if (i >= s.size() || s[i] != '"') return false;
        ++i;
        while (i < s.size()) {
            char c = s[i++];
            if (c == '"') return true;
            if (c != '\\') {
                o += c;
                continue;
            }
            if (i >= s.size()) return false;
            c = s[i++];
            switch (c) {
                case 'n': o += '\n'; break;
                case 't': o += '\t'; break;
                case 'r': o += '\r'; break;
                case 'b': o += '\b'; break;
                case 'f': o += '\f'; break;
                case '"': case '\\': case '/': o += c; break;
                case 'u': {
                    unsigned a, b;
                    if (!hex4(a)) return false;
                    if (a >= 0xD800 && a < 0xDC00) {
                        if (!word("\\u") || !hex4(b) || b < 0xDC00 || b > 0xDFFF) return false;
                        a = 0x10000 + ((a - 0xD800) << 10) + (b - 0xDC00);
                    }
                    utf8(o, a);
                    break;
                }
                default: return false;
            }
        }
        return false;
    }
    bool number(double& v) {
        // Hand written so that the result does not depend on the C locale.
        size_t start = i;
        bool neg = i < s.size() && s[i] == '-';
        if (neg) ++i;
        bool digits = false;
        v = 0;
        auto digit = [&] { return i < s.size() && s[i] >= '0' && s[i] <= '9'; };
        for (; digit(); ++i, digits = true) v = v * 10 + (s[i] - '0');
        if (digits && i < s.size() && s[i] == '.') {
            ++i;
            double f = 0, scale = 1;
            for (; digit(); ++i, scale *= 10) f = f * 10 + (s[i] - '0');
            v += f / scale;
        }
        if (digits && i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
            ++i;
            bool eneg = i < s.size() && s[i] == '-';
            if (i < s.size() && (s[i] == '-' || s[i] == '+')) ++i;
            int e = 0;
            for (; digit(); ++i) e = e < 400 ? e * 10 + (s[i] - '0') : e;
            v *= std::pow(10.0, eneg ? -e : e);
        }
        if (neg) v = -v;
        return digits && i > start && std::isfinite(v);
    }
    bool value(Json& out) {
        if (++depth > 32) return false;
        space();
        if (i >= s.size()) return false;
        bool ok = false;
        char c = s[i];
        if (c == '{') {
            ++i;
            out = Json::object();
            space();
            if (i < s.size() && s[i] == '}') {
                ++i;
                ok = true;
            } else {
                for (;;) {
                    std::string key;
                    Json v;
                    space();
                    if (!string(key)) return false;
                    space();
                    if (i >= s.size() || s[i++] != ':') return false;
                    if (!value(v)) return false;
                    out.set(key.c_str(), std::move(v));
                    space();
                    if (i >= s.size()) return false;
                    if (s[i] == ',') { ++i; continue; }
                    ok = s[i++] == '}';
                    break;
                }
            }
        } else if (c == '[') {
            ++i;
            out = Json::array();
            space();
            if (i < s.size() && s[i] == ']') {
                ++i;
                ok = true;
            } else {
                for (;;) {
                    Json v;
                    if (!value(v)) return false;
                    out.push(std::move(v));
                    space();
                    if (i >= s.size()) return false;
                    if (s[i] == ',') { ++i; continue; }
                    ok = s[i++] == ']';
                    break;
                }
            }
        } else if (c == '"') {
            std::string v;
            ok = string(v);
            out = Json(std::move(v));
        } else if (word("true")) {
            out = Json(true);
            ok = true;
        } else if (word("false")) {
            out = Json(false);
            ok = true;
        } else if (word("null")) {
            out = Json();
            ok = true;
        } else {
            double v;
            ok = number(v);
            if (ok) out = Json(v);
        }
        --depth;
        return ok;
    }
};

}  // namespace

bool Json::parse(const std::string& text, Json& out) {
    Parser p{text};
    if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) p.i = 3;
    if (!p.value(out)) return false;
    p.space();
    return p.i == text.size();
}

}  // namespace mf
