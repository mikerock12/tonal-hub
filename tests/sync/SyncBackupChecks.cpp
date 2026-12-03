// Ciclo completo da sincronização sobre o .tonal-backup v2, sem rede nem banco:
// PC e celular (serializações diferentes), exclusão, limpeza do histórico, reinstalação,
// arquivo corrompido e conflito de playlist.
#include "sync/SyncBackup.hpp"
#include "sync/SyncCodec.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

using namespace tonal::sync;

static int checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { std::fprintf(stderr, "FALHOU linha %d: %s\n", __LINE__, #cond); std::exit(1); } } while (0)

struct Line { std::string table, id, row; };

// Monta um backup v2 como os apps gravam: cabeçalho, linhas, rodapé com contagens e SHA-256.
static std::string backup(const std::vector<Line> &lines, bool androidStyle = false) {
    std::string body = androidStyle ? "{\"format\":\"tonal-personal-backup\",\"version\":2,\"module\":\"tonalify\"}\n"
                                    : "{\"format\":\"tonal-personal-backup\",\"module\":\"tonalify\",\"version\":2}\n";
    long long counts[5] = {0, 0, 0, 0, 0};
    const char *names[5] = {"settings", "tracks", "listens", "favorites", "playlists"};
    for (const auto &l : lines) {
        for (int i = 0; i < 5; ++i) if (l.table == names[i]) ++counts[i];
        body += androidStyle ? "{\"table\":\"" + l.table + "\",\"id\":\"" + l.id + "\",\"row\":" + l.row + "}\n"
                             : "{\"id\":\"" + l.id + "\",\"row\":" + l.row + ",\"table\":\"" + l.table + "\"}\n";
    }
    std::string footer = "{\"counts\":{";
    for (int i = 0; i < 5; ++i) footer += std::string(i ? "," : "") + "\"" + names[i] + "\":" + std::to_string(counts[i]);
    return body + footer + "},\"sha256\":\"" + sha256Hex(body) + "\"}\n";
}

static const Row *row(const Snapshot &s, Kind kind, const std::string &id) {
    for (const auto &r : s.rows) if (r.kind == kind && r.id == id) return &r;
    return nullptr;
}
static std::size_t count(const Snapshot &s, Kind kind) {
    std::size_t n = 0; for (const auto &r : s.rows) if (r.kind == kind) ++n; return n;
}
static Snapshot read(const std::string &text) {
    Snapshot s; std::string error;
    if (!readBackup(text, s, error)) { std::fprintf(stderr, "readBackup: %s\n", error.c_str()); std::exit(1); }
    return s;
}

static const std::string T1 = "spotify|||spotify:track:1", T2 = "spotify|||spotify:track:2", T3 = "spotify|||spotify:track:3";
static std::string track(const std::string &n, const std::string &title) {
    return "{\"account\":\"\",\"id\":\"spotify:track:" + n + "\",\"provider\":\"spotify\",\"server\":\"\",\"title\":\"" + title + "\"}";
}
static std::string listen(const std::string &key, long long at) {
    return "{\"at\":" + std::to_string(at) + ",\"key\":\"" + key + "\",\"ms\":1000,\"play\":true}";
}

int main() {
    // SHA-256 com vetores conhecidos.
    CHECK(sha256Hex("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(sha256Hex("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(sha256Hex(std::string(1000, 'a')) == "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3");
    CHECK(sha256Hex(std::string(55, 'a')) == "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318");
    CHECK(sha256Hex(std::string(56, 'a')) == "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a");
    CHECK(sha256Hex(std::string(64, 'a')) == "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb");

    // Backup do PC.
    const std::string pcBackup = backup({
        {"settings", "preferences", "{\"collectionFavorites\":[{\"id\":\"a1\",\"kind\":\"album\",\"name\":\"Disco\"}],"
                                    "\"history\":true,\"libraryEpoch\":\"{e1}\",\"historyEpoch\":\"{h1}\",\"lyricStyle\":{\"font\":\"Serif\",\"size\":1.5},"
                                    "\"photo\":\"C:/fotos/eu.jpg\"}"},
        {"tracks", T1, track("1", "Um")},
        {"tracks", T2, track("2", "Dois")},
        {"listens", "s-pc-1", listen(T1, 1000)},
        {"listens", "s-pc-2", listen(T2, 5000)},
        {"favorites", T1, "{\"key\":\"" + T1 + "\",\"position\":0}"},
        {"playlists", "p1", "{\"id\":\"p1\",\"name\":\"Rock\",\"position\":0,\"tracks\":[\"" + T1 + "\",\"" + T1 + "\",\"" + T2 + "\"]}"},
    });

    // Leitura: preferências separadas, locais fora, favoritas de coleção como registros, ordem.
    {
        Snapshot s = read(pcBackup);
        CHECK(s.module == "tonalify");
        CHECK(s.localPrefs.count("libraryEpoch") && s.localPrefs.count("historyEpoch") && s.localPrefs.count("photo"));
        CHECK(row(s, Kind::Preference, "lyricStyle")->fields.at("value") == "{\"font\":\"Serif\",\"size\":1.5}");
        CHECK(!row(s, Kind::Preference, "photo") && !row(s, Kind::Preference, "libraryEpoch"));
        CHECK(row(s, Kind::Favorite, "c|album|a1") && row(s, Kind::Favorite, "t|" + T1));
        CHECK(row(s, Kind::Playlist, "p1")->items.size() == 3);
        CHECK(!row(s, Kind::Playlist, "p1")->fields.count("position"));
        CHECK(count(s, Kind::Listen) == 2 && s.firstListenAt == 1000);
        CHECK(s.favoriteOrder.size() == 2 && s.favoriteOrder[0] == "c|album|a1");
    }

    // Arquivo alterado ou cortado é recusado.
    {
        Snapshot s; std::string error;
        std::string tampered = pcBackup;
        tampered.replace(tampered.find("\"Dois\""), 6, "\"Doiz\"");
        CHECK(!readBackup(tampered, s, error) && error == "backup corrompido");
        CHECK(!readBackup(pcBackup.substr(0, pcBackup.size() - 30), s, error));
        CHECK(!readBackup("{\"format\":\"outro\",\"version\":2,\"module\":\"tonalify\"}\n{}\n{}\n", s, error));
    }

    // Mesmo dado gravado pelo Android (ordem de chaves, 1.0, barra escapada) = mesmos registros.
    {
        const std::string android = backup({
            {"settings", "preferences", "{\"lyricStyle\":{\"size\":1.50,\"font\":\"Serif\"},\"history\":true}"},
            {"tracks", T1, "{\"title\":\"Um\",\"provider\":\"spotify\",\"id\":\"spotify:track:1\",\"server\":\"\",\"account\":\"\"}"},
            {"listens", "s-x", "{\"play\":true,\"ms\":1000.0,\"key\":\"" + T1 + "\",\"at\":1.0E3}"},
            {"playlists", "p\\/x", "{\"tracks\":[],\"position\":0,\"name\":\"A\\/B\",\"id\":\"p\\/x\"}"},
        }, true);
        Snapshot a = read(android), w = read(pcBackup);
        CHECK(row(a, Kind::Preference, "lyricStyle")->fields == row(w, Kind::Preference, "lyricStyle")->fields);
        CHECK(row(a, Kind::Track, T1)->fields == row(w, Kind::Track, T1)->fields);
        CHECK(row(a, Kind::Listen, "s-x")->fields.at("at") == "1000");
        CHECK(row(a, Kind::Playlist, "p/x") && row(a, Kind::Playlist, "p/x")->fields.at("name") == "\"A/B\"");
    }

    // Ida e volta: o backup gerado é aceito, tem o mesmo conteúdo e não pede outra restauração.
    {
        Snapshot s = read(pcBackup);
        Clock clock("pc");
        auto records = stampChanges(s.rows, {}, clock, 10);
        const std::string rebuilt = writeBackup(records, s);
        Snapshot back = read(rebuilt);
        CHECK(back.rows.size() == s.rows.size());
        for (const auto &r : s.rows) {
            const Row *b = row(back, r.kind, r.id);
            CHECK(b && b->fields == r.fields && b->items == r.items);
        }
        CHECK(back.localPrefs == s.localPrefs);
        CHECK(back.favoriteOrder == s.favoriteOrder && back.playlistOrder == s.playlistOrder);
    }

    // --- Dois aparelhos -------------------------------------------------------------------
    const std::string phoneBackup = backup({
        {"settings", "preferences", "{\"lyricStyle\":{\"font\":\"Mono\",\"size\":1},\"libraryEpoch\":\"{e2}\",\"historyEpoch\":\"{h9}\"}"},
        {"tracks", T1, "{\"title\":\"Um\",\"provider\":\"spotify\",\"id\":\"spotify:track:1\",\"server\":\"\",\"account\":\"\"}"},
        {"tracks", T3, track("3", "Tres")},
        {"listens", "s-ph-1", listen(T3, 3000)},
        {"favorites", T3, "{\"key\":\"" + T3 + "\",\"position\":0}"},
    }, true);

    // PC sincroniza primeiro: nada a receber, nada a restaurar.
    SyncRequest pc1{"tonalify", "pc-aaaaaa", 100000, pcBackup, "", "", {}};
    SyncReport rpc1 = synchronize(pc1);
    CHECK(rpc1.ok && !rpc1.restore && rpc1.devices == 0 && rpc1.historyEpoch == "{h1}");

    // Celular recebe tudo do PC.
    SyncRequest ph1{"tonalify", "cel-bbbbbb", 200000, phoneBackup, "", "", {rpc1.upload}};
    SyncReport rph1 = synchronize(ph1);
    CHECK(rph1.ok && rph1.restore && rph1.devices == 1 && rph1.removed == 0);
    Snapshot phone = read(rph1.backup);
    CHECK(row(phone, Kind::Track, T2) && row(phone, Kind::Track, T3));
    CHECK(count(phone, Kind::Listen) == 3);
    CHECK(row(phone, Kind::Favorite, "t|" + T1) && row(phone, Kind::Favorite, "t|" + T3) && row(phone, Kind::Favorite, "c|album|a1"));
    CHECK(row(phone, Kind::Playlist, "p1")->items.size() == 3);
    CHECK(phone.localPrefs.at("libraryEpoch") == "\"{e2}\"");          // locais do celular ficam
    CHECK(!phone.localPrefs.count("photo"));                             // caminho do PC não viaja
    CHECK(row(phone, Kind::Preference, "lyricStyle")->fields.at("value") == "{\"font\":\"Mono\",\"size\":1}");  // mudança mais recente

    // PC recebe o do celular; os dois ficam iguais.
    SyncRequest pc2{"tonalify", "pc-aaaaaa", 300000, pcBackup, rpc1.upload, rpc1.historyEpoch, {rpc1.upload, rph1.upload}};
    SyncReport rpc2 = synchronize(pc2);
    CHECK(rpc2.ok && rpc2.restore && rpc2.devices == 1);
    Snapshot pc = read(rpc2.backup);
    CHECK(pc.rows.size() == phone.rows.size());
    for (const auto &r : phone.rows) {
        const Row *p = row(pc, r.kind, r.id);
        CHECK(p && p->fields == r.fields && p->items == r.items);
    }
    CHECK(pc.localPrefs.at("photo") == "\"C:/fotos/eu.jpg\"");

    // Convergiu: novas sincronizações sem mudanças não restauram (sem vai e vem entre plataformas).
    SyncReport rpc3 = synchronize({"tonalify", "pc-aaaaaa", 400000, rpc2.backup, rpc2.upload, rpc2.historyEpoch, {rph1.upload}});
    CHECK(rpc3.ok && !rpc3.restore);
    SyncReport rph2 = synchronize({"tonalify", "cel-bbbbbb", 410000, rph1.backup, rph1.upload, rph1.historyEpoch, {rpc3.upload}});
    CHECK(rph2.ok && !rph2.restore);

    // Celular remove uma favorita: a lápide chega ao PC.
    std::string phoneWithout = rph1.backup;
    {
        Snapshot s = read(rph1.backup);
        std::vector<Row> rows;
        for (const auto &r : s.rows) if (!(r.kind == Kind::Favorite && r.id == "t|" + T3)) rows.push_back(r);
        Clock c("cel-bbbbbb");
        auto recs = stampChanges(rows, {}, c, 1);
        s.favoriteOrder.clear();
        phoneWithout = writeBackup(recs, s);
    }
    SyncReport rph3 = synchronize({"tonalify", "cel-bbbbbb", 500000, phoneWithout, rph2.upload, rph2.historyEpoch, {rpc3.upload}});
    CHECK(rph3.ok && !rph3.restore);
    SyncReport rpc4 = synchronize({"tonalify", "pc-aaaaaa", 600000, rpc2.backup, rpc3.upload, rpc3.historyEpoch, {rph3.upload}});
    CHECK(rpc4.ok && rpc4.restore && rpc4.removed == 1);
    CHECK(!row(read(rpc4.backup), Kind::Favorite, "t|" + T3));

    // PC limpa o histórico às 250000: escutas anteriores somem nos dois; posteriores ficam.
    std::string pcCleared;
    {
        Snapshot s = read(rpc4.backup);
        std::vector<Row> rows;
        for (const auto &r : s.rows) if (r.kind != Kind::Listen) rows.push_back(r);
        rows.push_back({Kind::Listen, "s-pc-new", {{"at", "650000"}, {"key", "\"" + T1 + "\""}, {"ms", "1000"}, {"play", "true"}}, {}});
        s.localPrefs["historyEpoch"] = "\"{h2}\"";
        s.localPrefs["historyClearedAt"] = "640000";
        Clock c("pc-aaaaaa");
        pcCleared = writeBackup(stampChanges(rows, {}, c, 1), s);
    }
    SyncReport rpc5 = synchronize({"tonalify", "pc-aaaaaa", 700000, pcCleared, rpc4.upload, rpc4.historyEpoch, {rph3.upload}});
    CHECK(rpc5.ok && !rpc5.restore && rpc5.historyEpoch == "{h2}");
    SyncReport rph4 = synchronize({"tonalify", "cel-bbbbbb", 710000, phoneWithout, rph3.upload, rph3.historyEpoch, {rpc5.upload}});
    CHECK(rph4.ok && rph4.restore);
    {
        Snapshot s = read(rph4.backup);
        CHECK(count(s, Kind::Listen) == 1 && row(s, Kind::Listen, "s-pc-new"));
        CHECK(s.localPrefs.at("historyEpoch") == "\"{h9}\"");  // época local do celular não muda
    }

    // Reinstalação (dados apagados): base vazia, banco só com preferências; recebe tudo, nada some.
    {
        const std::string empty = backup({{"settings", "preferences", "{}"}});
        SyncReport fresh = synchronize({"tonalify", "novo-cccccc", 800000, empty, "", "", {rpc5.upload, rph4.upload, "lixo"}});
        CHECK(fresh.ok && fresh.restore && fresh.removed == 0 && fresh.rejected == 1 && fresh.devices == 2);
        Snapshot s = read(fresh.backup);
        CHECK(row(s, Kind::Track, T1) && row(s, Kind::Track, T2) && row(s, Kind::Track, T3));
        CHECK(row(s, Kind::Playlist, "p1") && row(s, Kind::Listen, "s-pc-new"));
        CHECK(!row(s, Kind::Favorite, "t|" + T3));
    }

    // Playlist editada nos dois aparelhos antes de sincronizar: nada se perde, uma vira cópia.
    {
        auto edit = [](const std::string &text, const std::vector<std::string> &items, const char *origin) {
            Snapshot s = read(text);
            std::vector<Row> rows = s.rows;
            for (auto &r : rows) if (r.kind == Kind::Playlist && r.id == "p1") r.items = items;
            Clock c(origin);
            return writeBackup(stampChanges(rows, {}, c, 1), s);
        };
        const std::string pcEdit = edit(rpc5.backup.empty() ? pcCleared : rpc5.backup, {T1}, "pc-aaaaaa");
        const std::string phEdit = edit(rph4.backup, {T2, T3}, "cel-bbbbbb");
        SyncReport a = synchronize({"tonalify", "pc-aaaaaa", 900000, pcEdit, rpc5.upload, rpc5.historyEpoch, {rph4.upload}});
        CHECK(a.ok && !a.restore);
        SyncReport b = synchronize({"tonalify", "cel-bbbbbb", 910000, phEdit, rph4.upload, rph4.historyEpoch, {a.upload}});
        CHECK(b.ok && b.restore && b.conflicts == 1);
        Snapshot s = read(b.backup);
        std::size_t playlists = count(s, Kind::Playlist);
        CHECK(playlists == 2);
        CHECK(row(s, Kind::Playlist, "p1")->items == std::vector<std::string>({T2, T3}));
        bool copyHasPcItems = false;
        for (const auto &r : s.rows)
            if (r.kind == Kind::Playlist && r.id != "p1" && r.items == std::vector<std::string>({T1})) copyHasPcItems = true;
        CHECK(copyHasPcItems);
        // O PC recebe a mesma cópia; ninguém cria uma terceira.
        SyncReport c = synchronize({"tonalify", "pc-aaaaaa", 920000, pcEdit, a.upload, a.historyEpoch, {b.upload}});
        CHECK(c.ok && c.restore);
        CHECK(count(read(c.backup), Kind::Playlist) == 2);
    }

    // Módulo errado é recusado sem tocar em nada.
    CHECK(!synchronize({"indie", "pc", 1, pcBackup, "", "", {}}).ok);

    std::printf("SYNC_BACKUP_PASS %d checagens\n", checks);
    return 0;
}
