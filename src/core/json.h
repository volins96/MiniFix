// SPDX-License-Identifier: GPL-3.0-only
// Small JSON reader and writer. Enough for the settings and profile files.
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace mf {

class Json {
public:
    enum class Type { Null, Bool, Number, String, Array, Object };

    Json() = default;
    Json(bool v) : type_(Type::Bool), bool_(v) {}
    Json(int v) : type_(Type::Number), num_(v) {}
    Json(double v) : type_(Type::Number), num_(v) {}
    Json(const char* v) : type_(Type::String), str_(v) {}
    Json(std::string v) : type_(Type::String), str_(std::move(v)) {}
    static Json array() { Json j; j.type_ = Type::Array; return j; }
    static Json object() { Json j; j.type_ = Type::Object; return j; }

    Type type() const { return type_; }
    bool isObject() const { return type_ == Type::Object; }
    bool isArray() const { return type_ == Type::Array; }

    // Readers never fail: a missing or wrongly typed value gives the fallback.
    bool asBool(bool fallback) const { return type_ == Type::Bool ? bool_ : fallback; }
    double asNumber(double fallback) const { return type_ == Type::Number ? num_ : fallback; }
    std::string asString(const std::string& fallback = {}) const { return type_ == Type::String ? str_ : fallback; }
    const std::vector<Json>& items() const { return items_; }
    const Json& operator[](const char* key) const;

    void push(Json v) { items_.push_back(std::move(v)); }
    void set(const char* key, Json v) { members_.emplace_back(key, std::move(v)); }

    std::string dump() const;
    static bool parse(const std::string& text, Json& out);

private:
    void write(std::string& out, int indent) const;

    Type type_ = Type::Null;
    bool bool_ = false;
    double num_ = 0;
    std::string str_;
    std::vector<Json> items_;
    std::vector<std::pair<std::string, Json>> members_;
};

}  // namespace mf
