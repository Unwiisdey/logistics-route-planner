#include "ConfigJson.h"
#include "logistics/config/ConfigLoader.h"
#include "logistics/structures/IdIndex.h"
#include <charconv>
#include <cmath>
#include <istream>
#include <utility>

namespace logistics::config {
JsonValue::~JsonValue() {
    // Destroy long arrays iteratively. Recursion depends only on nesting depth.
    while (next) {
        auto sibling = std::move(next);
        next = std::move(sibling->next);
    }
}

const JsonValue* JsonValue::find(const std::string& key) const {
    if (kind != Kind::Object) { throw ConfigError("expected object"); }
    for (auto* field = first.get(); field; field = field->next.get()) {
        if (field->name == key) { return field; }
    }
    return nullptr;
}

const JsonValue& JsonValue::at(const std::string& key) const {
    const auto* value = find(key);
    if (!value) { throw ConfigError("missing field '" + key + "'"); }
    return *value;
}

std::size_t JsonValue::child_count() const noexcept {
    std::size_t count = 0;
    for (auto* item = first.get(); item; item = item->next.get()) { ++count; }
    return count;
}

std::string JsonValue::string_or(const std::string& key, const std::string& fallback) const {
    return contains(key) ? string_field(key, "request") : fallback;
}

double JsonValue::number_or(const std::string& key, double fallback) const {
    return contains(key) ? number_field(key, "request") : fallback;
}

void JsonValue::check_keys(std::initializer_list<const char*> allowed, const std::string& context) const {
    if (kind != Kind::Object) { throw ConfigError(context + ": expected object"); }
    for (auto* item = first.get(); item; item = item->next.get()) {
        bool known = false;
        for (const auto* key : allowed) {
            if (item->name == key) { known = true; break; }
        }
        if (!known) { throw ConfigError(context + ": unknown field '" + item->name + "'"); }
    }
}

void JsonValue::check_version() const {
    const auto& version = at("schema_version");
    if (version.kind != Kind::Number || version.text != "1") { throw ConfigError("schema_version must be integer 1"); }
}

std::string JsonValue::string_field(const std::string& key, const std::string& context) const {
    const auto* value = find(key);
    if (!value || value->kind != Kind::String) { throw ConfigError(context + "." + key + ": expected a string"); }
    return value->text;
}

double JsonValue::number_field(const std::string& key, const std::string& context) const {
    const auto* value = find(key);
    if (!value || value->kind != Kind::Number) { throw ConfigError(context + "." + key + ": expected a number"); }
    return value->number;
}

namespace {
class Reader {
public:
    explicit Reader(std::istream& input) : input_(input) {}
    std::unique_ptr<JsonValue> read() {
        if (take(0xef)) { expect(0xbb); expect(0xbf); } // optional UTF-8 BOM
        auto root = std::make_unique<JsonValue>();
        value(*root, 0);
        space();
        if (peek() != std::char_traits<char>::eof()) { fail("trailing content"); }
        if (input_.bad()) { fail("input error"); }
        return root;
    }

private:
    std::istream& input_;
    std::size_t offset_{0};

