#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// 0.20.0: exportação de playlists salvas (pessoais e da conta Spotify) em TXT ou CSV.
// Núcleo portátil, sem Qt, JVM, rede ou relógio: Windows (Qt) e Android (JNI) só leem as faixas e
// gravam os bytes devolvidos aqui. Ver docs/PLAYLIST_EXPORT_QUEUE_0200.md.
//
// TXT: uma linha "Artista - Música" por faixa, com cabeçalho em linhas "# ". O parser do Text to
// Tonalify ignora essas linhas, então o arquivo pode ser colado de volta (até 500 por importação).
// CSV: RFC 4180 (aspas dobradas, CRLF), UTF-8 com BOM, vírgula ou ponto e vírgula (Excel pt-BR),
// uma linha por ocorrência, e proteção contra fórmulas em células de texto (=, +, -, @, tab, CR).
namespace tonal::playlist::exporting {

struct Track {
    std::string title;
    std::vector<std::string> artists;
    std::string album;
    std::string releaseDate;    // como veio do catálogo (AAAA, AAAA-MM ou AAAA-MM-DD)
    std::string addedAt;        // ISO 8601 do Spotify ou da biblioteca local; vazio se desconhecido
    std::string uri;            // spotify:track:..., ou identificador local
    std::string provider;       // "Spotify", "Audius", "Arquivo local"...
    std::int64_t durationMs = -1;
    bool explicitContent = false;
};

struct Playlist {
    std::string name;
    std::string description;
    std::string owner;
    std::string source;         // "Spotify" ou "Biblioteca pessoal"
    std::string uri;            // spotify:playlist:... quando houver
    std::string visibility;     // "Pública", "Privada" ou vazio (pessoal/desconhecida)
    std::vector<Track> tracks;
    bool complete = true;       // false: o catálogo não entregou todas as páginas
};

enum class Format { Text, Csv };

// Limites de uma exportação: evitam gerar arquivos gigantes por engano.
inline constexpr std::size_t kMaxTracksPerPlaylist = 20000;
inline constexpr std::size_t kMaxFieldBytes = 4096;

std::string toText(const Playlist &playlist, const std::string &exportedAt);
std::string toCsv(const Playlist &playlist, char separator = ',', bool byteOrderMark = true);

// Célula CSV com aspas quando necessário. guardFormula: prefixa ' em texto que o Excel/Sheets
// interpretaria como fórmula. Campos maiores que kMaxFieldBytes são cortados em UTF-8 válido.
std::string csvCell(std::string_view value, char separator, bool guardFormula = true);

// "3:07", "1:02:03"; vazio para duração desconhecida.
std::string duration(std::int64_t ms);
// https://open.spotify.com/<tipo>/<id> para URIs spotify:<tipo>:<id> com id de 22 caracteres.
std::string spotifyUrl(std::string_view uri);
// Nome de arquivo seguro no Windows e no Android, com a extensão do formato. Sem separadores de
// pasta, caracteres reservados, nomes reservados do Windows ou pontos/espaços no fim; até 80 bytes.
std::string fileName(std::string_view playlistName, Format format);
// Uma linha só, sem quebras nem controles, até kMaxFieldBytes.
std::string oneLine(std::string_view value);
// Corta em até maxBytes sem partir um caractere UTF-8 ao meio.
std::string utf8Prefix(std::string_view value, std::size_t maxBytes);

} // namespace tonal::playlist::exporting
