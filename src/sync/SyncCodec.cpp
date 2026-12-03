#include "sync/SyncCodec.hpp"

#include <cstdint>
#include <cstdio>
#include <string_view>

namespace tonal::sync {

namespace {

constexpr int kMaxDepth = 64;

void appendString(std::string &out, std::string_view s) {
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

void appendUtf8(std::string &out, std::uint32_t cp) {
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
std::string compact(std::string_view json) {
    std::string out;
    out.reserve(json.size());
    bool inString = false, escaped = false;
    for (char c : json) {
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

bool parseRecord(Scanner &s, Record &r, const CodecLimits &limits) {
    if (!s.eat('{')) return false;
    bool hasKind = false, hasId = false, hasMs = false;
    if (s.eat('}')) return false;
    std::string key, text;
    do {
        if (!s.string(key) || !s.eat(':')) return false;
        if (key == "k") {
            if (!s.string(text) || !kindFromName(text, r.kind)) return false;
            hasKind = true;
        } else if (key == "id") {
            if (!s.string(r.id) || r.id.empty()) return false;
            hasId = true;
        } else if (key == "ms") {
            if (!s.integer(r.stamp.ms)) return false;
            hasMs = true;
        } else if (key == "c") {
            std::int64_t c = 0;
            if (!s.integer(c) || c < 0 || c > 0xFFFFFFFFll) return false;
            r.stamp.counter = static_cast<std::uint32_t>(c);
        } else if (key == "o") {
            if (!s.string(r.stamp.origin)) return false;
        } else if (key == "d") {
            if (!s.boolean(r.deleted)) return false;
        } else if (key == "b") {
            if (!s.string(r.itemsBase)) return false;
        } else if (key == "f") {
            if (!s.eat('{')) return false;
            if (!s.eat('}')) {
                do {
                    std::string name;
                    std::string_view raw;
                    if (!s.string(name) || !s.eat(':') || !s.raw(raw, 1)) return false;
                    r.fields[name] = std::string(raw);
                } while (s.eat(','));
                if (!s.eat('}')) return false;
            }
        } else if (key == "i") {
            if (!s.eat('[')) return false;
            if (!s.eat(']')) {
                do {
                    if (r.items.size() >= limits.maxItems || !s.string(text)) return false;
                    r.items.push_back(text);
                } while (s.eat(','));
                if (!s.eat(']')) return false;
            }
        } else {
            std::string_view ignored;  // campo de versão futura: ignorado, não quebra a leitura
            if (!s.raw(ignored, 1)) return false;
        }
    } while (s.eat(','));
    return s.eat('}') && hasKind && hasId && hasMs;
}

bool parseCount(Scanner &s, const char *countKey, bool footer, std::string *origin, std::int64_t &count) {
    if (!s.eat('{')) return false;
    bool sawFormat = footer, sawVersion = footer, sawEnd = !footer, sawCount = false;
    std::string key, text;
    if (s.eat('}')) return false;
    do {
        if (!s.string(key) || !s.eat(':')) return false;
        if (key == countKey) {
            if (!s.integer(count) || count < 0) return false;
            sawCount = true;
        } else if (!footer && key == "format") {
            if (!s.string(text) || text != "tonal-sync") return false;
            sawFormat = true;
        } else if (!footer && key == "version") {
            std::int64_t v = 0;
            if (!s.integer(v) || v != 1) return false;
            sawVersion = true;
        } else if (!footer && key == "origin") {
            if (!s.string(*origin)) return false;
        } else if (footer && key == "end") {
            bool end = false;
            if (!s.boolean(end) || !end) return false;
            sawEnd = true;
        } else {
            std::string_view ignored;
            if (!s.raw(ignored, 1)) return false;
        }
    } while (s.eat(','));
    return s.eat('}') && sawFormat && sawVersion && sawEnd && sawCount;
}

}  // namespace

bool isJson(const std::string &text) {
    Scanner s(text);
    std::string_view raw;
    return s.raw(raw) && s.atEnd();
}

std::string serialize(const std::vector<Record> &records, const std::string &origin) {
    std::string out = "{\"format\":\"tonal-sync\",\"version\":1,\"origin\":";
    appendString(out, origin);
    out += ",\"records\":" + std::to_string(records.size()) + "}\n";
    for (const auto &r : records) {
        out += "{\"k\":";
        appendString(out, kindName(r.kind));
        out += ",\"id\":";
        appendString(out, r.id);
        out += ",\"ms\":" + std::to_string(r.stamp.ms) + ",\"c\":" + std::to_string(r.stamp.counter) + ",\"o\":";
        appendString(out, r.stamp.origin);
        out += r.deleted ? ",\"d\":true" : ",\"d\":false";
        out += ",\"f\":{";
        bool first = true;
        for (const auto &[name, value] : r.fields) {
            if (value.empty()) continue;
            if (!first) out.push_back(',');
            first = false;
            appendString(out, name);
            out.push_back(':');
            if (isJson(value)) out += compact(value);
            else appendString(out, value);
        }
        out += "},\"i\":[";
        for (std::size_t i = 0; i < r.items.size(); ++i) {
            if (i) out.push_back(',');
            appendString(out, r.items[i]);
        }
        out += "],\"b\":";
        appendString(out, r.itemsBase);
        out += "}\n";
    }
    out += "{\"end\":true,\"records\":" + std::to_string(records.size()) + "}\n";
    return out;
}

Parsed parse(const std::string &text, const CodecLimits &limits) {
    Parsed result;
    auto fail = [&](const char *why) { result = Parsed{}; result.error = why; return result; };
    if (text.size() > limits.maxBytes) return fail("arquivo acima do limite");

    std::vector<std::string_view> lines;
    std::string_view rest(text);
    while (!rest.empty()) {
        const std::size_t nl = rest.find('\n');
        std::string_view line = rest.substr(0, nl);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        if (!line.empty()) lines.push_back(line);
        if (nl == std::string_view::npos) break;
        rest.remove_prefix(nl + 1);
    }
    if (lines.size() < 2) return fail("arquivo incompleto");

    std::int64_t declared = 0, footer = 0;
    {
        Scanner s(lines.front());
        if (!parseCount(s, "records", false, &result.origin, declared) || !s.atEnd()) return fail("cabeçalho inválido");
    }
    {
        Scanner s(lines.back());
        if (!parseCount(s, "records", true, nullptr, footer) || !s.atEnd()) return fail("rodapé ausente ou inválido");
    }
    const std::size_t body = lines.size() - 2;
    if (declared != footer || static_cast<std::size_t>(declared) != body) return fail("contagem diferente do conteúdo");
    if (body > limits.maxRecords) return fail("registros acima do limite");

    result.records.reserve(body);
    for (std::size_t i = 1; i + 1 < lines.size(); ++i) {
        Scanner s(lines[i]);
        Record r;
        if (!parseRecord(s, r, limits) || !s.atEnd()) return fail("registro inválido");
        result.records.push_back(std::move(r));
    }
    result.ok = true;
    return result;
}

}  // namespace tonal::sync
