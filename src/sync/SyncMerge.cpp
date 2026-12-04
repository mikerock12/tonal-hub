#include "sync/SyncMerge.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <utility>

namespace tonal::sync {

int compare(const Stamp &a, const Stamp &b) {
    if (a.ms != b.ms) return a.ms < b.ms ? -1 : 1;
    if (a.counter != b.counter) return a.counter < b.counter ? -1 : 1;
    return a.origin.compare(b.origin) < 0 ? -1 : a.origin == b.origin ? 0 : 1;
}

Stamp Clock::now(std::int64_t wallMs) {
    if (wallMs > m_last.ms) {
        m_last.ms = wallMs;
        m_last.counter = 0;
    } else {
        ++m_last.counter;  // relógio parado ou atrasado: avança só o contador
    }
    return m_last;
}

void Clock::observe(const Stamp &remote, std::int64_t wallMs) {
    const std::int64_t top = std::max({m_last.ms, remote.ms, wallMs});
    std::uint32_t counter = 0;
    if (top == m_last.ms && top == remote.ms) counter = std::max(m_last.counter, remote.counter) + 1;
    else if (top == m_last.ms) counter = m_last.counter + 1;
    else if (top == remote.ms) counter = remote.counter + 1;
    m_last.ms = top;
    m_last.counter = counter;
}

const char *kindName(Kind kind) {
    switch (kind) {
    case Kind::Listen: return "listen";
    case Kind::Track: return "track";
    case Kind::Favorite: return "favorite";
    case Kind::Playlist: return "playlist";
    case Kind::Preference: return "preference";
    case Kind::Draft: return "draft";
    case Kind::HistoryClear: return "historyClear";
    }
    return "";
}

bool kindFromName(const std::string &name, Kind &out) {
    for (Kind k : {Kind::Listen, Kind::Track, Kind::Favorite, Kind::Playlist, Kind::Preference, Kind::Draft, Kind::HistoryClear})
        if (name == kindName(k)) { out = k; return true; }
    return false;
}

std::string itemsFingerprint(const std::vector<std::string> &items) {
    std::uint64_t h = 1469598103934665603ull;
    auto feed = [&](unsigned char c) { h ^= c; h *= 1099511628211ull; };
    for (const auto &item : items) {
        for (unsigned char c : item) feed(c);
        feed(0x1F);  // separador: ["ab","c"] difere de ["a","bc"]
    }
    char out[17];
    std::snprintf(out, sizeof out, "%016llx", static_cast<unsigned long long>(h));
    return out;
}

namespace {

using Key = std::pair<int, std::string>;

std::int64_t number(const Record &r, const char *field, std::int64_t fallback) {
    auto it = r.fields.find(field);
    if (it == r.fields.end() || it->second.empty()) return fallback;
    char *end = nullptr;
    const double value = std::strtod(it->second.c_str(), &end);
    return end && *end == '\0' ? static_cast<std::int64_t>(value) : fallback;
}

// Valor JSON de texto com um sufixo antes da aspa final; outros valores ficam como estão.
std::string withSuffix(const std::string &jsonText, const std::string &suffix) {
    if (jsonText.size() >= 2 && jsonText.front() == '"' && jsonText.back() == '"')
        return jsonText.substr(0, jsonText.size() - 1) + suffix + "\"";
    return "\"Playlist" + suffix + "\"";
}

bool sameContent(const Record &a, const Record &b) {
    return a.deleted == b.deleted && a.fields == b.fields && a.items == b.items && a.stamp == b.stamp;
}

// Mais novo como base; campos ausentes ou vazios vêm do mais antigo (nada some).
Record fillFrom(const Record &newer, const Record &older) {
    Record out = newer;
    for (const auto &[k, v] : older.fields) {
        auto it = out.fields.find(k);
        if (it == out.fields.end() || it->second.empty() || it->second == "null" || it->second == "\"\"") out.fields[k] = v;
    }
    out.deleted = false;
    return out;
}

}  // namespace

Result merge(const std::vector<Record> &local, const std::vector<Record> &remote) {
    std::map<Key, Record> mine, theirs;
    for (const auto &r : local) {
        auto [it, fresh] = mine.emplace(Key{static_cast<int>(r.kind), r.id}, r);
        if (!fresh && it->second.stamp < r.stamp) it->second = r;  // duplicata local: fica a mais nova
    }
    for (const auto &r : remote) {
        auto [it, fresh] = theirs.emplace(Key{static_cast<int>(r.kind), r.id}, r);
        if (!fresh && it->second.stamp < r.stamp) it->second = r;
    }

    Result result;
    std::map<Key, Record> out;
    std::vector<Record> copies;

    auto keys = [&] {
        std::vector<Key> all;
        for (const auto &[k, _] : mine) all.push_back(k);
        for (const auto &[k, _] : theirs) if (!mine.count(k)) all.push_back(k);
        return all;
    }();

    for (const Key &key : keys) {
        auto l = mine.find(key);
        auto r = theirs.find(key);
        if (r == theirs.end()) { out.emplace(key, l->second); continue; }
        if (l == mine.end()) { out.emplace(key, r->second); ++result.added; continue; }
        const Record &a = l->second, &b = r->second;
        const bool bNewer = a.stamp < b.stamp;
        const Record &newer = bNewer ? b : a, &older = bNewer ? a : b;
        Record chosen;
        switch (static_cast<Kind>(key.first)) {
        case Kind::Listen:
        case Kind::Track:
            chosen = fillFrom(newer, older);
            break;
        case Kind::Favorite:
        case Kind::Preference:
        case Kind::Draft:
        case Kind::HistoryClear:
            chosen = newer;
            break;
        case Kind::Playlist: {
            if (newer.deleted || older.deleted) {
                chosen = newer;
                if (!newer.deleted && older.deleted) ++result.resurrected;
                break;
            }
            chosen = newer;
            const std::string fa = itemsFingerprint(a.items), fb = itemsFingerprint(b.items);
            if (fa == fb) {
                chosen.items = a.items;
            } else if (fa == b.itemsBase) {
                chosen.items = b.items;  // só o remoto mudou desde a última sincronização dele
            } else if (fb == a.itemsBase) {
                chosen.items = a.items;  // só este aparelho mudou
            } else {
                // Os dois mudaram: a versão mais nova fica; a outra vira cópia, sem perder músicas.
                chosen.items = newer.items;
                Record copy = older;
                copy.id = key.second + "-copia-" + itemsFingerprint(older.items).substr(0, 8);
                copy.itemsBase.clear();
                const std::string device = older.stamp.origin.substr(0, 6);
                auto name = copy.fields.find("name");
                copy.fields["name"] = withSuffix(name == copy.fields.end() ? std::string() : name->second,
                                                 " (cópia de " + (device.empty() ? std::string("outro aparelho") : device) + ")");
                result.conflicts.push_back({key.second, copy.id, older.stamp.origin});
                copies.push_back(std::move(copy));
            }
            break;
        }
        }
        chosen.itemsBase = a.itemsBase;  // a base é contabilidade local deste aparelho
        if (!sameContent(chosen, a)) ++result.updated;
        out.emplace(key, std::move(chosen));
    }

    for (auto &copy : copies) {
        Key key{static_cast<int>(Kind::Playlist), copy.id};
        if (!out.count(key)) out.emplace(key, std::move(copy));  // a cópia já pode ter vindo do outro lado
    }

    // Limpeza explícita do histórico vale para escutas de todos os aparelhos iniciadas antes dela.
    std::int64_t cutoff = 0;
    for (const auto &[k, r] : out)
        if (static_cast<Kind>(k.first) == Kind::HistoryClear && !r.deleted) cutoff = std::max(cutoff, number(r, "before", 0));
    for (auto &[k, r] : out) {
        const Kind kind = static_cast<Kind>(k.first);
        if (r.deleted && (kind == Kind::Favorite || kind == Kind::Draft || kind == Kind::Playlist)) {
            if (mine.count(k) && !mine.at(k).deleted) ++result.removed;
            result.records.push_back(r);  // lápide continua para avisar os outros aparelhos
            continue;
        }
        // Escutas do backup v2 guardam o início em "at"; "startedAt" fica para outros formatos.
        if (kind == Kind::Listen && cutoff > 0 && number(r, "at", number(r, "startedAt", r.stamp.ms)) < cutoff) {
            if (mine.count(k)) ++result.removed;
            continue;
        }
        result.records.push_back(r);
    }
    return result;
}

void markSynced(std::vector<Record> &records) {
    for (auto &r : records)
        if (r.kind == Kind::Playlist && !r.deleted) r.itemsBase = itemsFingerprint(r.items);
}

std::vector<Record> stampChanges(const std::vector<Row> &current, const std::vector<Record> &base,
                                 Clock &clock, std::int64_t wallMs) {
    std::map<Key, const Record *> previous;
    for (const auto &r : base) previous[Key{static_cast<int>(r.kind), r.id}] = &r;
    std::vector<Record> out;
    std::map<Key, bool> present;
    for (const auto &row : current) {
        const Key key{static_cast<int>(row.kind), row.id};
        if (present.count(key)) continue;  // linha repetida na leitura: a primeira vale
        present[key] = true;
        Record r;
        r.kind = row.kind;
        r.id = row.id;
        r.fields = row.fields;
        r.items = row.items;
        auto it = previous.find(key);
        if (it != previous.end()) {
            r.itemsBase = it->second->itemsBase;
            const bool same = !it->second->deleted && it->second->fields == row.fields && it->second->items == row.items;
            r.stamp = same ? it->second->stamp : clock.now(wallMs);
        } else {
            r.stamp = clock.now(wallMs);
        }
        out.push_back(std::move(r));
    }
    for (const auto &r : base) {
        const Key key{static_cast<int>(r.kind), r.id};
        if (present.count(key)) continue;
        present[key] = true;
        const bool deletable = r.kind == Kind::Favorite || r.kind == Kind::Playlist || r.kind == Kind::Draft;
        if (r.deleted || !deletable) {
            out.push_back(r);  // lápide antiga continua; escuta/faixa ausente continua conhecida
            continue;
        }
        Record tomb = r;
        tomb.deleted = true;
        tomb.fields.clear();
        tomb.items.clear();
        tomb.stamp = clock.now(wallMs);
        out.push_back(std::move(tomb));
    }
    return out;
}

}  // namespace tonal::sync
