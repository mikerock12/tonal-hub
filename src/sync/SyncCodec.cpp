#include "sync/SyncCodec.hpp"
#include "sync/SyncJson.hpp"

#include <cstdint>
#include <cstdio>
#include <string_view>

namespace tonal::sync {

namespace {

using namespace json;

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
