#pragma once

// JSON mínimo com árvore, para o motor de letras (src/lyrics). Sem Qt nem Android:
// o mesmo código lê respostas de provedores e serializa resultados no Windows e no JNI.
// Limites: profundidade 64, entrada até o tamanho que o chamador já limitou (256 KiB/1 MiB).

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tonal::lyrics::json {

struct Value;
using Array = std::vector<Value>;
using Object = std::vector<std::pair<std::string, Value>>;

struct Value {
    enum class Type { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool boolean = false;
    double number = 0;
    std::string text;
    std::shared_ptr<json::Array> items;
    std::shared_ptr<json::Object> fields;

    static Value null() { return {}; }
    static Value of(bool b) { Value v; v.type = Type::Bool; v.boolean = b; return v; }
    static Value of(double n) { Value v; v.type = Type::Number; v.number = n; return v; }
    static Value of(int n) { return of(static_cast<double>(n)); }
    static Value of(std::int64_t n) { return of(static_cast<double>(n)); }
    static Value of(std::string s) { Value v; v.type = Type::String; v.text = std::move(s); return v; }
    static Value of(const char *s) { return of(std::string(s)); }
    static Value array() { Value v; v.type = Type::Array; v.items = std::make_shared<json::Array>(); return v; }
    static Value object() { Value v; v.type = Type::Object; v.fields = std::make_shared<json::Object>(); return v; }

    bool isNull() const { return type == Type::Null; }
    bool isString() const { return type == Type::String; }
    bool isNumber() const { return type == Type::Number; }
    bool isBool() const { return type == Type::Bool; }
    bool isArray() const { return type == Type::Array && items; }
    bool isObject() const { return type == Type::Object && fields; }

    const Value &operator[](std::string_view key) const {
        static const Value missing;
        if (!isObject()) return missing;
        for (const auto &[k, v] : *fields)
            if (k == key) return v;
        return missing;
    }
    const Value &at(std::size_t i) const {
        static const Value missing;
        return isArray() && i < items->size() ? (*items)[i] : missing;
    }
    std::size_t size() const { return isArray() ? items->size() : isObject() ? fields->size() : 0; }
    std::string str(std::string fallback = {}) const { return isString() ? text : fallback; }
    double num(double fallback = 0) const { return isNumber() ? number : fallback; }
    bool flag(bool fallback = false) const { return isBool() ? boolean : fallback; }

    Value &set(std::string key, Value v) {
        if (!isObject()) *this = object();
        for (auto &[k, old] : *fields)
            if (k == key) { old = std::move(v); return *this; }
        fields->emplace_back(std::move(key), std::move(v));
        return *this;
    }
    Value &push(Value v) {
        if (!isArray()) *this = array();
        items->push_back(std::move(v));
        return *this;
    }
};

inline void appendUtf8(std::string &out, std::uint32_t cp) {
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
    if (cp < 0x80) out.push_back(static_cast<char>(cp));
    else if (cp < 0x800) { out.push_back(static_cast<char>(0xC0 | (cp >> 6))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
    else if (cp < 0x10000) { out.push_back(static_cast<char>(0xE0 | (cp >> 12))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
    else { out.push_back(static_cast<char>(0xF0 | (cp >> 18))); out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F))); out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F))); out.push_back(static_cast<char>(0x80 | (cp & 0x3F))); }
}

inline void appendQuoted(std::string &out, std::string_view s) {
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) { char buf[8]; std::snprintf(buf, sizeof buf, "\\u%04x", c); out += buf; }
            else out.push_back(static_cast<char>(c));
        }
    }
    out.push_back('"');
}

inline void write(std::string &out, const Value &v) {
    switch (v.type) {
    case Value::Type::Null: out += "null"; break;
    case Value::Type::Bool: out += v.boolean ? "true" : "false"; break;
    case Value::Type::Number: {
        char buf[32];
        const double n = v.number;
        if (n == static_cast<double>(static_cast<std::int64_t>(n)) && n > -9e15 && n < 9e15)
            std::snprintf(buf, sizeof buf, "%lld", static_cast<long long>(n));
        else
            std::snprintf(buf, sizeof buf, "%.6g", n);
        out += buf;
        break;
    }
    case Value::Type::String: appendQuoted(out, v.text); break;
    case Value::Type::Array: {
        out.push_back('[');
        bool first = true;
        if (v.items)
            for (const auto &item : *v.items) { if (!first) out.push_back(','); first = false; write(out, item); }
        out.push_back(']');
        break;
    }
    case Value::Type::Object: {
        out.push_back('{');
        bool first = true;
        if (v.fields)
            for (const auto &[k, item] : *v.fields) { if (!first) out.push_back(','); first = false; appendQuoted(out, k); out.push_back(':'); write(out, item); }
        out.push_back('}');
        break;
    }
    }
}

inline std::string serialize(const Value &v) { std::string out; write(out, v); return out; }

