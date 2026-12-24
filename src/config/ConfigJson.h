#pragma once
#include <cstddef>
#include <initializer_list>
#include <iosfwd>
#include <memory>
#include <string>

namespace logistics { class Graph; }

namespace logistics::config {
// A temporary tree for configuration files and UI requests. Children form a sibling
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
    bool is_object() const { return kind == Kind::Object; }
    std::size_t child_count() const noexcept;
    std::string string_or(const std::string& key, const std::string& fallback) const;
    double number_or(const std::string& key, double fallback) const;
    void check_keys(std::initializer_list<const char*> allowed, const std::string& context) const;
    void check_version() const;
    std::string string_field(const std::string& key, const std::string& context) const;
    double number_field(const std::string& key, const std::string& context) const;
};

Graph network_from_json(const JsonValue& root, bool require_course_size = false);
std::unique_ptr<JsonValue> read_json(std::istream& input);
}  // namespace logistics::config
