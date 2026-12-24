#pragma once
#include "ConfigJson.h"
#include <cstddef>
#include <initializer_list>
#include <string>

namespace logistics::ui {
// Write-only responses. Only the parser can supply an already validated number token.
class Json {
public:
    struct Field;
    Json(std::nullptr_t = nullptr) : text_("null") {}
    Json(bool value) : text_(value ? "true" : "false") {}
    Json(int value) : text_(std::to_string(value)) {}
    Json(std::size_t value) : text_(std::to_string(value)) {}
    Json(double value);
    Json(const std::string& value);
    Json(const char* value) : Json(std::string(value)) {}
    Json(std::initializer_list<Field> fields);
    static Json array();
    static Json encode(const config::JsonValue& parsed);
    void add(const std::string& name, const Json& value);
    void push_back(const Json& value);
    void extend(const Json& array);
    bool empty() const noexcept { return text_ == "[]"; }
    const std::string& dump() const noexcept { return text_; }
private:
    std::string text_;
};

struct Json::Field {
    std::string name;
    Json value;
};
}  // namespace logistics::ui