class Parser {
public:
    explicit Parser(std::string_view text) : m_text(text) {}
    std::optional<Value> parse() {
        Value v;
        if (!value(v, 0)) return std::nullopt;
        ws();
        if (m_pos != m_text.size()) return std::nullopt;
        return v;
    }

private:
    void ws() { while (m_pos < m_text.size() && (m_text[m_pos] == ' ' || m_text[m_pos] == '\n' || m_text[m_pos] == '\r' || m_text[m_pos] == '\t')) ++m_pos; }
    bool lit(std::string_view word) { if (m_text.substr(m_pos, word.size()) != word) return false; m_pos += word.size(); return true; }
    bool hex4(std::uint32_t &out) {
        if (m_pos + 4 > m_text.size()) return false;
        out = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = m_text[m_pos++];
            out <<= 4;
            if (c >= '0' && c <= '9') out |= std::uint32_t(c - '0');
            else if (c >= 'a' && c <= 'f') out |= std::uint32_t(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') out |= std::uint32_t(c - 'A' + 10);
            else return false;
        }
        return true;
    }
    bool string(std::string &out) {
        if (m_pos >= m_text.size() || m_text[m_pos] != '"') return false;
        ++m_pos;
        while (m_pos < m_text.size()) {
            const char c = m_text[m_pos++];
            if (c == '"') return true;
            if (static_cast<unsigned char>(c) < 0x20) return false;
            if (c != '\\') { out.push_back(c); continue; }
            if (m_pos >= m_text.size()) return false;
            const char e = m_text[m_pos++];
            switch (e) {
            case '"': out.push_back('"'); break;
            case '\\': out.push_back('\\'); break;
            case '/': out.push_back('/'); break;
            case 'b': out.push_back('\b'); break;
            case 'f': out.push_back('\f'); break;
            case 'n': out.push_back('\n'); break;
            case 'r': out.push_back('\r'); break;
            case 't': out.push_back('\t'); break;
            case 'u': {
                std::uint32_t cp;
                if (!hex4(cp)) return false;
                if (cp >= 0xD800 && cp <= 0xDBFF && m_text.substr(m_pos, 2) == "\\u") {
                    m_pos += 2;
                    std::uint32_t low;
                    if (!hex4(low)) return false;
                    if (low >= 0xDC00 && low <= 0xDFFF) cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    else cp = 0xFFFD;
                }
                appendUtf8(out, cp);
                break;
            }
            default: return false;
            }
        }
        return false;
    }
    bool value(Value &v, int depth) {
        if (depth > 64) return false;
        ws();
        if (m_pos >= m_text.size()) return false;
        const char c = m_text[m_pos];
        if (c == '{') {
            ++m_pos; v = Value::object(); ws();
            if (m_pos < m_text.size() && m_text[m_pos] == '}') { ++m_pos; return true; }
            while (true) {
                ws(); std::string key;
                if (!string(key)) return false;
                ws();
                if (m_pos >= m_text.size() || m_text[m_pos] != ':') return false;
                ++m_pos;
                Value item;
                if (!value(item, depth + 1)) return false;
                v.fields->emplace_back(std::move(key), std::move(item));
                ws();
                if (m_pos < m_text.size() && m_text[m_pos] == ',') { ++m_pos; continue; }
                if (m_pos < m_text.size() && m_text[m_pos] == '}') { ++m_pos; return true; }
                return false;
            }
        }
        if (c == '[') {
            ++m_pos; v = Value::array(); ws();
            if (m_pos < m_text.size() && m_text[m_pos] == ']') { ++m_pos; return true; }
            while (true) {
                Value item;
                if (!value(item, depth + 1)) return false;
                v.items->push_back(std::move(item));
                ws();
                if (m_pos < m_text.size() && m_text[m_pos] == ',') { ++m_pos; continue; }
                if (m_pos < m_text.size() && m_text[m_pos] == ']') { ++m_pos; return true; }
                return false;
            }
        }
        if (c == '"') { v.type = Value::Type::String; return string(v.text); }
        if (lit("true")) { v = Value::of(true); return true; }
        if (lit("false")) { v = Value::of(false); return true; }
        if (lit("null")) { v = Value(); return true; }
        const std::size_t start = m_pos;
        if (m_text[m_pos] == '-') ++m_pos;
        while (m_pos < m_text.size() && ((m_text[m_pos] >= '0' && m_text[m_pos] <= '9') || m_text[m_pos] == '.' || m_text[m_pos] == 'e' || m_text[m_pos] == 'E' || m_text[m_pos] == '+' || m_text[m_pos] == '-')) ++m_pos;
        if (m_pos == start) return false;
        const std::string number(m_text.substr(start, m_pos - start));
        char *end = nullptr;
        const double n = std::strtod(number.c_str(), &end);
        if (!end || *end != '\0') return false;
        v = Value::of(n);
        return true;
    }

    std::string_view m_text;
    std::size_t m_pos = 0;
};

inline std::optional<Value> parse(std::string_view text) { return Parser(text).parse(); }

} // namespace tonal::lyrics::json
