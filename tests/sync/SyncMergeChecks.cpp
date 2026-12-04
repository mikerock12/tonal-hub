// Casos da mescla entre aparelhos (docs/GOOGLE_DRIVE_SYNC_DESIGN.md). Sem rede nem Drive.
#include "sync/SyncMerge.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>

using namespace tonal::sync;

static int checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { std::fprintf(stderr, "FALHOU linha %d: %s\n", __LINE__, #cond); std::exit(1); } } while (0)

static Record rec(Kind kind, const std::string &id, std::int64_t ms, const std::string &origin) {
    Record r; r.kind = kind; r.id = id; r.stamp = {ms, 0, origin}; return r;
}
static const Record *find(const Result &res, Kind kind, const std::string &id) {
    for (const auto &r : res.records) if (r.kind == kind && r.id == id) return &r;
    return nullptr;
}
static std::size_t count(const Result &res, Kind kind) {
    std::size_t n = 0; for (const auto &r : res.records) if (r.kind == kind) ++n; return n;
}

int main() {
    // Relógio híbrido: monotônico com relógio parado e após observar um aparelho adiantado.
    {
        Clock c("pc");
        Stamp a = c.now(1000), b = c.now(1000), d = c.now(900);
        CHECK(a < b); CHECK(b < d);
        c.observe({5000, 3, "cel"}, 1200);
        Stamp e = c.now(1300);
        CHECK(e.ms == 5000 && e.counter == 5);
        CHECK(compare({1, 0, "a"}, {1, 0, "b"}) < 0);
    }
    // Escutas de dois aparelhos: união, nenhuma perdida.
    {
        auto l1 = rec(Kind::Listen, "s1", 10, "pc"), r1 = rec(Kind::Listen, "s2", 20, "cel");
        auto res = merge({l1}, {r1});
        CHECK(count(res, Kind::Listen) == 2); CHECK(res.added == 1);
        auto back = merge({r1}, {l1});
        CHECK(count(back, Kind::Listen) == 2);
    }
    // Reinstalação: base vazia recebe tudo.
    {
        std::vector<Record> remote;
        for (int i = 0; i < 1000; ++i) remote.push_back(rec(Kind::Listen, "s" + std::to_string(i), i, "cel"));
        auto res = merge({}, remote);
        CHECK(res.records.size() == 1000); CHECK(res.added == 1000); CHECK(res.removed == 0);
    }
    // Metadados: mais novo vence, campos que faltam vêm do outro.
    {
        auto a = rec(Kind::Track, "t", 10, "pc"); a.fields = {{"title", "\"Seether\""}, {"genre", "\"Rock\""}};
        auto b = rec(Kind::Track, "t", 20, "cel"); b.fields = {{"title", "\"Seether (Remaster)\""}, {"genre", ""}};
        auto res = merge({a}, {b});
        const Record *t = find(res, Kind::Track, "t");
        CHECK(t && t->fields.at("title") == "\"Seether (Remaster)\"" && t->fields.at("genre") == "\"Rock\"");
    }
    // Favorita removida depois de favoritada no outro aparelho: a ação mais recente vence e a lápide viaja.
    {
        auto on = rec(Kind::Favorite, "f", 10, "pc");
        auto off = rec(Kind::Favorite, "f", 20, "cel"); off.deleted = true;
        auto res = merge({on}, {off});
        const Record *f = find(res, Kind::Favorite, "f");
        CHECK(f && f->deleted); CHECK(res.removed == 1);
        auto again = rec(Kind::Favorite, "f", 30, "pc");
        CHECK(!find(merge({again}, {off}), Kind::Favorite, "f")->deleted);
    }
    // Relógios desacertados não invertem a ordem dentro do mesmo milissegundo.
    {
        auto a = rec(Kind::Preference, "lyricFont", 50, "pc"); a.stamp.counter = 2; a.fields["value"] = "\"Serif\"";
        auto b = rec(Kind::Preference, "lyricFont", 50, "cel"); b.stamp.counter = 1; b.fields["value"] = "\"Mono\"";
        CHECK(find(merge({a}, {b}), Kind::Preference, "lyricFont")->fields.at("value") == "\"Serif\"");
        CHECK(find(merge({b}, {a}), Kind::Preference, "lyricFont")->fields.at("value") == "\"Serif\"");
    }
    // Playlist: só um lado mudou os itens → fica a mudança, sem cópia.
    {
        auto base = std::vector<std::string>{"a", "b"};
        auto pc = rec(Kind::Playlist, "p", 10, "pc"); pc.items = base; pc.itemsBase = itemsFingerprint(base); pc.fields["name"] = "\"Rock\"";
        auto cel = rec(Kind::Playlist, "p", 5, "cel"); cel.items = {"a", "b", "c"}; cel.itemsBase = itemsFingerprint(base); cel.fields["name"] = "\"Rock\"";
        auto res = merge({pc}, {cel});
        CHECK(find(res, Kind::Playlist, "p")->items.size() == 3); CHECK(res.conflicts.empty());
        auto res2 = merge({cel}, {pc});
        CHECK(find(res2, Kind::Playlist, "p")->items.size() == 3); CHECK(res2.conflicts.empty());
    }
    // Playlist: os dois mudaram → a mais nova fica e a outra vira cópia; repetir converge.
    {
        auto base = std::vector<std::string>{"a"};
        auto pc = rec(Kind::Playlist, "p", 10, "pc-123456"); pc.items = {"a", "x"}; pc.itemsBase = itemsFingerprint(base); pc.fields["name"] = "\"Rock\"";
        auto cel = rec(Kind::Playlist, "p", 20, "cel-abcdef"); cel.items = {"a", "y", "y"}; cel.itemsBase = itemsFingerprint(base); cel.fields["name"] = "\"Rock\"";
        auto res = merge({pc}, {cel});
        CHECK(res.conflicts.size() == 1);
        CHECK(find(res, Kind::Playlist, "p")->items == cel.items);  // repetições preservadas
        const Record *copy = find(res, Kind::Playlist, res.conflicts[0].copyId);
        CHECK(copy && copy->items == pc.items);
        CHECK(copy->fields.at("name") == "\"Rock (cópia de pc-123)\"");
        // O celular mescla depois com o que o PC enviou: mesma cópia, nenhuma nova.
        auto pcSent = res.records; markSynced(pcSent);
        auto back = merge({cel}, pcSent);
        std::size_t playlists = count(back, Kind::Playlist);
        CHECK(playlists == 2);
        CHECK(find(back, Kind::Playlist, "p")->items == cel.items);
        CHECK(find(back, Kind::Playlist, res.conflicts[0].copyId) != nullptr);
    }
    // Exclusão contra edição: a ação mais recente vence; edição depois da exclusão anula a exclusão.
    {
        auto del = rec(Kind::Playlist, "p", 10, "pc"); del.deleted = true;
        auto edit = rec(Kind::Playlist, "p", 20, "cel"); edit.items = {"a"};
        auto res = merge({del}, {edit});
        CHECK(!find(res, Kind::Playlist, "p")->deleted); CHECK(res.resurrected == 1);
        auto old = rec(Kind::Playlist, "p", 5, "cel"); old.items = {"a"};
        auto res2 = merge({old}, {del});
        CHECK(find(res2, Kind::Playlist, "p")->deleted); CHECK(res2.removed == 1);
    }
    // Limpeza explícita do histórico remove escutas anteriores de todos os aparelhos, e só elas.
    {
        auto clear = rec(Kind::HistoryClear, "c1", 100, "pc"); clear.fields["before"] = "100";
        auto oldListen = rec(Kind::Listen, "s1", 50, "cel"); oldListen.fields["startedAt"] = "50";
        auto newListen = rec(Kind::Listen, "s2", 150, "cel"); newListen.fields["startedAt"] = "150";
        auto res = merge({clear}, {oldListen, newListen});
        CHECK(!find(res, Kind::Listen, "s1")); CHECK(find(res, Kind::Listen, "s2"));
        CHECK(find(res, Kind::HistoryClear, "c1"));
    }
    // Carimbos por comparação com o último estado sincronizado.
    {
        Clock clock("pc");
        Row fav{Kind::Favorite, "f1", {{"title", "\"A\""}}, {}};
        Row pl{Kind::Playlist, "p1", {{"name", "\"Rock\""}}, {"a", "b"}};
        Row listen{Kind::Listen, "s1", {{"startedAt", "10"}}, {}};
        // Primeira sincronização: tudo novo, nenhuma lápide.
        auto first = stampChanges({fav, pl, listen}, {}, clock, 1000);
        CHECK(first.size() == 3);
        for (const auto &r : first) CHECK(!r.deleted && r.stamp.ms == 1000);
        markSynced(first);
        // Nada mudou: carimbos preservados.
        auto same = stampChanges({fav, pl, listen}, first, clock, 2000);
        for (const auto &r : same) CHECK(r.stamp.ms == 1000);
        // Playlist mudou, favorita sumiu, escuta sumiu da RAM: só a favorita vira lápide.
        Row pl2 = pl; pl2.items.push_back("c");
        auto next = stampChanges({pl2}, first, clock, 3000);
        CHECK(next.size() == 3);
        const Record *p = nullptr, *f = nullptr, *s = nullptr;
        for (const auto &r : next) { if (r.id == "p1") p = &r; if (r.id == "f1") f = &r; if (r.id == "s1") s = &r; }
        CHECK(p && p->stamp.ms == 3000 && p->itemsBase == itemsFingerprint(pl.items));
        CHECK(f && f->deleted && f->stamp.ms == 3000);
        CHECK(s && !s->deleted && s->stamp.ms == 1000);
        // Mescla com o outro aparelho, que não mexeu na playlist: a mudança local vale sem cópia.
        auto res = merge(next, first);
        CHECK(res.conflicts.empty());
        const Record *mp = find(res, Kind::Playlist, "p1");
        CHECK(mp && mp->items.size() == 3);
        // Reinstalação (base vazia) com banco vazio: recebe tudo do Drive, nada é apagado.
        Clock fresh("novo");
        auto empty = stampChanges({}, {}, fresh, 5000);
        auto restored = merge(empty, first);
        CHECK(restored.records.size() == 3); CHECK(restored.removed == 0);
    }
    // Impressão digital distingue fronteiras e ordem.
    CHECK(itemsFingerprint({"ab", "c"}) != itemsFingerprint({"a", "bc"}));
    CHECK(itemsFingerprint({"a", "b"}) != itemsFingerprint({"b", "a"}));
    Kind k; CHECK(kindFromName("historyClear", k) && k == Kind::HistoryClear); CHECK(!kindFromName("x", k));

    std::printf("SYNC_MERGE_PASS %d checagens\n", checks);
    return 0;
}
