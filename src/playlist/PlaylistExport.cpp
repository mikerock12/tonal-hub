#include "playlist/PlaylistExport.hpp"

#include <algorithm>
#include <array>
#include <cctype>

namespace tonal::playlist::exporting {
namespace {

// Uma linha de cabeçalho/descrição do TXT: sem quebras, que o parser leria como outra música.
std::string oneLine(std::string_view value) {
    std::string out;
    out.reserve(value.size());
    bool space = false;
    for (char c : value) {
        const bool blank = c == '\r' || c == '\n' || c == '\t' || c == ' ';
        if (blank) {
            space = !out.empty();
            continue;
        }
        if (static_cast<unsigned char>(c) < 0x20)
            continue;
        if (space)
            out.push_back(' ');
        space = false;
        out.push_back(c);
    }
    return utf8Prefix(out, kMaxFieldBytes);
}

std::string joined(const std::vector<std::string> &values, std::string_view separator) {
    std::string out;
    for (const auto &value : values) {
        const auto clean = oneLine(value);
        if (clean.empty())
            continue;
        if (!out.empty())
            out += separator;
        out += clean;
    }
    return out;
}

bool spotifyId(std::string_view id) {
    return id.size() == 22 && std::all_of(id.begin(), id.end(), [](char c) {
               return std::isalnum(static_cast<unsigned char>(c)) != 0;
           });
}

} // namespace

std::string utf8Prefix(std::string_view value, std::size_t maxBytes) {
    if (value.size() <= maxBytes)
        return std::string(value);
    std::size_t end = maxBytes;
    // Recuar até o início de um caractere (bytes de continuação são 10xxxxxx).
    while (end > 0 && (static_cast<unsigned char>(value[end]) & 0xC0) == 0x80)
        --end;
    return std::string(value.substr(0, end));
}

std::string duration(std::int64_t ms) {
    if (ms < 0)
        return {};
    const auto total = ms / 1000;
    const auto hours = total / 3600, minutes = (total / 60) % 60, seconds = total % 60;
    auto two = [](std::int64_t v) { return (v < 10 ? "0" : "") + std::to_string(v); };
    if (hours > 0)
        return std::to_string(hours) + ":" + two(minutes) + ":" + two(seconds);
    return std::to_string(minutes) + ":" + two(seconds);
}

std::string spotifyUrl(std::string_view uri) {
    static constexpr std::string_view prefix = "spotify:";
    if (uri.substr(0, prefix.size()) != prefix)
        return {};
    const auto rest = uri.substr(prefix.size());
    const auto colon = rest.find(':');
    if (colon == std::string_view::npos)
        return {};
    const auto kind = rest.substr(0, colon), id = rest.substr(colon + 1);
    static constexpr std::array<std::string_view, 5> kinds{"track", "album", "playlist", "artist", "episode"};
    if (std::find(kinds.begin(), kinds.end(), kind) == kinds.end() || !spotifyId(id))
        return {};
    return "https://open.spotify.com/" + std::string(kind) + "/" + std::string(id);
}

std::string csvCell(std::string_view raw, char separator, bool guardFormula) {
    std::string value = utf8Prefix(raw, kMaxFieldBytes);
    if (guardFormula && !value.empty() &&
        (value[0] == '=' || value[0] == '+' || value[0] == '-' || value[0] == '@' || value[0] == '\t' || value[0] == '\r'))
        value.insert(value.begin(), '\'');
    const bool quote = value.find_first_of(std::string{separator, '"', '\r', '\n'}) != std::string::npos ||
                       (!value.empty() && (value.front() == ' ' || value.back() == ' '));
    if (!quote)
        return value;
    std::string out = "\"";
    for (char c : value) {
        if (c == '"')
            out += '"';
        out += c;
    }
    out += '"';
    return out;
}

std::string toText(const Playlist &playlist, const std::string &exportedAt) {
    std::string out;
    const auto count = std::min(playlist.tracks.size(), kMaxTracksPerPlaylist);
    out += "# " + (oneLine(playlist.name).empty() ? std::string("Playlist") : oneLine(playlist.name)) + "\r\n";
    if (!oneLine(playlist.description).empty())
        out += "# Descrição: " + oneLine(playlist.description) + "\r\n";
    std::string info = std::to_string(count) + (count == 1 ? " música" : " músicas");
    if (!oneLine(playlist.source).empty())
        info += " · " + oneLine(playlist.source);
    if (!oneLine(playlist.visibility).empty())
        info += " · " + oneLine(playlist.visibility);
    if (!oneLine(playlist.owner).empty())
        info += " · de " + oneLine(playlist.owner);
    out += "# " + info + "\r\n";
    if (const auto url = spotifyUrl(playlist.uri); !url.empty())
        out += "# Link: " + url + "\r\n";
    if (!exportedAt.empty())
        out += "# Exportada pelo Tonalify em " + oneLine(exportedAt) + "\r\n";
    if (!playlist.complete)
        out += "# Atenção: o catálogo não entregou todas as músicas; esta lista está incompleta.\r\n";
    if (playlist.tracks.size() > kMaxTracksPerPlaylist)
        out += "# Atenção: exportadas só as primeiras " + std::to_string(kMaxTracksPerPlaylist) + " músicas.\r\n";
    out += "\r\n";
    for (std::size_t i = 0; i < count; ++i) {
        const auto &t = playlist.tracks[i];
        const auto title = oneLine(t.title);
        if (title.empty())
            continue;
        // Só o artista principal: é o que o Text to Tonalify confere ao importar de novo.
        std::string artist;
        for (const auto &a : t.artists)
            if (!(artist = oneLine(a)).empty())
                break;
        out += artist.empty() ? title : artist + " - " + title;
        out += "\r\n";
    }
    return out;
}

std::string toCsv(const Playlist &playlist, char separator, bool byteOrderMark) {
    if (separator != ',' && separator != ';')
        separator = ',';
    std::string out = byteOrderMark ? "\xEF\xBB\xBF" : "";
    const std::array<std::string_view, 13> header{
        "posicao", "musica", "artistas", "album", "lancamento", "duracao", "duracao_ms",
        "adicionada_em", "explicita", "origem", "uri", "link_spotify", "playlist"};
    for (std::size_t i = 0; i < header.size(); ++i)
        out += (i ? std::string(1, separator) : std::string()) + std::string(header[i]);
    out += "\r\n";
    const auto name = oneLine(playlist.name);
    const auto count = std::min(playlist.tracks.size(), kMaxTracksPerPlaylist);
    for (std::size_t i = 0; i < count; ++i) {
        const auto &t = playlist.tracks[i];
        const std::array<std::string, 13> cells{
            std::to_string(i + 1),
            csvCell(oneLine(t.title), separator),
            csvCell(joined(t.artists, ", "), separator),
            csvCell(oneLine(t.album), separator),
            csvCell(oneLine(t.releaseDate), separator, false),
            duration(t.durationMs),
            t.durationMs >= 0 ? std::to_string(t.durationMs) : std::string(),
            csvCell(oneLine(t.addedAt), separator, false),
            t.explicitContent ? "sim" : "nao",
            csvCell(oneLine(t.provider), separator),
            csvCell(oneLine(t.uri), separator),
            spotifyUrl(t.uri),
            csvCell(name, separator),
        };
        for (std::size_t c = 0; c < cells.size(); ++c)
            out += (c ? std::string(1, separator) : std::string()) + cells[c];
        out += "\r\n";
    }
    return out;
}

std::string fileName(std::string_view playlistName, Format format) {
    std::string base;
    for (char c : oneLine(playlistName)) {
        const auto u = static_cast<unsigned char>(c);
        if (u < 0x20 || std::string_view("<>:\"/\\|?*").find(c) != std::string_view::npos)
            base.push_back('_');
        else
            base.push_back(c);
    }
    base = utf8Prefix(base, 80);
    while (!base.empty() && (base.back() == '.' || base.back() == ' '))
        base.pop_back();
    while (!base.empty() && (base.front() == '.' || base.front() == ' '))
        base.erase(base.begin());
    std::string upper;
    for (char c : base.substr(0, base.find('.')))
        upper.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    static constexpr std::array<std::string_view, 22> reserved{
        "CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7",
        "COM8", "COM9", "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"};
    if (std::find(reserved.begin(), reserved.end(), upper) != reserved.end())
        base = "_" + base;
    if (base.empty())
        base = "playlist";
    return base + (format == Format::Csv ? ".csv" : ".txt");
}

} // namespace tonal::playlist::exporting