    [[noreturn]] void fail(const std::string& reason) const {
        throw ConfigError("invalid JSON at byte " + std::to_string(offset_) + ": " + reason);
    }
    int peek() { return input_.peek(); }
    int get() {
        const int c = input_.get();
        if (c == std::char_traits<char>::eof()) { fail("unexpected end of input"); }
        ++offset_;
        return c;
    }
    bool take(int c) {
        if (peek() != c) { return false; }
        get();
        return true;
    }
    void expect(int c) { if (!take(c)) { fail("unexpected character"); } }
    void space() {
        for (;;) {
            const auto c = peek();
            if (c != ' ' && c != '\t' && c != '\n' && c != '\r') { return; }
            get();
        }
    }
    unsigned hex4() {
        unsigned code = 0;
        for (int i = 0; i < 4; ++i) {
            const int c = get();
            code *= 16;
            if (c >= '0' && c <= '9') { code += c - '0'; }
            else if (c >= 'a' && c <= 'f') { code += c - 'a' + 10; }
            else if (c >= 'A' && c <= 'F') { code += c - 'A' + 10; }
            else { fail("invalid Unicode escape"); }
        }
        return code;
    }
    unsigned unicode_escape() {
        const auto high = hex4();
        if (high < 0xd800 || high > 0xdfff) { return high; }
        if (high >= 0xdc00) { fail("unpaired low surrogate"); }
        expect('\\'); expect('u');
        const auto low = hex4();
        if (low < 0xdc00 || low > 0xdfff) { fail("invalid surrogate pair"); }
        return 0x10000 + (high - 0xd800) * 1024 + low - 0xdc00;
    }
    static void append_utf8(std::string& out, unsigned code) {
        if (code < 0x80) { out += static_cast<char>(code); return; }
        if (code < 0x800) { out += static_cast<char>(0xc0 | (code >> 6)); }
        else {
            if (code < 0x10000) { out += static_cast<char>(0xe0 | (code >> 12)); }
            else {
                out += static_cast<char>(0xf0 | (code >> 18));
                out += static_cast<char>(0x80 | ((code >> 12) & 63));
            }
            out += static_cast<char>(0x80 | ((code >> 6) & 63));
        }
        out += static_cast<char>(0x80 | (code & 63));
    }
    void raw_utf8(std::string& out, int lead) {
        if (lead < 0xc2 || lead > 0xf4) { fail("invalid UTF-8"); }
        const int extra = lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : 3;
        unsigned code = lead & (0x3f >> extra);
        for (int i = 0; i < extra; ++i) {
            const auto c = get();
            if ((c & 0xc0) != 0x80) { fail("invalid UTF-8 continuation"); }
            code = (code << 6) | (c & 63);
        }
        if ((extra == 2 && code < 0x800) || (extra == 3 && code < 0x10000) ||
            (code >= 0xd800 && code <= 0xdfff) || code > 0x10ffff) { fail("invalid UTF-8 scalar"); }
        append_utf8(out, code);
    }
    std::string string() {
        expect('"');
        std::string out;
        for (;;) {
            const int c = get();
            if (c == '"') { return out; }
            if (c < 32) { fail("control character in string"); }
            if (c >= 128) { raw_utf8(out, c); continue; }
            if (c != '\\') { out += static_cast<char>(c); continue; }
            const auto escape = get();
            switch (escape) {
            case '"': case '\\': case '/': out += static_cast<char>(escape); break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': append_utf8(out, unicode_escape()); break;
            default: fail("invalid escape");
            }
        }
    }
    void digits(std::string& text) {
        const auto begin = text.size();
        while (peek() >= '0' && peek() <= '9') { text += static_cast<char>(get()); }
        if (text.size() == begin) { fail("expected digits"); }
    }
    void number(JsonValue& result) {
        auto& text = result.text;
        if (take('-')) { text += '-'; }
        if (take('0')) { text += '0'; } else { digits(text); }
        if (take('.')) { text += '.'; digits(text); }
        if (take('e') || take('E')) {
            text += 'e';
            if (peek() == '+' || peek() == '-') { text += static_cast<char>(get()); }
            digits(text);
        }
        const auto end = text.data() + text.size();
        const auto parsed = std::from_chars(text.data(), end, result.number);
        if (parsed.ec != std::errc{} || parsed.ptr != end || !std::isfinite(result.number)) {
            fail("number outside supported range");
        }
        result.kind = JsonValue::Kind::Number;
    }
    void value(JsonValue& result, unsigned depth) {
        if (depth > 16) { fail("configuration nested too deeply"); }
        space();
        using Kind = JsonValue::Kind;
        const int c = peek();
        if (c == '"') { result.kind = Kind::String; result.text = string(); return; }
        if (c == '-' || (c >= '0' && c <= '9')) { number(result); return; }
        if (c == 'n' || c == 't' || c == 'f') {
            const char* word = c == 'n' ? "null" : c == 't' ? "true" : "false";
            result.text = word;
            while (*word) { expect(*word++); }
            result.kind = c == 'n' ? Kind::Null : Kind::Boolean;
            return;
        }
        if (c != '{' && c != '[') { fail("expected a value"); }
        const bool object = get() == '{';
        const int closing = object ? '}' : ']';
        result.kind = object ? Kind::Object : Kind::Array;
        space();
        if (take(closing)) { return; }
        structures::IdIndex keys;
        auto* slot = &result.first;
        for (;;) {
            auto child = std::make_unique<JsonValue>();
            if (object) {
                space();
                child->name = string();
                if (!keys.insert(child->name, keys.size())) { fail("duplicate JSON key: " + child->name); }
                space();
                expect(':');
            }
            value(*child, depth + 1);
            *slot = std::move(child);
            slot = &(*slot)->next;
            space();
            if (take(closing)) { return; }
            expect(',');
        }
    }
};
}  // namespace

std::unique_ptr<JsonValue> read_json(std::istream& input) {
    return Reader(input).read();
}
}  // namespace logistics::config
