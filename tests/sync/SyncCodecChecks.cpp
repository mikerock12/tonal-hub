// Arquivo de sincronização por aparelho: ida e volta, recusa de arquivo parcial ou corrompido.
#include "sync/SyncCodec.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>

using namespace tonal::sync;

static int checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { std::fprintf(stderr, "FALHOU linha %d: %s\n", __LINE__, #cond); std::exit(1); } } while (0)

static bool same(const Record &a, const Record &b) {
    return a.kind == b.kind && a.id == b.id && a.stamp == b.stamp && a.stamp.counter == b.stamp.counter
        && a.deleted == b.deleted && a.fields == b.fields && a.items == b.items && a.itemsBase == b.itemsBase;
}

int main() {
    // Validação de JSON.
    CHECK(isJson("\"a\"")); CHECK(isJson(" 12 ")); CHECK(isJson("-0.5e3")); CHECK(isJson("{\"a\":[1,{\"b\":null}]}"));
    CHECK(isJson("true")); CHECK(!isJson("")); CHECK(!isJson("01")); CHECK(!isJson("{\"a\":}")); CHECK(!isJson("\"a\" 1"));
    CHECK(!isJson("[1,]")); CHECK(!isJson("\"\\ud800\"")); CHECK(isJson("\"\\ud83c\\udfb5\""));
    CHECK(!isJson(std::string(100, '[') + std::string(100, ']')));  // profundidade limitada

    // Ida e volta com textos difíceis, carimbos, lápide e playlist com repetições.
    Record listen; listen.kind = Kind::Listen; listen.id = "8f1c-uuid"; listen.stamp = {1764800000123, 7, "pc-ab12"};
    listen.fields = {{"startedAt", "1764800000000"}, {"title", "\"Ação \\\"ao vivo\\\" — 🎵\""}, {"meta", "{ \"a\" : [ 1, 2 ] }"},
                     {"vazio", ""}, {"quebrado", "não é json\n\t"}};
    Record playlist; playlist.kind = Kind::Playlist; playlist.id = "p1"; playlist.stamp = {5, 0, "cel"};
    playlist.items = {"spotify:track:a", "spotify:track:a", "local:\"x\"\\y"}; playlist.itemsBase = itemsFingerprint({"spotify:track:a"});
    playlist.fields = {{"name", "\"Rock\""}};
    Record tomb; tomb.kind = Kind::Favorite; tomb.id = "fav\nlinha"; tomb.stamp = {9, 4294967295u, ""}; tomb.deleted = true;
    const std::string file = serialize({listen, playlist, tomb}, "pc-ab12");

    // Uma linha por registro mais cabeçalho e rodapé, mesmo com quebras dentro dos valores.
    std::size_t lines = 0; for (char c : file) if (c == '\n') ++lines;
    CHECK(lines == 5);

    Parsed back = parse(file);
    CHECK(back.ok); CHECK(back.origin == "pc-ab12"); CHECK(back.records.size() == 3);
    Record expectListen = listen;
    expectListen.fields.erase("vazio");                     // vazio = ausente
    expectListen.fields["meta"] = "{\"a\":[1,2]}";          // compactado
    expectListen.fields["quebrado"] = "\"não é json\\n\\t\""; // inválido vira texto JSON
    CHECK(same(back.records[0], expectListen));
    CHECK(same(back.records[1], playlist));
    CHECK(same(back.records[2], tomb));
    CHECK(back.records[0].fields.at("title") == listen.fields.at("title"));

    // Segunda ida e volta não muda nada (estável para comparar com o último estado sincronizado).
    CHECK(serialize(back.records, back.origin) == file);

    // Fim de linha Windows é aceito.
    std::string crlf;
    for (char c : file) { if (c == '\n') crlf += "\r\n"; else crlf.push_back(c); }
    CHECK(parse(crlf).ok);

    // Arquivo vazio e sem registros.
    Parsed empty = parse(serialize({}, "novo"));
    CHECK(empty.ok && empty.records.empty());

    // Truncado (sem rodapé), contagem trocada, tipo desconhecido, registro sem id: tudo recusado.
    const std::size_t lastLine = file.rfind('\n', file.size() - 2);
    CHECK(!parse(file.substr(0, lastLine + 1)).ok);
    CHECK(!parse(file.substr(0, file.size() / 2)).ok);
    {
        std::string wrong = file;
        wrong.replace(wrong.rfind("\"records\":3"), 11, "\"records\":2");
        Parsed p = parse(wrong);
        CHECK(!p.ok && p.records.empty() && p.error == "contagem diferente do conteúdo");
    }
    {
        std::string unknown = file;
        unknown.replace(unknown.find("\"k\":\"listen\""), 12, "\"k\":\"outro\"\x20");
        CHECK(!parse(unknown).ok);
    }
    CHECK(!parse("{\"format\":\"tonal-sync\",\"version\":1,\"origin\":\"a\",\"records\":1}\n{\"k\":\"listen\",\"ms\":1}\n{\"end\":true,\"records\":1}\n").ok);
    CHECK(!parse("{\"format\":\"tonal-sync\",\"version\":2,\"origin\":\"a\",\"records\":0}\n{\"end\":true,\"records\":0}\n").ok);
    CHECK(!parse("lixo").ok);

    // Campo de uma versão futura é ignorado sem perder o resto.
    {
        Parsed p = parse("{\"format\":\"tonal-sync\",\"version\":1,\"origin\":\"a\",\"records\":1,\"novo\":[1]}\n"
                         "{\"k\":\"preference\",\"id\":\"lyricFont\",\"ms\":3,\"extra\":{\"x\":1},\"f\":{\"value\":\"Serif\"}}\n"
                         "{\"end\":true,\"records\":1}\n");
        CHECK(p.ok && p.records.size() == 1 && p.records[0].fields.at("value") == "\"Serif\"");
    }

    // Limites.
    {
        CodecLimits small; small.maxRecords = 2;
        CHECK(!parse(file, small).ok);
        CodecLimits tiny; tiny.maxBytes = 10;
        CHECK(!parse(file, tiny).ok);
        CodecLimits items; items.maxItems = 2;
        CHECK(!parse(file, items).ok);
    }

    // Arquivo lido entra na mescla como qualquer outro aparelho.
    {
        Record mine; mine.kind = Kind::Listen; mine.id = "outra"; mine.stamp = {1, 0, "cel"};
        Result res = merge({mine}, back.records);
        CHECK(res.records.size() == 4); CHECK(res.added == 3);
    }

    std::printf("SYNC_CODEC_PASS %d checagens\n", checks);
    return 0;
}
