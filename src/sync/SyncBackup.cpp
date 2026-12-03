#include "sync/SyncBackup.hpp"

#include "sync/SyncCodec.hpp"
#include "sync/SyncJson.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <utility>

namespace tonal::sync {

namespace {

using namespace json;
using Members = std::vector<std::pair<std::string, std::string_view>>;

const char *const kTables[] = {"settings", "tracks", "listens", "favorites", "playlists"};

bool members(std::string_view object, Members &out) {
    out.clear();
    Scanner s(object);
    if (!s.eat('{')) return false;
    if (s.eat('}')) return s.atEnd();
    do {
        std::string key;
        std::string_view raw;
        if (!s.string(key) || !s.eat(':') || !s.raw(raw, 1)) return false;
        out.emplace_back(std::move(key), raw);
    } while (s.eat(','));
    return s.eat('}') && s.atEnd();
}

bool stringValue(std::string_view raw, std::string &out) {
    Scanner s(raw);
    return s.string(out) && s.atEnd();
}

bool numberValue(std::string_view raw, double &out) {
    if (raw.empty() || !isJson(std::string(raw))) return false;
    const std::string text(raw);
    char *end = nullptr;
    out = std::strtod(text.c_str(), &end);
    return end && *end == '\0';
}

bool stringArray(std::string_view raw, std::vector<std::string> &out) {
    out.clear();
    Scanner s(raw);
    if (!s.eat('[')) return false;
    if (s.eat(']')) return s.atEnd();
    do {
        std::string item;
        if (!s.string(item)) return false;
        out.push_back(std::move(item));
    } while (s.eat(','));
    return s.eat(']') && s.atEnd();
}

bool rawArray(std::string_view raw, std::vector<std::string_view> &out) {
    out.clear();
    Scanner s(raw);
    if (!s.eat('[')) return false;
    if (s.eat(']')) return s.atEnd();
    do {
        std::string_view item;
        if (!s.raw(item, 1)) return false;
        out.push_back(item);
    } while (s.eat(','));
    return s.eat(']') && s.atEnd();
}

// Número em forma canônica: inteiros como estão; frações na menor forma que volta ao mesmo double.
std::string canonicalNumber(std::string_view raw) {
    if (raw.find_first_of(".eE") == std::string_view::npos) return raw == "-0" ? "0" : std::string(raw);
    const std::string text(raw);
    const double value = std::strtod(text.c_str(), nullptr);
    if (std::isfinite(value) && value == std::floor(value) && std::fabs(value) < 9007199254740992.0) {
        const long long whole = static_cast<long long>(value);
        return std::to_string(whole == 0 ? 0 : whole);
    }
    char buf[40];
    for (int precision = 1; precision <= 17; ++precision) {
        std::snprintf(buf, sizeof buf, "%.*g", precision, value);
        if (std::strtod(buf, nullptr) == value) break;
    }
    return buf;
}

// Forma canônica de um valor JSON: chaves em ordem, textos reescapados, números normalizados.
// Qt e Java serializam o mesmo dado de jeitos diferentes; sem isso, cada aparelho veria uma
// "mudança" do outro a cada sincronização.
bool canonical(Scanner &s, std::string &out, int depth) {
    if (depth > 64) return false;
    const char c = s.peek();
    if (c == '"') {
        std::string text;
        if (!s.string(text)) return false;
        appendString(out, text);
        return true;
    }
    if (c == '{') {
        s.eat('{');
        std::map<std::string, std::string> values;
        if (!s.eat('}')) {
            do {
                std::string key, value;
                if (!s.string(key) || !s.eat(':') || !canonical(s, value, depth + 1)) return false;
                values[key] = std::move(value);
            } while (s.eat(','));
            if (!s.eat('}')) return false;
        }
        out.push_back('{');
        bool first = true;
        for (const auto &[key, value] : values) {
            if (!first) out.push_back(',');
            first = false;
            appendString(out, key);
            out.push_back(':');
            out += value;
        }
        out.push_back('}');
        return true;
    }
    if (c == '[') {
        s.eat('[');
        out.push_back('[');
        if (!s.eat(']')) {
            bool first = true;
            do {
                if (!first) out.push_back(',');
                first = false;
                if (!canonical(s, out, depth + 1)) return false;
            } while (s.eat(','));
            if (!s.eat(']')) return false;
        }
        out.push_back(']');
        return true;
    }
    std::string_view raw;
    if (!s.raw(raw, depth)) return false;
    if (c == 't' || c == 'f' || c == 'n') out += raw;
    else out += canonicalNumber(raw);
    return true;
}

std::string canon(std::string_view raw) {
    Scanner s(raw);
    std::string out;
    if (canonical(s, out, 0) && s.atEnd()) return out;
    return compact(raw);  // não acontece com JSON válido
}

std::vector<std::string_view> splitLines(std::string_view text) {
    std::vector<std::string_view> lines;
    while (!text.empty()) {
        const std::size_t nl = text.find('\n');
        if (nl == std::string_view::npos) { lines.push_back(text); break; }
        lines.push_back(text.substr(0, nl + 1));  // com a quebra: o SHA-256 cobre a linha inteira
        text.remove_prefix(nl + 1);
    }
    return lines;
}

std::string quoted(std::string_view text) {
    std::string out;
    appendString(out, text);
    return out;
}

// Objeto JSON com chaves em ordem alfabética (mesma ordem do Qt) a partir de valores já em JSON.
std::string object(const std::map<std::string, std::string> &values) {
    std::string out = "{";
    bool first = true;
    for (const auto &[key, raw] : values) {
        if (raw.empty()) continue;
        if (!first) out.push_back(',');
        first = false;
        appendString(out, key);
        out.push_back(':');
        out += raw;
    }
    out.push_back('}');
    return out;
}

std::string line(const char *table, std::string_view id, const std::string &row) {
    return "{\"id\":" + quoted(id) + ",\"row\":" + row + ",\"table\":\"" + table + "\"}\n";
}

using Key = std::pair<int, std::string>;
Key keyOf(Kind kind, const std::string &id) { return {static_cast<int>(kind), id}; }

// --- SHA-256 (FIPS 180-4) -------------------------------------------------------------------
struct Sha256 {
    std::array<std::uint32_t, 8> h{0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                                   0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
    std::array<unsigned char, 64> block{};
    std::size_t used = 0;
    std::uint64_t bits = 0;

    static std::uint32_t rotr(std::uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

    void compress() {
        static const std::uint32_t k[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
            0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
            0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
            0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
            0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
            0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
            0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        std::uint32_t w[64];
        for (int i = 0; i < 16; ++i)
            w[i] = (std::uint32_t(block[i * 4]) << 24) | (std::uint32_t(block[i * 4 + 1]) << 16) |
                   (std::uint32_t(block[i * 4 + 2]) << 8) | std::uint32_t(block[i * 4 + 3]);
        for (int i = 16; i < 64; ++i) {
            const std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        std::uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            const std::uint32_t t1 = hh + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
            const std::uint32_t t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            hh = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }
    void add(std::string_view data) {
        for (unsigned char c : data) {
            block[used++] = c;
            bits += 8;
            if (used == 64) { compress(); used = 0; }
        }
    }
    std::string hex() {
        const std::uint64_t total = bits;
        add(std::string_view("\x80", 1));
        bits -= 8;
        while (used != 56) { block[used++] = 0; if (used == 64) { compress(); used = 0; } }
        for (int i = 7; i >= 0; --i) block[used++] = static_cast<unsigned char>(total >> (i * 8));
        compress();
        static const char digits[] = "0123456789abcdef";
        std::string out;
        for (std::uint32_t v : h)
            for (int i = 28; i >= 0; i -= 4) out.push_back(digits[(v >> i) & 15]);
        return out;
    }
};

std::int64_t integer(const std::string &raw, std::int64_t fallback) {
    double value = 0;
    return numberValue(raw, value) ? static_cast<std::int64_t>(value) : fallback;
}

}  // namespace

std::string sha256Hex(std::string_view data) {
    Sha256 sha;
    sha.add(data);
    return sha.hex();
}

bool isLocalPreference(const std::string &key) {
    static const std::set<std::string> local{
        "libraryEpoch", "historyEpoch", "historyClearedAt", "translationDay", "translationBytes",
        "lastBackupAt", "lastBackupBytes", "photo", "background", "metadataChecks",
        "publicArtistMetadata", "tracks", "events", "listens", "favorites", "playlists"};
    return local.count(key) || key.rfind("driveSync", 0) == 0 || key.rfind("device", 0) == 0;
}

bool readBackup(std::string_view text, Snapshot &out, std::string &error) {
    out = Snapshot{};
    const auto lines = splitLines(text);
    if (lines.size() < 3 || lines.back().back() != '\n') { error = "backup incompleto"; return false; }

    Members m;
    Sha256 sha;
    {
        if (!members(lines.front(), m)) { error = "cabeçalho inválido"; return false; }
        std::string format;
        double version = 0;
        for (const auto &[k, raw] : m) {
            if (k == "format") stringValue(raw, format);
            else if (k == "version") numberValue(raw, version);
            else if (k == "module") stringValue(raw, out.module);
        }
        if (format != "tonal-personal-backup" || version != 2 || out.module.empty()) {
            error = "backup de outro formato";
            return false;
        }
        sha.add(lines.front());
    }

    std::map<std::string, long long> counts;
    std::vector<std::pair<double, std::string>> favoriteOrder, playlistOrder;
    int previous = -1;
    for (std::size_t i = 1; i + 1 < lines.size(); ++i) {
        sha.add(lines[i]);
        std::string table, id;
        std::string_view row;
        if (!members(lines[i], m)) { error = "registro inválido"; return false; }
        for (const auto &[k, raw] : m) {
            if (k == "table") stringValue(raw, table);
            else if (k == "id") stringValue(raw, id);
            else if (k == "row") row = raw;
        }
        int index = -1;
        for (int t = 0; t < 5; ++t) if (table == kTables[t]) index = t;
        Members fields;
        if (index < previous || index < 0 || id.empty() || !members(row, fields)) { error = "registro inválido"; return false; }
        previous = index;
        ++counts[table];

        if (table == "settings") {
            for (const auto &[k, raw] : fields) {
                if (k == "collectionFavorites") {
                    std::vector<std::string_view> items;
                    if (!rawArray(raw, items)) { error = "favoritas de coleção inválidas"; return false; }
                    double position = 0;
                    for (const auto item : items) {
                        Members c;
                        std::string kind, cid;
                        if (!members(item, c)) continue;
                        for (const auto &[ck, cv] : c) {
                            if (ck == "kind") stringValue(cv, kind);
                            else if (ck == "id") stringValue(cv, cid);
                        }
                        if (kind.empty() || cid.empty()) continue;
                        Row r{Kind::Favorite, "c|" + kind + "|" + cid, {{"item", canon(item)}}, {}};
                        favoriteOrder.emplace_back(-1e15 + position++, r.id);  // coleções antes das faixas
                        out.rows.push_back(std::move(r));
                    }
                } else if (isLocalPreference(k)) {
                    out.localPrefs[k] = std::string(raw);
                } else {
                    out.rows.push_back({Kind::Preference, k, {{"value", canon(raw)}}, {}});
                }
            }
            continue;
        }

        Row r;
        r.id = id;
        double position = 0;
        for (const auto &[k, raw] : fields) {
            if (table == "playlists" && k == "tracks") {
                if (!stringArray(raw, r.items)) { error = "playlist inválida"; return false; }
            } else if ((table == "playlists" || table == "favorites") && k == "position") {
                numberValue(raw, position);
            } else {
                r.fields[k] = canon(raw);
            }
        }
        if (table == "tracks") {
            r.kind = Kind::Track;
        } else if (table == "listens") {
            r.kind = Kind::Listen;
            const std::int64_t at = integer(r.fields["at"], 0);
            if (at > 0 && (out.firstListenAt == 0 || at < out.firstListenAt)) out.firstListenAt = at;
        } else if (table == "favorites") {
            r.kind = Kind::Favorite;
            r.id = "t|" + id;
            r.fields = {{"key", quoted(id)}};
            favoriteOrder.emplace_back(position, r.id);
        } else {
            r.kind = Kind::Playlist;
            playlistOrder.emplace_back(position, r.id);
        }
        out.rows.push_back(std::move(r));
    }

    // Rodapé: contagens e SHA-256 das linhas anteriores, como o leitor de cada plataforma confere.
    if (!members(lines.back(), m)) { error = "rodapé ausente"; return false; }
    std::string digest;
    std::string_view countsRaw;
    for (const auto &[k, raw] : m) {
        if (k == "sha256") stringValue(raw, digest);
        else if (k == "counts") countsRaw = raw;
    }
    Members declared;
    if (digest != sha.hex() || !members(countsRaw, declared)) { error = "backup corrompido"; return false; }
    for (const auto &[k, raw] : declared) {
        double n = -1;
        if (!numberValue(raw, n) || static_cast<long long>(n) != counts[k]) { error = "contagem diferente"; return false; }
    }

    std::stable_sort(favoriteOrder.begin(), favoriteOrder.end(), [](auto &a, auto &b) { return a.first < b.first; });
    std::stable_sort(playlistOrder.begin(), playlistOrder.end(), [](auto &a, auto &b) { return a.first < b.first; });
    for (auto &f : favoriteOrder) out.favoriteOrder.push_back(std::move(f.second));
    for (auto &p : playlistOrder) out.playlistOrder.push_back(std::move(p.second));
    return true;
}

std::string writeBackup(const std::vector<Record> &records, const Snapshot &local) {
    std::map<std::string, std::string> prefs;
    std::map<std::string, const Record *> favorites, playlists;
    std::vector<const Record *> tracks, listens;
    for (const auto &r : records) {
        if (r.deleted) continue;
        switch (r.kind) {
        case Kind::Preference: {
            auto it = r.fields.find("value");
            if (it != r.fields.end() && !isLocalPreference(r.id)) prefs[r.id] = it->second;
            break;
        }
        case Kind::Track: tracks.push_back(&r); break;
        case Kind::Listen: listens.push_back(&r); break;
        case Kind::Favorite: favorites[r.id] = &r; break;
        case Kind::Playlist: playlists[r.id] = &r; break;
        default: break;
        }
    }
    for (const auto &[k, raw] : local.localPrefs) prefs[k] = raw;

    // Ordem local primeiro; o que chegou de outro aparelho vai para o fim.
    auto ordered = [](const std::vector<std::string> &order, const std::map<std::string, const Record *> &all) {
        std::vector<const Record *> out;
        std::set<std::string> seen;
        for (const auto &id : order) {
            auto it = all.find(id);
            if (it != all.end() && seen.insert(id).second) out.push_back(it->second);
        }
        for (const auto &[id, r] : all) if (seen.insert(id).second) out.push_back(r);
        return out;
    };
    const auto favoriteList = ordered(local.favoriteOrder, favorites);
    const auto playlistList = ordered(local.playlistOrder, playlists);

    std::string collections = "[";
    bool hasCollections = false;
    for (const Record *r : favoriteList) {
        if (r->id.rfind("c|", 0) != 0) continue;
        auto it = r->fields.find("item");
        if (it == r->fields.end() || it->second.empty()) continue;
        if (hasCollections) collections.push_back(',');
        collections += it->second;
        hasCollections = true;
    }
    collections.push_back(']');
    bool hadCollections = false;  // a última foi removida: grava a lista vazia em vez de deixar a antiga
    for (const auto &row : local.rows)
        if (row.kind == Kind::Favorite && row.id.rfind("c|", 0) == 0) { hadCollections = true; break; }
    if (hasCollections || hadCollections) prefs["collectionFavorites"] = collections;

    Sha256 sha;
    std::string out;
    std::map<std::string, long long> counts{{"settings", 1}, {"tracks", 0}, {"listens", 0}, {"favorites", 0}, {"playlists", 0}};
    auto emit = [&](const std::string &text) { sha.add(text); out += text; };
    emit("{\"format\":\"tonal-personal-backup\",\"module\":" + quoted(local.module) + ",\"version\":2}\n");
    emit(line("settings", "preferences", object(prefs)));
    for (const Record *r : tracks) { emit(line("tracks", r->id, object(r->fields))); ++counts["tracks"]; }
    for (const Record *r : listens) { emit(line("listens", r->id, object(r->fields))); ++counts["listens"]; }
    long long position = 0;
    for (const Record *r : favoriteList) {
        if (r->id.rfind("t|", 0) != 0) continue;
        const std::string key = r->id.substr(2);
        emit(line("favorites", key, object({{"key", quoted(key)}, {"position", std::to_string(position++)}})));
        ++counts["favorites"];
    }
    position = 0;
    for (const Record *r : playlistList) {
        auto fields = r->fields;
        fields["id"] = quoted(r->id);
        fields["position"] = std::to_string(position++);
        std::string items = "[";
        for (std::size_t i = 0; i < r->items.size(); ++i) {
            if (i) items.push_back(',');
            items += quoted(r->items[i]);
        }
        items.push_back(']');
        fields["tracks"] = items;
        emit(line("playlists", r->id, object(fields)));
        ++counts["playlists"];
    }
    std::map<std::string, std::string> countValues;
    for (const auto &[k, n] : counts) countValues[k] = std::to_string(n);
    out += "{\"counts\":" + object(countValues) + ",\"sha256\":\"" + sha.hex() + "\"}\n";
    return out;
}

SyncReport synchronize(const SyncRequest &request) {
    SyncReport report;
    Snapshot snap;
    if (!readBackup(request.localBackup, snap, report.error)) return report;
    if (snap.module != request.module) { report.error = "backup de outro player"; return report; }

    std::vector<Record> base;
    if (!request.base.empty()) {
        Parsed parsed = parse(request.base);
        if (parsed.ok) base = std::move(parsed.records);  // base ilegível = sem lápides, nada é apagado
    }

    Clock clock(request.origin);
    for (const auto &r : base) if (r.stamp.origin == request.origin) clock.observe(r.stamp, 0);

    std::vector<Row> rows = snap.rows;
    std::string epoch;
    if (auto it = snap.localPrefs.find("historyEpoch"); it != snap.localPrefs.end()) stringValue(it->second, epoch);
    report.historyEpoch = epoch;
    if (!request.lastHistoryEpoch.empty() && epoch != request.lastHistoryEpoch) {
        // Histórico limpo neste aparelho desde a última sincronização: vale para todos os aparelhos,
        // só para escutas iniciadas antes da limpeza.
        std::int64_t before = request.wallMs;
        if (auto it = snap.localPrefs.find("historyClearedAt"); it != snap.localPrefs.end()) before = integer(it->second, before);
        else if (snap.firstListenAt > 0) before = std::min(before, snap.firstListenAt);
        rows.push_back({Kind::HistoryClear, epoch.empty() ? "clear-" + std::to_string(before) : epoch,
                        {{"before", std::to_string(before)}}, {}});
    }

    std::vector<Record> merged = stampChanges(rows, base, clock, request.wallMs);
    for (const auto &text : request.remotes) {
        Parsed remote = parse(text);
        if (!remote.ok) { ++report.rejected; continue; }
        if (remote.origin == request.origin) continue;  // arquivo antigo deste aparelho = base
        ++report.devices;
        Result result = merge(merged, remote.records);
        report.conflicts += result.conflicts.size();
        merged = std::move(result.records);
    }
    markSynced(merged);
    report.upload = serialize(merged, request.origin);

    // Compara o resultado com a base atual (sem carimbos) para saber se precisa restaurar.
    std::map<Key, const Row *> current;
    for (const auto &row : snap.rows) current[keyOf(row.kind, row.id)] = &row;
    std::set<Key> seen;
    for (const auto &r : merged) {
        if (r.kind == Kind::HistoryClear) continue;
        const Key key = keyOf(r.kind, r.id);
        auto it = current.find(key);
        if (r.deleted) continue;
        seen.insert(key);
        if (it == current.end()) ++report.added;
        else if (it->second->fields != r.fields || it->second->items != r.items) ++report.changed;
    }
    for (const auto &[key, row] : current) if (!seen.count(key)) ++report.removed;
    report.restore = report.added || report.changed || report.removed;
    if (report.restore) report.backup = writeBackup(merged, snap);
    report.ok = true;
    return report;
}

}  // namespace tonal::sync
