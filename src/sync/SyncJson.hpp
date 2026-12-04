#pragma once

// Leitor e escritor mínimos de JSON usados pelo núcleo de sincronização (uso interno de src/sync).
// Não aloca árvore: valida e devolve trechos do texto original.

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace tonal::sync::json {

constexpr int kMaxDepth = 64;

inline void appendString(std::string &out, std::string_view s) {
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[8];
                std::snprintf(buf, sizeof buf, "\\u%04x", c);
                out += buf;
            } else {
                out.push_back(static_cast<char>(c));
            }
        }
    }
    out.push_back('"');
}

inline void appendUtf8(std::string &out, std::uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

// Leitor mínimo de JSON sobre um trecho; não aloca árvore.
class Scanner {
public:
    explicit Scanner(std::string_view text) : m_text(text) {}

    void ws() {
        while (m_pos < m_text.size()) {
            const char c = m_text[m_pos];
            if (c != ' ' && c != '\t' && c != '\n' && c != '\r') break;
            ++m_pos;
        }
    }
    bool atEnd() { ws(); return m_pos == m_text.size(); }
    bool eat(char c) {
        ws();
        if (m_pos < m_text.size() && m_text[m_pos] == c) { ++m_pos; return true; }
        return false;
    }
    char peek() { ws(); return m_pos < m_text.size() ? m_text[m_pos] : '\0'; }

    bool string(std::string &out) {
        out.clear();
        if (!eat('"')) return false;
        while (m_pos < m_text.size()) {
            const unsigned char c = static_cast<unsigned char>(m_text[m_pos++]);
            if (c == '"') return true;
            if (c < 0x20) return false;
            if (c != '\\') { out.push_back(static_cast<char>(c)); continue; }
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
                std::uint32_t cp = 0;
                if (!hex4(cp)) return false;
                if (cp >= 0xD800 && cp <= 0xDBFF) {
                    std::uint32_t low = 0;
                    if (m_pos + 1 >= m_text.size() || m_text[m_pos] != '\\' || m_text[m_pos + 1] != 'u') return false;
                    m_pos += 2;
                    if (!hex4(low) || low < 0xDC00 || low > 0xDFFF) return false;
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                    return false;
                }
                appendUtf8(out, cp);
                break;
            }
            default: return false;
            }
        }
        return false;
    }

    bool integer(std::int64_t &out) {
        ws();
        const std::size_t start = m_pos;
        if (!number()) return false;
        const std::string_view digits = m_text.substr(start, m_pos - start);
        if (digits.find_first_of(".eE") != std::string_view::npos) return false;
        bool negative = false;
        std::size_t i = 0;
        if (digits[0] == '-') { negative = true; i = 1; }
        std::uint64_t value = 0;
        for (; i < digits.size(); ++i) {
            const std::uint64_t d = static_cast<std::uint64_t>(digits[i] - '0');
            if (value > (UINT64_C(9223372036854775807) - d) / 10) return false;
            value = value * 10 + d;
        }
        out = negative ? -static_cast<std::int64_t>(value) : static_cast<std::int64_t>(value);
        return true;
    }

    bool boolean(bool &out) {
        ws();
        if (literal("true")) { out = true; return true; }
        if (literal("false")) { out = false; return true; }
        return false;
    }

    // Valida um valor qualquer e devolve o trecho original.
    bool raw(std::string_view &out, int depth = 0) {
        ws();
        const std::size_t start = m_pos;
        if (!value(depth)) return false;
        out = m_text.substr(start, m_pos - start);
        return true;
    }

private:
    bool hex4(std::uint32_t &out) {
        if (m_pos + 4 > m_text.size()) return false;
        out = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = m_text[m_pos++];
            out <<= 4;
            if (c >= '0' && c <= '9') out |= static_cast<std::uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') out |= static_cast<std::uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') out |= static_cast<std::uint32_t>(c - 'A' + 10);
            else return false;
        }
        return true;
    }
    bool literal(std::string_view word) {
        if (m_text.substr(m_pos, word.size()) != word) return false;
        m_pos += word.size();
        return true;
    }
    bool digit() const { return m_pos < m_text.size() && m_text[m_pos] >= '0' && m_text[m_pos] <= '9'; }
    bool number() {
        if (m_pos < m_text.size() && m_text[m_pos] == '-') ++m_pos;
        if (!digit()) return false;
        if (m_text[m_pos] == '0') ++m_pos;
        else while (digit()) ++m_pos;
        if (m_pos < m_text.size() && m_text[m_pos] == '.') {
            ++m_pos;
            if (!digit()) return false;
            while (digit()) ++m_pos;
        }
        if (m_pos < m_text.size() && (m_text[m_pos] == 'e' || m_text[m_pos] == 'E')) {
            ++m_pos;
            if (m_pos < m_text.size() && (m_text[m_pos] == '+' || m_text[m_pos] == '-')) ++m_pos;
            if (!digit()) return false;
            while (digit()) ++m_pos;
        }
        return true;
    }
    bool value(int depth) {
        if (depth > kMaxDepth) return false;
        ws();
        if (m_pos >= m_text.size()) return false;
        const char c = m_text[m_pos];
        std::string scratch;
        if (c == '"') return string(scratch);
        if (c == '{') {
            ++m_pos;
            if (eat('}')) return true;
            do {
                if (!string(scratch) || !eat(':') || !value(depth + 1)) return false;
            } while (eat(','));
            return eat('}');
        }
        if (c == '[') {
            ++m_pos;
            if (eat(']')) return true;
            do {
                if (!value(depth + 1)) return false;
            } while (eat(','));
            return eat(']');
        }
        if (c == 't') return literal("true");
        if (c == 'f') return literal("false");
        if (c == 'n') return literal("null");
        return number();
    }

    std::string_view m_text;
    std::size_t m_pos = 0;
};

// Remove espaços fora de textos: o arquivo é uma linha por registro.
inline std::string compact(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    bool inString = false, escaped = false;
    for (char c : text) {
        if (inString) {
            out.push_back(c);
            if (escaped) escaped = false;
            else if (c == '\\') escaped = true;
            else if (c == '"') inString = false;
            continue;
        }
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') continue;
        if (c == '"') inString = true;
        out.push_back(c);
    }
    return out;
}


}  // namespace tonal::sync::json
