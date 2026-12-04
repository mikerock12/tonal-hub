// 0.20.0: exportação TXT/CSV de playlists e teto da fila, no núcleo compartilhado Windows/Android.
#include "playback/QueueLimit.hpp"
#include "playlist/PlaylistDetails.hpp"
#include "playlist/PlaylistExport.hpp"
#include "playlist/TextPlaylistCore.hpp"

#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace ex = tonal::playlist::exporting;
namespace pb = tonal::playback;

namespace {
int checks = 0;
void expect(bool ok, const std::string &what) {
    ++checks;
    if (!ok)
        throw std::runtime_error(what);
}
void same(const std::string &got, const std::string &want, const std::string &what) {
    expect(got == want, what + "\n  obtido:   [" + got + "]\n  esperado: [" + want + "]");
}
std::vector<std::string> lines(const std::string &text) {
    std::vector<std::string> out;
    std::size_t start = 0;
    for (std::size_t p; (p = text.find("\r\n", start)) != std::string::npos; start = p + 2)
        out.push_back(text.substr(start, p - start));
    if (start < text.size())
        out.push_back(text.substr(start));
    return out;
}

ex::Playlist sample() {
    ex::Playlist p;
    p.name = "Rock: \"anos 90\"\nlado B";
    p.description = "Primeira linha\r\nsegunda linha";
    p.owner = "Maicon";
    p.source = "Spotify";
    p.visibility = "Privada";
    p.uri = "spotify:playlist:37i9dQZF1DXcBWIGoYBM5M";
    p.tracks.push_back({"Smells Like Teen Spirit", {"Nirvana"}, "Nevermind", "1991-09-24", "2026-12-01T10:00:00Z",
                        "spotify:track:5ghIJDpPoe3CfHMGu71E6T", "Spotify", 301920, false});
    p.tracks.push_back({"Seether", {"Veruca Salt", "Convidado, Jr."}, "American Thighs; Edição", "1994",
                        "", "spotify:track:0123456789abcdefghijkl", "Spotify", 196000, true});
    p.tracks.push_back({"=HYPERLINK(\"x\")", {"@banda"}, "-álbum", "", "", "local:abc", "Arquivo local", -1, false});
    p.tracks.push_back({"Song - Remastered 2011", {"Artist"}, "", "", "", "spotify:track:bad", "Spotify", 3723000, false});
    return p;
}

void textExport() {
    const auto text = ex::toText(sample(), "03/12/2026 10:20");
    const auto l = lines(text);
    same(l.at(0), "# Rock: \"anos 90\" lado B", "TXT: nome numa linha só");
    same(l.at(1), "# Descrição: Primeira linha segunda linha", "TXT: descrição numa linha só");
    same(l.at(2), "# 4 músicas · Spotify · Privada · de Maicon", "TXT: resumo");
    same(l.at(3), "# Link: https://open.spotify.com/playlist/37i9dQZF1DXcBWIGoYBM5M", "TXT: link da playlist");
    same(l.at(4), "# Exportada pelo Tonalify em 03/12/2026 10:20", "TXT: data informada pela interface");
    same(l.at(5), "", "TXT: linha em branco antes das músicas");
    same(l.at(6), "Nirvana - Smells Like Teen Spirit", "TXT: artista - música");
    same(l.at(7), "Veruca Salt - Seether", "TXT: só o artista principal");
    same(l.at(9), "Artist - Song - Remastered 2011", "TXT: título com hífen preservado");

    // Reimportável: o parser do Text to Tonalify ignora o cabeçalho "# " e lê as mesmas músicas.
    const auto parsed = tonal::playlist::parse(text, 0, "");
    expect(parsed.songs.size() == 4, "TXT reimportado: 4 músicas, obtido " + std::to_string(parsed.songs.size()));
    same(parsed.songs[0].artist, "Nirvana", "TXT reimportado: artista");
    same(parsed.songs[0].title, "Smells Like Teen Spirit", "TXT reimportado: título");
    same(parsed.songs[3].artist, "Artist", "TXT reimportado: artista antes do primeiro hífen");

    ex::Playlist partial;
    partial.name = "";
    partial.complete = false;
    partial.tracks.push_back({"Faixa", {}, "", "", "", "", "Audius", 1000, false});
    const auto partialText = lines(ex::toText(partial, ""));
    same(partialText.at(0), "# Playlist", "TXT: nome vazio vira Playlist");
    same(partialText.at(1), "# 1 música", "TXT: singular");
    expect(partialText.at(2).find("incompleta") != std::string::npos, "TXT: avisa lista incompleta");
    same(partialText.back(), "Faixa", "TXT: sem artista, só o título");
}

void csvExport() {
    const auto csv = ex::toCsv(sample(), ',');
    expect(csv.rfind("\xEF\xBB\xBF", 0) == 0, "CSV: começa com BOM UTF-8");
    const auto l = lines(csv.substr(3));
    same(l.at(0), "posicao,musica,artistas,album,lancamento,duracao,duracao_ms,adicionada_em,explicita,origem,uri,link_spotify,playlist",
         "CSV: cabeçalho");
    same(l.at(1), "1,Smells Like Teen Spirit,Nirvana,Nevermind,1991-09-24,5:01,301920,2026-12-01T10:00:00Z,nao,Spotify,"
                  "spotify:track:5ghIJDpPoe3CfHMGu71E6T,https://open.spotify.com/track/5ghIJDpPoe3CfHMGu71E6T,"
                  "\"Rock: \"\"anos 90\"\" lado B\"",
         "CSV: linha completa e aspas dobradas");
    same(l.at(2), "2,Seether,\"Veruca Salt, Convidado, Jr.\",American Thighs; Edição,1994,3:16,196000,,sim,Spotify,"
                  "spotify:track:0123456789abcdefghijkl,https://open.spotify.com/track/0123456789abcdefghijkl,"
                  "\"Rock: \"\"anos 90\"\" lado B\"",
         "CSV: vírgula entre artistas fica entre aspas");
    same(l.at(3), "3,\"'=HYPERLINK(\"\"x\"\")\",'@banda,'-álbum,,,,,nao,Arquivo local,local:abc,,"
                  "\"Rock: \"\"anos 90\"\" lado B\"",
         "CSV: fórmulas neutralizadas e duração desconhecida vazia");
    expect(l.at(4).rfind("4,Song - Remastered 2011,Artist,,,1:02:03,3723000,", 0) == 0, "CSV: duração com horas");
    expect(l.at(4).find(",spotify:track:bad,,") != std::string::npos, "CSV: URI inválida sem link");
    expect(l.size() == 5, "CSV: uma linha por faixa");

    const auto semi = lines(ex::toCsv(sample(), ';', false));
    expect(semi.at(0).find("posicao;musica;") == 0, "CSV ;: cabeçalho com ponto e vírgula, sem BOM");
    expect(semi.at(2).find(";\"American Thighs; Edição\";") != std::string::npos, "CSV ;: ponto e vírgula entre aspas");
    expect(semi.at(2).find(";Veruca Salt, Convidado, Jr.;") != std::string::npos, "CSV ;: vírgula sem aspas");
    expect(ex::toCsv(sample(), '|', false).find("posicao,musica") == 0, "CSV: separador inválido volta a vírgula");
}

void cellsAndNames() {
    same(ex::csvCell("simples", ','), "simples", "célula simples");
    same(ex::csvCell(" espaço", ','), "\" espaço\"", "célula com espaço na borda");
    same(ex::csvCell("+55 51", ','), "'+55 51", "célula com +");
    same(ex::csvCell("-5", ',', false), "-5", "sem guarda: número negativo");
    same(ex::duration(0), "0:00", "duração zero");
    same(ex::duration(59999), "0:59", "duração truncada");
    same(ex::duration(-1), "", "duração desconhecida");
    same(ex::spotifyUrl("spotify:album:0123456789abcdefghijkl"), "https://open.spotify.com/album/0123456789abcdefghijkl", "link de álbum");
    same(ex::spotifyUrl("spotify:user:abc"), "", "tipo não suportado");
    same(ex::spotifyUrl("https://evil.example/x"), "", "não é URI spotify");

    same(ex::fileName("Rock/Pop: <melhores>?", ex::Format::Csv), "Rock_Pop_ _melhores__.csv", "nome sem caracteres reservados");
    same(ex::fileName("  ..escondida.. ", ex::Format::Text), "escondida.txt", "sem pontos/espaços nas bordas");
    same(ex::fileName("con", ex::Format::Text), "_con.txt", "nome reservado do Windows");
    same(ex::fileName("Aux.backup", ex::Format::Text), "_Aux.backup.txt", "nome reservado antes do ponto");
    same(ex::fileName("", ex::Format::Csv), "playlist.csv", "nome vazio");
    same(ex::fileName("../../etc/passwd", ex::Format::Text), "_.._etc_passwd.txt", "sem subir de pasta");
    const std::string accents(60, '\xC3');
    std::string longName;
    for (int i = 0; i < 60; ++i)
        longName += "ã";
    const auto cut = ex::fileName(longName, ex::Format::Text);
    expect(cut.size() <= 84 && cut.size() % 2 == 0, "nome longo cortado sem partir caractere UTF-8");
    same(ex::utf8Prefix("aã", 2), "a", "prefixo UTF-8 não parte o ã");
    (void)accents;
}

void queueLimit() {
    static_assert(pb::kQueueMaxEntries == 500, "teto da fila");
    constexpr auto empty = pb::fitQueue(1, 10);
    static_assert(empty.accepted == 10 && empty.rejected == 0 && empty.free == 499);
    constexpr auto partial = pb::fitQueue(450, 120);
    static_assert(partial.accepted == 50 && partial.rejected == 70 && partial.free == 50);
    constexpr auto full = pb::fitQueue(500, 3);
    static_assert(full.accepted == 0 && full.rejected == 3);
    constexpr auto over = pb::fitQueue(620, 3);
    static_assert(over.accepted == 0 && over.free == 0);
    constexpr auto negative = pb::fitQueue(-5, -2);
    static_assert(negative.accepted == 0 && negative.rejected == 0 && negative.free == 500);
    ++checks;

    same(pb::queueLimitMessage(50, 120),
         "Limite de 500 músicas na fila excedido: 50 de 120 músicas adicionadas. "
         "Remova músicas da fila ou limpe a fila para adicionar mais.",
         "aviso de corte parcial");
    same(pb::queueLimitMessage(0, 3),
         "A fila já está no limite de 500 músicas. Nenhuma música foi adicionada. "
         "Remova músicas da fila ou limpe a fila para adicionar mais.",
         "aviso de fila cheia");
    same(pb::queueLimitMessage(3, 3), "", "sem aviso quando tudo coube");
    same(pb::queueAddedMessage(1), "Música adicionada à fila.", "sucesso singular");
    same(pb::queueAddedMessage(12), "12 músicas adicionadas à fila.", "sucesso plural");
}

void playlistDetails() {
    namespace dt = tonal::playlist::details;
    same(dt::displayText("Rock &amp; Roll &#x2F; Punk &#39;77&#x27; &quot;cru&quot;"), "Rock & Roll / Punk '77' \"cru\"", "entidades do Spotify decodificadas");
    same(dt::displayText("Veja <a href=\"spotify:user:x\">aqui</a> agora"), "Veja aqui agora", "tags removidas");
    same(dt::displayText("linha 1\r\nlinha 2\n\n\tfim  "), "linha 1 linha 2 fim", "quebras e tabs viram um espaço");
    same(dt::displayText("a\xC2\xA0" "b\xE2\x80\xA8" "c"), "a b c", "espaço rígido e separador de linha");
    same(dt::displayText("rock <3 &unknown; & co"), "rock <3 &unknown; & co", "texto comum preservado");
    same(dt::cleanLine("  Ohio \xE2\x80\x94 Rust Belt Riot  ", dt::kNameMax), "Ohio \xE2\x80\x94 Rust Belt Riot", "nome aparado com travessão UTF-8");
    std::string longText(310, 'a');
    expect(dt::cleanLine(longText, dt::kDescriptionMax).size() == 300, "descrição limitada a 300 caracteres");
    std::string accents;
    for (int i = 0; i < 150; ++i) accents += "\xC3\xA9";  // é
    expect(dt::cleanLine(accents, 100) == accents.substr(0, 200), "limite conta caracteres, não bytes");
    same(dt::cleanLine("&#0;&#xD800;ok", 20), "ok", "pontos de código inválidos descartados");
}
} // namespace

int main() {
    try {
        textExport();
        csvExport();
        cellsAndNames();
        queueLimit();
        playlistDetails();
        std::cout << "PLAYLIST_EXPORT_QUEUE_PASS " << checks << " checagens (TXT reimportável, CSV RFC 4180, teto 500)\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << "FAIL " << e.what() << '\n';
        return 1;
    }
}
