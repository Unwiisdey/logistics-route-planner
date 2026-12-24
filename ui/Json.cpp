#include "Json.h"
#include <charconv>
#include <cmath>
#include <stdexcept>

namespace logistics::ui {
namespace {
void quote(std::string& out, const std::string& value) {
    constexpr char digits[] = "0123456789abcdef";
    out += '"';
    for (unsigned char ch : value) {
        if (ch == '"' || ch == '\\') { out += '\\'; }
        if (ch < 32) {
            out += "\\u00";
            out += digits[ch >> 4];
            out += digits[ch & 15];
        } else {
            out += static_cast<char>(ch);
        }
    }
    out += '"';
}
}  // namespace

Json::Json(double value) {
    if (!std::isfinite(value)) { throw std::invalid_argument("non-finite response number"); }
    char buffer[64];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
    if (result.ec != std::errc{}) { throw std::runtime_error("cannot encode response number"); }
    text_.assign(buffer, result.ptr);
}

Json::Json(const std::string& value) { quote(text_, value); }

Json::Json(std::initializer_list<Field> fields) : text_("{}") {
    for (const auto& field : fields) { add(field.name, field.value); }
}

Json Json::array() {
    Json result;
    result.text_ = "[]";
    return result;
}

void Json::add(const std::string& name, const Json& value) {
    if (text_.front() != '{') { throw std::logic_error("expected response object"); }
    text_.pop_back();
    if (text_.size() > 1) { text_ += ','; }
    quote(text_, name);
    text_ += ':';
    text_ += value.text_;
    text_ += '}';
}

void Json::push_back(const Json& value) {
    if (text_.front() != '[') { throw std::logic_error("expected response array"); }
    text_.pop_back();
    if (text_.size() > 1) { text_ += ','; }
    text_ += value.text_;
    text_ += ']';
}

void Json::extend(const Json& array) {
    if (text_.front() != '[' || array.text_.front() != '[') { throw std::logic_error("expected response arrays"); }
    if (array.empty()) { return; }
    text_.pop_back();
    if (text_.size() > 1) { text_ += ','; }
    text_.append(array.text_, 1, array.text_.size() - 1);
}

// Return an editor draft exactly as submitted, including omitted optional fields.
Json Json::encode(const config::JsonValue& parsed) {
    using Kind = config::JsonValue::Kind;
    if (parsed.kind == Kind::String) { return Json(parsed.text); }
    if (parsed.kind == Kind::Null) { return nullptr; }
    Json result;
    if (parsed.kind == Kind::Number || parsed.kind == Kind::Boolean) {
        result.text_ = parsed.text;
        return result;
    }
    result.text_ = parsed.is_array() ? "[]" : "{}";
    for (auto* item = parsed.first.get(); item; item = item->next.get()) {
        if (parsed.is_array()) { result.push_back(encode(*item)); }
        else { result.add(item->name, encode(*item)); }
    }
    return result;
}
}  // namespace logistics::ui
