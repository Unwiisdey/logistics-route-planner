#pragma once
#include <initializer_list>
#include <iosfwd>
#include <memory>
#include <string>

namespace logistics::config {
// A temporary tree for the two configuration schemas. Children form a sibling
// chain in file order. Object lookup scans only the fields of that object.
struct JsonValue {
    enum class Kind { Object, Array, String, Number, Null, Boolean };
    Kind kind{Kind::Null};
    std::string name;
    std::string text;
    double number{0};
    std::unique_ptr<JsonValue> first, next;

    ~JsonValue();
    const JsonValue* find(const std::string& key) const;
    const JsonValue& at(const std::string& key) const;
    bool contains(const std::string& key) const { return find(key) != nullptr; }
    bool is_null() const { return kind == Kind::Null; }
    bool is_array() const { return kind == Kind::Array; }
    void check_keys(std::initializer_list<const char*> allowed, const std::string& context) const;
    void check_version() const;
    std::string string_field(const std::string& key, const std::string& context) const;
    double number_field(const std::string& key, const std::string& context) const;
};

std::unique_ptr<JsonValue> read_json(std::istream& input);
}  // namespace logistics::config
